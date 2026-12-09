/*
 * web_server.c - Wi-Fi access point + tiny HTTP server (see web_server.h).
 *
 * Built on lwIP's raw TCP API. Each browser request is one short TCP
 * connection: read the request line, queue the response, close once the
 * browser has acknowledged every byte.
 *
 * Concurrency: with pico_cyw43_arch_lwip_threadsafe_background, lwIP
 * callbacks run in the background (interrupt) context. Every access from
 * the main loop to data the callbacks also touch is wrapped in
 * cyw43_arch_lwip_begin() / cyw43_arch_lwip_end().
 */
#include "web_server.h"
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/cyw43_arch.h"
#include "lwip/tcp.h"
#include "dhcp_server.h"
#include "web_page.h"

#define HTTP_PORT        80
#define HTTP_MAX_CONNS   8
#define HTTP_REQ_MAX     256
#define HTTP_POLL_TICKS  10      /* x 0.5 s: close connections idle for 5 s */

typedef struct {
    bool            in_use;
    bool            responded;
    struct tcp_pcb *pcb;
    char            head[192];          /* status line + headers             */
    size_t          head_len, head_off;
    char            dyn[512];           /* small generated bodies (JSON)      */
    const char     *body;               /* points to dyn or WEB_PAGE_HTML     */
    size_t          body_len, body_off;
    size_t          total, acked;       /* bytes queued in total / acked      */
} http_conn_t;

static http_conn_t     conns[HTTP_MAX_CONNS];
static char            req_buf[HTTP_REQ_MAX];   /* callbacks never overlap */

/* Shared between the main loop and the lwIP callbacks (guarded by the lwIP lock) */
static web_status_t    shared_status;
static web_arrow_t     arrow_held = WEB_ARROW_NONE;
static uint32_t        arrow_last_ms;
static bool            start_pending;
static uint32_t        request_count;

static const char     *riddle_text = "";
static uint32_t        arrow_timeout_ms = 300;
static char            ip_text[16] = "0.0.0.0";

static uint32_t now_ms(void) {
    return to_ms_since_boot(get_absolute_time());
}

const char *web_screen_name(web_screen_t s) {
    switch (s) {
        case WEB_SCREEN_LOCKED:  return "locked";
        case WEB_SCREEN_WELCOME: return "welcome";
        case WEB_SCREEN_ADJUST:  return "adjust";
        case WEB_SCREEN_HOLD:    return "hold";
        case WEB_SCREEN_SUCCESS: return "success";
        case WEB_SCREEN_FAIL:    return "fail";
        default:                 return "locked";
    }
}

const char *web_arrow_name(web_arrow_t a) {
    switch (a) {
        case WEB_ARROW_CLOSE: return "CLOSE";
        case WEB_ARROW_OPEN:  return "OPEN";
        default:              return "none";
    }
}

/* ------------------------------------------------------------------ */
/* Connection handling                                                 */
/* ------------------------------------------------------------------ */

/* Detach callbacks and close. Returns ERR_ABRT if the pcb had to be
 * aborted - callers inside an lwIP callback must then return ERR_ABRT. */
static err_t http_close(http_conn_t *c) {
    err_t ret = ERR_OK;
    struct tcp_pcb *pcb = c->pcb;
    c->in_use = false;
    c->pcb = NULL;
    if (pcb) {
        tcp_arg(pcb, NULL);
        tcp_recv(pcb, NULL);
        tcp_sent(pcb, NULL);
        tcp_err(pcb, NULL);
        tcp_poll(pcb, NULL, 0);
        if (tcp_close(pcb) != ERR_OK) {
            tcp_abort(pcb);
            ret = ERR_ABRT;
        }
    }
    return ret;
}

/* Queue as much of the response as the TCP send buffer accepts. */
static void http_send_more(http_conn_t *c) {
    struct tcp_pcb *pcb = c->pcb;

    while (c->head_off < c->head_len) {
        u16_t room = tcp_sndbuf(pcb);
        if (room == 0) goto out;
        size_t n = c->head_len - c->head_off;
        if (n > room) n = room;
        if (tcp_write(pcb, c->head + c->head_off, (u16_t)n,
                      TCP_WRITE_FLAG_COPY | TCP_WRITE_FLAG_MORE) != ERR_OK) goto out;
        c->head_off += n;
    }

    while (c->body_off < c->body_len) {
        u16_t room = tcp_sndbuf(pcb);
        if (room == 0) break;
        size_t n = c->body_len - c->body_off;
        if (n > room) n = room;
        /* The page lives in flash and never changes, so lwIP may reference it
         * directly; the JSON buffer is reused, so it must be copied. */
        u8_t flags = (c->body == c->dyn) ? TCP_WRITE_FLAG_COPY : 0;
        if (c->body_off + n < c->body_len) flags |= TCP_WRITE_FLAG_MORE;
        if (tcp_write(pcb, c->body + c->body_off, (u16_t)n, flags) != ERR_OK) break;
        c->body_off += n;
    }
out:
    tcp_output(pcb);
}

/* Write the current status as JSON into buf. */
static size_t http_status_json(char *buf, size_t size) {
    const web_status_t *s = &shared_status;
    int n = snprintf(buf, size,
        "{\"screen\":\"%s\",\"wrong\":%d,\"again\":%d,\"units\":%u,\"target\":%u,"
        "\"tol\":%u,\"max\":%u,\"angle\":%.1f,\"hold\":%lu,\"riddle\":\"%s\"}",
        web_screen_name(s->screen), s->wrong_answer ? 1 : 0, s->try_again ? 1 : 0,
        s->units, s->target, s->tolerance, s->units_max ? s->units_max : 1,
        (double)s->servo_deg, (unsigned long)s->hold_left_ms, riddle_text);
    if (n < 0) return 0;
    return ((size_t)n < size) ? (size_t)n : size - 1;
}

/* Apply a /cmd?a=... action coming from the page. */
static void http_apply_command(const char *action) {
    if (strcmp(action, "close") == 0) {
        arrow_held = WEB_ARROW_CLOSE;
        arrow_last_ms = now_ms();
    } else if (strcmp(action, "open") == 0) {
        arrow_held = WEB_ARROW_OPEN;
        arrow_last_ms = now_ms();
    } else if (strcmp(action, "stop") == 0) {
        arrow_held = WEB_ARROW_NONE;
    } else if (strcmp(action, "start") == 0) {
        start_pending = true;
    }
}

/* Parse the request line and prepare head/body of the response. */
static void http_build_response(http_conn_t *c, const char *req) {
    const char *status = "200 OK";
    const char *type   = "application/json";
    char path[64] = "";

    /* Request line: "GET /path HTTP/1.1" */
    if (strncmp(req, "GET ", 4) == 0) {
        size_t i = 0;
        const char *p = req + 4;
        while (p[i] && p[i] != ' ' && p[i] != '\r' && i < sizeof(path) - 1) {
            path[i] = p[i];
            i++;
        }
        path[i] = '\0';
    }

    request_count++;

    if (strcmp(path, "/") == 0 || strcmp(path, "/index.html") == 0) {
        type = "text/html; charset=utf-8";
        c->body = WEB_PAGE_HTML;
        c->body_len = sizeof(WEB_PAGE_HTML) - 1;
    } else if (strcmp(path, "/status") == 0) {
        c->body = c->dyn;
        c->body_len = http_status_json(c->dyn, sizeof(c->dyn));
    } else if (strncmp(path, "/cmd?a=", 7) == 0) {
        http_apply_command(path + 7);
        c->body = c->dyn;
        c->body_len = http_status_json(c->dyn, sizeof(c->dyn));
    } else {
        status = (path[0] == '\0') ? "405 Method Not Allowed" : "404 Not Found";
        type = "text/plain";
        c->body = c->dyn;
        c->body_len = (size_t)snprintf(c->dyn, sizeof(c->dyn), "%s\n", status);
    }

    int n = snprintf(c->head, sizeof(c->head),
        "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %u\r\n"
        "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
        status, type, (unsigned)c->body_len);
    c->head_len = (n > 0 && (size_t)n < sizeof(c->head)) ? (size_t)n : 0;
    c->head_off = 0;
    c->body_off = 0;
    c->total = c->head_len + c->body_len;
    c->acked = 0;
}

/* ---- lwIP callbacks ---- */

static err_t http_on_recv(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err) {
    http_conn_t *c = (http_conn_t *)arg;
    if (!c) {                       /* connection already released */
        if (p) pbuf_free(p);
        return ERR_OK;
    }
    if (!p) {                       /* browser closed its side */
        return http_close(c);
    }
    if (err != ERR_OK) {
        pbuf_free(p);
        return err;
    }
    tcp_recved(pcb, p->tot_len);

    if (!c->responded) {            /* answer the first request only */
        size_t n = pbuf_copy_partial(p, req_buf, sizeof(req_buf) - 1, 0);
        req_buf[n] = '\0';
        c->responded = true;
        http_build_response(c, req_buf);
        http_send_more(c);
    }
    pbuf_free(p);
    return ERR_OK;
}

static err_t http_on_sent(void *arg, struct tcp_pcb *pcb, u16_t len) {
    (void)pcb;
    http_conn_t *c = (http_conn_t *)arg;
    if (!c) return ERR_OK;
    c->acked += len;
    if (c->acked >= c->total) {
        return http_close(c);       /* everything delivered */
    }
    http_send_more(c);
    return ERR_OK;
}

static void http_on_err(void *arg, err_t err) {
    (void)err;
    http_conn_t *c = (http_conn_t *)arg;
    if (c) {                        /* lwIP already freed the pcb */
        c->in_use = false;
        c->pcb = NULL;
    }
}

static err_t http_on_poll(void *arg, struct tcp_pcb *pcb) {
    (void)pcb;
    http_conn_t *c = (http_conn_t *)arg;
    if (!c) return ERR_OK;
    return http_close(c);           /* idle too long: drop it */
}

static err_t http_on_accept(void *arg, struct tcp_pcb *pcb, err_t err) {
    (void)arg;
    if (err != ERR_OK || pcb == NULL) return ERR_VAL;

    http_conn_t *c = NULL;
    for (int i = 0; i < HTTP_MAX_CONNS; i++) {
        if (!conns[i].in_use) { c = &conns[i]; break; }
    }
    if (!c) {                       /* too many at once: refuse this one */
        tcp_abort(pcb);
        return ERR_ABRT;
    }

    memset(c, 0, sizeof(*c));
    c->in_use = true;
    c->pcb = pcb;
    tcp_arg(pcb, c);
    tcp_recv(pcb, http_on_recv);
    tcp_sent(pcb, http_on_sent);
    tcp_err(pcb, http_on_err);
    tcp_poll(pcb, http_on_poll, HTTP_POLL_TICKS);
    return ERR_OK;
}

/* ------------------------------------------------------------------ */
/* Public API                                                          */
/* ------------------------------------------------------------------ */

bool web_init(const char *ssid, const char *password, const char *riddle,
              uint32_t arrow_timeout) {
    riddle_text = riddle ? riddle : "";
    arrow_timeout_ms = arrow_timeout;
    memset(conns, 0, sizeof(conns));
    memset(&shared_status, 0, sizeof(shared_status));
    shared_status.units_max = 1;

    if (cyw43_arch_init() != 0) {
        return false;
    }
    cyw43_arch_enable_ap_mode(ssid, password, CYW43_AUTH_WPA2_AES_PSK);

    /* The cyw43 driver gives the access point 192.168.4.1 / 255.255.255.0 */
    ip4_addr_t ip, mask;
    ip.addr = PP_HTONL(CYW43_DEFAULT_IP_AP_ADDRESS);
    mask.addr = PP_HTONL(CYW43_DEFAULT_IP_MASK);
    ip4addr_ntoa_r(&ip, ip_text, sizeof(ip_text));

    bool ok = true;
    cyw43_arch_lwip_begin();

    if (!dhcp_server_start(&cyw43_state.netif[CYW43_ITF_AP], &ip, &mask)) {
        ok = false;
    }

    struct tcp_pcb *pcb = tcp_new_ip_type(IPADDR_TYPE_ANY);
    if (!pcb || tcp_bind(pcb, IP_ANY_TYPE, HTTP_PORT) != ERR_OK) {
        if (pcb) tcp_close(pcb);
        ok = false;
    } else {
        struct tcp_pcb *listener = tcp_listen_with_backlog(pcb, 4);
        if (!listener) {
            tcp_close(pcb);
            ok = false;
        } else {
            tcp_accept(listener, http_on_accept);
        }
    }

    cyw43_arch_lwip_end();
    return ok;
}

void web_publish(const web_status_t *st) {
    cyw43_arch_lwip_begin();
    shared_status = *st;
    cyw43_arch_lwip_end();
}

web_arrow_t web_get_arrow(uint32_t now) {
    cyw43_arch_lwip_begin();
    web_arrow_t a = arrow_held;
    /* signed difference: a command may have arrived just after `now` was read */
    if (a != WEB_ARROW_NONE && (int32_t)(now - arrow_last_ms) > (int32_t)arrow_timeout_ms) {
        arrow_held = WEB_ARROW_NONE;   /* commands stopped arriving: release */
        a = WEB_ARROW_NONE;
    }
    cyw43_arch_lwip_end();
    return a;
}

bool web_take_start(void) {
    cyw43_arch_lwip_begin();
    bool s = start_pending;
    start_pending = false;
    cyw43_arch_lwip_end();
    return s;
}

const char *web_ip(void) {
    return ip_text;
}

uint32_t web_request_count(void) {
    cyw43_arch_lwip_begin();
    uint32_t n = request_count;
    cyw43_arch_lwip_end();
    return n;
}
