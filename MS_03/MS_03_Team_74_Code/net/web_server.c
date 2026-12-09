/*
 * web_server.c - Wi-Fi access point + tiny HTTP server (see web_server.h).
 *
 * Built on lwIP's raw TCP API. Each browser request is one short TCP
 * connection: read the request line, queue the response, close once the
 * browser has acknowledged every byte. Large bodies (the page, the 80 KB voice
 * clip) are sent in pieces as the TCP send buffer frees up (http_on_sent).
 *
 * Concurrency (FreeRTOS): lwIP runs our callbacks in its own tcpip task. They
 * never touch game data directly: requests become app_event_t messages for
 * control_task (app_post_event) and answers are built from a copy of the
 * mutex-protected status (app_status_get). The connection table below is only
 * used inside lwIP callbacks, i.e. by one task.
 */
#include "web_server.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/cyw43_arch.h"
#include "lwip/tcp.h"
#include "FreeRTOS.h"
#include "task.h"
#include "dhcp_server.h"
#include "web_page.h"           /* generated from web_page.html at build time */
#include "app_ipc.h"
#include "config.h"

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
    char            dyn[768];           /* small generated bodies (JSON)      */
    const char     *body;               /* dyn, WEB_PAGE_HTML or the clip     */
    size_t          body_len, body_off;
    size_t          total, acked;       /* bytes queued in total / acked      */
    size_t          acked_at_poll;      /* progress check for slow transfers  */
    bool            write_err_logged;
} http_conn_t;

static http_conn_t conns[HTTP_MAX_CONNS];
static char        req_buf[HTTP_REQ_MAX];   /* callbacks never overlap */
static const char *riddle_text = "";
static char        ip_text[16] = "0.0.0.0";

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
        if (n > TCP_MSS) n = TCP_MSS;   /* one packet at a time: small copies into MEM_SIZE */
        /* lwipopts.h sets LWIP_NETIF_TX_SINGLE_PBUF, so lwIP copies every write
         * anyway; say so explicitly. */
        u8_t flags = TCP_WRITE_FLAG_COPY;
        if (c->body_off + n < c->body_len) flags |= TCP_WRITE_FLAG_MORE;
        err_t e = tcp_write(pcb, c->body + c->body_off, (u16_t)n, flags);
        if (e != ERR_OK) {              /* out of buffer space: continue when data is acked */
            if (!c->write_err_logged) {
                app_log("[HTTP] tcp_write refused (%d) at %u of %u - will retry\n",
                        e, (unsigned)c->body_off, (unsigned)c->body_len);
                c->write_err_logged = true;
            }
            break;
        }
        c->body_off += n;
    }
out:
    tcp_output(pcb);
}

/* ---------- names the page understands (see web_page.html) ---------- */
static const char *msg_name(game_msg_t m) {
    switch (m) {
        case MSG_WRONG:      return "wrong";
        case MSG_UNCLEAR:    return "unclear";
        case MSG_AI_OFFLINE: return "ai_offline";
        case MSG_TRY_AGAIN:  return "try_again";
        case MSG_SUCCESS:    return "success";
        default:             return "none";
    }
}
static const char *led_name(led_mode_t l) {
    switch (l) {
        case LED_LISTEN:     return "listen";
        case LED_RED:        return "red";
        case LED_BLUE:       return "blue";
        case LED_GREEN:      return "green";
        case LED_FAIL_FLASH: return "flash";
        default:             return "off";
    }
}
static const char *motor_name(motor_state_t m) {
    switch (m) {
        case MOTOR_STATE_RELEASE: return "release";
        case MOTOR_STATE_FAIL:    return "fail";
        default:                  return "stopped";
    }
}

/* GET /status: the whole station as JSON. */
static size_t http_status_json(char *buf, size_t size) {
    app_status_t s;
    app_status_get(&s);
    int n = snprintf(buf, size,
        "{\"state\":\"%s\",\"msg\":\"%s\",\"riddle\":\"%s\",\"heard\":\"%s\","
        "\"ai_online\":%s,\"units\":%u,\"target\":%d,\"tol\":%d,\"max\":%d,"
        "\"servo\":%.1f,\"servo_open\":%.1f,\"servo_closed\":%.1f,\"led\":\"%s\","
        "\"motor\":\"%s\",\"hold_left\":%lu}",
        game_state_name(s.state), msg_name(s.msg), riddle_text, s.heard,
        s.ai_online ? "true" : "false", s.units, GRIP_TARGET_UNITS, GRIP_TOL_ENTER,
        FSR_UNITS_MAX, (double)s.servo_deg, (double)GRIP_OPEN_DEG, (double)GRIP_CLOSED_DEG,
        led_name(s.led), motor_name(s.motor), (unsigned long)s.hold_left_ms);
    if (n < 0) return 0;
    return ((size_t)n < size) ? (size_t)n : size - 1;
}

/* GET /cmd?a=...: a button on the page -> an event for control_task. */
static void http_apply_command(const char *action) {
    app_event_t ev = {0};
    if      (strcmp(action, "speak") == 0) ev.type = EV_SPEAK;
    else if (strcmp(action, "start") == 0) ev.type = EV_START;
    else if (strcmp(action, "again") == 0) ev.type = EV_PLAY_AGAIN;
    else if (strcmp(action, "close") == 0) { ev.type = EV_ARROW; ev.arrow = 1; }
    else if (strcmp(action, "open")  == 0) { ev.type = EV_ARROW; ev.arrow = -1; }
    else if (strcmp(action, "stop")  == 0) { ev.type = EV_ARROW; ev.arrow = 0; }
    else return;
    app_post_event(&ev);
}

/* Copy query parameter `key` from "a=1&b=2" into out, URL-decoded, keeping only
 * letters, digits, spaces, apostrophes and hyphens (it ends up inside JSON). */
static void query_param(const char *query, const char *key, char *out, size_t size) {
    size_t klen = strlen(key), w = 0;
    out[0] = '\0';
    for (const char *p = query; p && *p; ) {
        if (strncmp(p, key, klen) == 0 && p[klen] == '=') {
            for (p += klen + 1; *p && *p != '&' && w + 1 < size; p++) {
                char c = *p;
                if (c == '+') {
                    c = ' ';
                } else if (c == '%' && isxdigit((unsigned char)p[1]) && isxdigit((unsigned char)p[2])) {
                    char hex[3] = { p[1], p[2], 0 };
                    c = (char)strtol(hex, NULL, 16);
                    p += 2;
                }
                if (isalnum((unsigned char)c) || c == ' ' || c == '\'' || c == '-') out[w++] = c;
            }
            out[w] = '\0';
            return;
        }
        p = strchr(p, '&');
        if (p) p++;
    }
}

/* GET /ai/result?r=...&text=...: the laptop's verdict -> control_task. */
static void http_apply_ai_result(const char *query) {
    char verdict[16];
    app_event_t ev = { .type = EV_AI_RESULT };
    query_param(query, "r", verdict, sizeof verdict);
    query_param(query, "text", ev.heard, sizeof ev.heard);
    if      (strcmp(verdict, "correct") == 0) ev.ai = AI_CORRECT;
    else if (strcmp(verdict, "wrong")   == 0) ev.ai = AI_WRONG;
    else if (strcmp(verdict, "unclear") == 0) ev.ai = AI_UNCLEAR;
    else return;
    app_post_event(&ev);
}

/* Parse the request line and prepare head/body of the response. */
static void http_build_response(http_conn_t *c, const char *req) {
    const char *status = "200 OK";
    const char *type   = "application/json";
    char path[128] = "";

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
    c->body = c->dyn;
    c->body_len = 0;

    if (strcmp(path, "/") == 0 || strcmp(path, "/index.html") == 0) {
        type = "text/html; charset=utf-8";
        c->body = WEB_PAGE_HTML;
        c->body_len = sizeof(WEB_PAGE_HTML) - 1;
    } else if (strcmp(path, "/status") == 0) {
        c->body_len = http_status_json(c->dyn, sizeof(c->dyn));
    } else if (strncmp(path, "/cmd?a=", 7) == 0) {
        http_apply_command(path + 7);
        c->body_len = http_status_json(c->dyn, sizeof(c->dyn));
    } else if (strcmp(path, "/ai/clip") == 0) {
        /* The laptop polls here; hand out each finished clip exactly once. */
        app_status_note_ai_poll(app_now_ms());
        if (xEventGroupGetBits(g_audio_events) & AUDIO_CLIP_READY) {
            xEventGroupClearBits(g_audio_events, AUDIO_CLIP_READY);
            xEventGroupSetBits(g_audio_events, AUDIO_CLIP_TAKEN);
            type = "audio/wav";
            c->body = (const char *)audio_clip_data();
            c->body_len = audio_clip_bytes();
        } else {
            status = "204 No Content";
            type = "text/plain";
        }
    } else if (strncmp(path, "/ai/result?", 11) == 0) {
        http_apply_ai_result(path + 11);
        type = "text/plain";
        c->body_len = (size_t)snprintf(c->dyn, sizeof(c->dyn), "ok\n");
    } else {
        status = (path[0] == '\0') ? "405 Method Not Allowed" : "404 Not Found";
        type = "text/plain";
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
    if (strcmp(path, "/status") != 0 && strcmp(path, "/ai/clip") != 0)   /* skip the frequent polls */
        app_log("[HTTP] GET %s -> %s (%u bytes)\n", path, status, (unsigned)c->total);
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
    http_conn_t *c = (http_conn_t *)arg;
    app_log("[HTTP] connection error %d (sent %u of %u)\n", err,
            c ? (unsigned)c->acked : 0u, c ? (unsigned)c->total : 0u);
    if (c) {                        /* lwIP already freed the pcb */
        c->in_use = false;
        c->pcb = NULL;
    }
}

static err_t http_on_poll(void *arg, struct tcp_pcb *pcb) {
    (void)pcb;
    http_conn_t *c = (http_conn_t *)arg;
    if (!c) return ERR_OK;
    if (c->responded && c->acked < c->total && c->acked > c->acked_at_poll) {
        c->acked_at_poll = c->acked;   /* still making progress (e.g. the 80 KB clip): keep it */
        http_send_more(c);
        return ERR_OK;
    }
    app_log("[HTTP] idle close (sent %u of %u)\n", (unsigned)c->acked, (unsigned)c->total);
    return http_close(c);           /* no progress for 5 s: drop it */
}

static err_t http_on_accept(void *arg, struct tcp_pcb *pcb, err_t err) {
    (void)arg;
    if (err != ERR_OK || pcb == NULL) return ERR_VAL;

    http_conn_t *c = NULL;
    for (int i = 0; i < HTTP_MAX_CONNS; i++) {
        if (!conns[i].in_use) { c = &conns[i]; break; }
    }
    if (!c) {                       /* too many at once: refuse this one */
        app_log("[HTTP] too many connections, refused\n");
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

bool web_init(const char *ssid, const char *password, const char *riddle) {
    riddle_text = riddle ? riddle : "";
    memset(conns, 0, sizeof(conns));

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
    cyw43_arch_lwip_begin();             /* not in the tcpip task: take the lwIP lock */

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

const char *web_ip(void) {
    return ip_text;
}

/* Starts the network once (cyw43 must be initialised from a task), then ends.
 * Priority 2: start-up only. */
void network_task(void *arg) {
    (void)arg;
    if (web_init(WIFI_SSID, WIFI_PASSWORD, WEB_RIDDLE)) {
        app_log("[NET] Wi-Fi \"%s\" (password \"%s\") -> http://%s\n", WIFI_SSID, WIFI_PASSWORD, web_ip());
    } else {
        app_log("[NET] Wi-Fi FAILED to start - is this a genuine Pico W?\n");
    }
    vTaskDelete(NULL);
}
