/*
 * dhcp_server.h - Minimal DHCP server for the Pico W access point.
 *
 * When a phone or laptop joins the Pico W's Wi-Fi network it asks for an
 * IP address (DHCP). This server hands out addresses .16 - .23 in the
 * access point's subnet (e.g. 192.168.4.16) and tells the client that the
 * Pico (192.168.4.1) is its gateway.
 *
 * Supports DISCOVER -> OFFER, REQUEST -> ACK/NAK and RELEASE, which is all
 * that phones and laptops need.
 */
#ifndef DHCP_SERVER_H
#define DHCP_SERVER_H

#include <stdbool.h>
#include "lwip/ip4_addr.h"
#include "lwip/netif.h"

/* Start listening on UDP port 67. Must be called with the lwIP lock held
 * (between cyw43_arch_lwip_begin / cyw43_arch_lwip_end). */
bool dhcp_server_start(struct netif *nif, const ip4_addr_t *server_ip, const ip4_addr_t *netmask);

#endif /* DHCP_SERVER_H */
