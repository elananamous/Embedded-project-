/*
 * lwipopts.h - Configuration of the lwIP TCP/IP stack (Pico W builds only).
 *
 * FreeRTOS setup (NO_SYS = 0): lwIP runs in its own "tcpip" task and our
 * web server uses the raw callback API inside it. Enough buffers for a small
 * web server that serves one page, frequent small requests (live status +
 * arrow commands) and one 80 KB voice clip download.
 */
#ifndef LWIPOPTS_H
#define LWIPOPTS_H

/* ---- System ---- */
#define NO_SYS                      0       /* FreeRTOS: lwIP has its own task */
#define LWIP_SOCKET                 0       /* raw API only                   */
#define LWIP_NETCONN                0
#define MEM_LIBC_MALLOC             0       /* lwIP manages its own heap      */
#define MEM_ALIGNMENT               4
#define MEM_SIZE                    24000   /* heap for copied TX data: TX_SINGLE_PBUF below makes
                                               lwIP copy EVERY write here, so it must hold a full
                                               send window (16.5 KB page, 80 KB clip in pieces) */

/* ---- Buffers / control blocks ---- */
#define PBUF_POOL_SIZE              24
#define MEMP_NUM_TCP_SEG            32
#define MEMP_NUM_TCP_PCB            12      /* browser opens many short connections */
#define MEMP_NUM_ARP_QUEUE          10

/* ---- Protocols ---- */
#define LWIP_IPV4                   1
#define LWIP_ARP                    1
#define LWIP_ETHERNET               1
#define LWIP_ICMP                   1       /* answers ping                    */
#define LWIP_RAW                    1
#define LWIP_UDP                    1       /* used by our DHCP server         */
#define LWIP_TCP                    1       /* used by our HTTP server         */
#define LWIP_DHCP                   1       /* client side, needed by the cyw43 driver */
#define LWIP_DNS                    1
#define LWIP_TCP_KEEPALIVE          1
#define DHCP_DOES_ARP_CHECK         0
#define LWIP_DHCP_DOES_ACD_CHECK    0

/* ---- TCP tuning ---- */
#define TCP_MSS                     1460
#define TCP_WND                     (8 * TCP_MSS)
#define TCP_SND_BUF                 (8 * TCP_MSS)
#define TCP_SND_QUEUELEN            ((4 * (TCP_SND_BUF) + (TCP_MSS - 1)) / (TCP_MSS))

/* ---- Network interface ---- */
#define LWIP_NETIF_STATUS_CALLBACK  1
#define LWIP_NETIF_LINK_CALLBACK    1
#define LWIP_NETIF_HOSTNAME         1
#define LWIP_NETIF_TX_SINGLE_PBUF   1
#define LWIP_CHKSUM_ALGORITHM       3

/* ---- FreeRTOS integration (lwIP's tcpip task + mailboxes) ---- */
#define TCPIP_THREAD_STACKSIZE      1024
#define TCPIP_THREAD_PRIO           5       /* above all app tasks: the web stays responsive; it only runs when packets arrive */
#define DEFAULT_THREAD_STACKSIZE    1024
#define TCPIP_MBOX_SIZE             8
#define DEFAULT_RAW_RECVMBOX_SIZE   8
#define DEFAULT_UDP_RECVMBOX_SIZE   8
#define DEFAULT_TCP_RECVMBOX_SIZE   8
#define DEFAULT_ACCEPTMBOX_SIZE     8
#define LWIP_TIMEVAL_PRIVATE        0
#define LWIP_TCPIP_CORE_LOCKING_INPUT 1

/* ---- No statistics / debug output ---- */
#define MEM_STATS                   0
#define SYS_STATS                   0
#define MEMP_STATS                  0
#define LINK_STATS                  0
#define LWIP_STATS                  0

#endif /* LWIPOPTS_H */
