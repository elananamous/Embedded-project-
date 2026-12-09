/*
 * dhcp_server.c - Minimal DHCP server (see dhcp_server.h).
 *
 * DHCP message layout (RFC 2131), byte offsets:
 *   0 op | 1 htype | 2 hlen | 3 hops | 4 xid(4) | 8 secs(2) | 10 flags(2)
 *   12 ciaddr | 16 yiaddr | 20 siaddr | 24 giaddr | 28 chaddr(16)
 *   44 sname(64) | 108 file(128) | 236 magic cookie(4) | 240 options...
 */
#include "dhcp_server.h"
#include <string.h>
#include "pico/stdlib.h"
#include "lwip/udp.h"
#include "lwip/pbuf.h"

#define DHCP_SERVER_PORT    67
#define DHCP_CLIENT_PORT    68

#define DHCP_MAX_LEASES     8
#define DHCP_FIRST_HOST     16                  /* .16 .. .23 */
#define DHCP_LEASE_TIME_S   (24u * 60u * 60u)   /* one day    */
#define DHCP_OFFER_HOLD_MS  10000u              /* reserve an offered address for 10 s */

#define DHCP_MSG_MAX        548
#define DHCP_MIN_REPLY      300                 /* some clients reject shorter packets */

/* Field offsets */
#define OFF_OP      0
#define OFF_XID     4
#define OFF_FLAGS   10
#define OFF_CIADDR  12
#define OFF_YIADDR  16
#define OFF_SIADDR  20
#define OFF_GIADDR  24
#define OFF_CHADDR  28
#define OFF_MAGIC   236
#define OFF_OPTIONS 240

/* Message types (option 53) */
#define DHCPDISCOVER 1
#define DHCPOFFER    2
#define DHCPREQUEST  3
#define DHCPACK      5
#define DHCPNAK      6
#define DHCPRELEASE  7

/* Option codes */
#define OPT_PAD         0
#define OPT_SUBNET_MASK 1
#define OPT_ROUTER      3
#define OPT_DNS         6
#define OPT_REQUESTED_IP 50
#define OPT_LEASE_TIME  51
#define OPT_MSG_TYPE    53
#define OPT_SERVER_ID   54
#define OPT_END         255

static const uint8_t MAGIC_COOKIE[4] = { 99, 130, 83, 99 };

typedef struct {
    bool     used;
    uint8_t  mac[6];
    uint32_t expires_ms;
} dhcp_lease_t;

static struct {
    struct udp_pcb *pcb;
    struct netif   *nif;
    ip4_addr_t      server_ip;
    ip4_addr_t      netmask;
    dhcp_lease_t    leases[DHCP_MAX_LEASES];
} dhcp;

/* lwIP callbacks never run concurrently, so static buffers are safe and
 * keep large arrays off the (small) interrupt stack. */
static uint8_t rx_buf[DHCP_MSG_MAX];
static uint8_t tx_buf[DHCP_MSG_MAX];

static uint32_t now_ms(void) {
    return to_ms_since_boot(get_absolute_time());
}

/* Address handed out for lease slot i: same subnet as the server, host part .16+i */
static void lease_ip(int i, ip4_addr_t *out) {
    IP4_ADDR(out, ip4_addr1(&dhcp.server_ip), ip4_addr2(&dhcp.server_ip),
             ip4_addr3(&dhcp.server_ip), DHCP_FIRST_HOST + i);
}

static int lease_find(const uint8_t *mac) {
    for (int i = 0; i < DHCP_MAX_LEASES; i++) {
        if (dhcp.leases[i].used && memcmp(dhcp.leases[i].mac, mac, 6) == 0) return i;
    }
    return -1;
}

/* Find a free or expired slot and reserve it for this MAC. */
static int lease_alloc(const uint8_t *mac, uint32_t hold_ms) {
    uint32_t t = now_ms();
    for (int i = 0; i < DHCP_MAX_LEASES; i++) {
        dhcp_lease_t *l = &dhcp.leases[i];
        bool expired = l->used && (int32_t)(t - l->expires_ms) >= 0;
        if (!l->used || expired) {
            l->used = true;
            memcpy(l->mac, mac, 6);
            l->expires_ms = t + hold_ms;
            return i;
        }
    }
    return -1;   /* all addresses in use */
}

/* Search the options area for `code`. Returns a pointer to its data
 * (and its length in *len), or NULL if not present. */
static const uint8_t *option_find(const uint8_t *msg, size_t msg_len, uint8_t code, uint8_t *len) {
    size_t i = OFF_OPTIONS;
    while (i < msg_len) {
        uint8_t c = msg[i];
        if (c == OPT_END) break;
        if (c == OPT_PAD) { i++; continue; }
        if (i + 1 >= msg_len) break;
        uint8_t l = msg[i + 1];
        if (i + 2 + l > msg_len) break;
        if (c == code) {
            *len = l;
            return &msg[i + 2];
        }
        i += 2u + l;
    }
    return NULL;
}

/* Append an option (code, length, data) to the reply at position *pos. */
static void option_put(size_t *pos, uint8_t code, uint8_t len, const void *data) {
    if (*pos + 2u + len >= DHCP_MSG_MAX) return;
    tx_buf[(*pos)++] = code;
    tx_buf[(*pos)++] = len;
    memcpy(&tx_buf[*pos], data, len);
    *pos += len;
}

/* Build and broadcast a reply (OFFER / ACK / NAK) for the request in rx_buf. */
static void dhcp_reply(uint8_t type, int lease) {
    memset(tx_buf, 0, sizeof(tx_buf));
    tx_buf[OFF_OP] = 2;                     /* BOOTREPLY */
    tx_buf[1] = rx_buf[1];                  /* htype     */
    tx_buf[2] = rx_buf[2];                  /* hlen      */
    memcpy(&tx_buf[OFF_XID], &rx_buf[OFF_XID], 4);
    memcpy(&tx_buf[OFF_FLAGS], &rx_buf[OFF_FLAGS], 2);
    memcpy(&tx_buf[OFF_GIADDR], &rx_buf[OFF_GIADDR], 4);
    memcpy(&tx_buf[OFF_CHADDR], &rx_buf[OFF_CHADDR], 16);
    memcpy(&tx_buf[OFF_MAGIC], MAGIC_COOKIE, 4);

    if (type != DHCPNAK) {
        ip4_addr_t yi;
        lease_ip(lease, &yi);
        memcpy(&tx_buf[OFF_YIADDR], &yi.addr, 4);           /* "your" address */
        memcpy(&tx_buf[OFF_SIADDR], &dhcp.server_ip.addr, 4);
    }

    size_t pos = OFF_OPTIONS;
    option_put(&pos, OPT_MSG_TYPE, 1, &type);
    option_put(&pos, OPT_SERVER_ID, 4, &dhcp.server_ip.addr);
    if (type != DHCPNAK) {
        uint8_t lease_be[4] = {
            (uint8_t)(DHCP_LEASE_TIME_S >> 24), (uint8_t)(DHCP_LEASE_TIME_S >> 16),
            (uint8_t)(DHCP_LEASE_TIME_S >> 8),  (uint8_t)(DHCP_LEASE_TIME_S)
        };
        option_put(&pos, OPT_LEASE_TIME, 4, lease_be);
        option_put(&pos, OPT_SUBNET_MASK, 4, &dhcp.netmask.addr);
        option_put(&pos, OPT_ROUTER, 4, &dhcp.server_ip.addr);
        option_put(&pos, OPT_DNS, 4, &dhcp.server_ip.addr);
    }
    tx_buf[pos++] = OPT_END;
    if (pos < DHCP_MIN_REPLY) pos = DHCP_MIN_REPLY;   /* zero padding */

    struct pbuf *p = pbuf_alloc(PBUF_TRANSPORT, (u16_t)pos, PBUF_RAM);
    if (!p) return;
    pbuf_take(p, tx_buf, (u16_t)pos);
    /* The client has no IP yet, so the reply is broadcast on the AP interface */
    udp_sendto_if(dhcp.pcb, p, IP_ADDR_BROADCAST, DHCP_CLIENT_PORT, dhcp.nif);
    pbuf_free(p);
}

static void dhcp_on_recv(void *arg, struct udp_pcb *pcb, struct pbuf *p,
                         const ip_addr_t *src, u16_t port) {
    (void)arg; (void)pcb; (void)src; (void)port;

    size_t len = pbuf_copy_partial(p, rx_buf, sizeof(rx_buf), 0);
    pbuf_free(p);

    /* Must be a BOOTREQUEST carrying the DHCP magic cookie */
    if (len < OFF_OPTIONS + 3 || rx_buf[OFF_OP] != 1 ||
        memcmp(&rx_buf[OFF_MAGIC], MAGIC_COOKIE, 4) != 0) {
        return;
    }

    uint8_t olen = 0;
    const uint8_t *type_opt = option_find(rx_buf, len, OPT_MSG_TYPE, &olen);
    if (!type_opt || olen != 1) return;

    const uint8_t *mac = &rx_buf[OFF_CHADDR];
    int lease = lease_find(mac);

    switch (type_opt[0]) {
    case DHCPDISCOVER:
        if (lease < 0) lease = lease_alloc(mac, DHCP_OFFER_HOLD_MS);
        if (lease >= 0) dhcp_reply(DHCPOFFER, lease);
        break;

    case DHCPREQUEST: {
        if (lease < 0) lease = lease_alloc(mac, DHCP_OFFER_HOLD_MS);
        if (lease < 0) return;

        /* Which address is the client asking for? (option 50, or ciaddr when renewing) */
        ip4_addr_t wanted, ours;
        const uint8_t *req = option_find(rx_buf, len, OPT_REQUESTED_IP, &olen);
        if (req && olen == 4) memcpy(&wanted.addr, req, 4);
        else                  memcpy(&wanted.addr, &rx_buf[OFF_CIADDR], 4);
        lease_ip(lease, &ours);

        if (!ip4_addr_isany_val(wanted) && !ip4_addr_eq(&wanted, &ours)) {
            dhcp_reply(DHCPNAK, lease);    /* client must start over with DISCOVER */
            return;
        }
        dhcp.leases[lease].expires_ms = now_ms() + DHCP_LEASE_TIME_S * 1000u;
        dhcp_reply(DHCPACK, lease);
        break;
    }

    case DHCPRELEASE:
        if (lease >= 0) dhcp.leases[lease].used = false;
        break;

    default:
        break;   /* DECLINE / INFORM: ignore */
    }
}

bool dhcp_server_start(struct netif *nif, const ip4_addr_t *server_ip, const ip4_addr_t *netmask) {
    memset(&dhcp, 0, sizeof(dhcp));
    dhcp.nif = nif;
    ip4_addr_copy(dhcp.server_ip, *server_ip);
    ip4_addr_copy(dhcp.netmask, *netmask);

    dhcp.pcb = udp_new();
    if (!dhcp.pcb) return false;
    ip_set_option(dhcp.pcb, SOF_BROADCAST);
    if (udp_bind(dhcp.pcb, IP_ANY_TYPE, DHCP_SERVER_PORT) != ERR_OK) {
        udp_remove(dhcp.pcb);
        dhcp.pcb = NULL;
        return false;
    }
    udp_recv(dhcp.pcb, dhcp_on_recv, NULL);
    return true;
}
