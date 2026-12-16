// lwIP configuration: just enough IPv4 for DHCP, DNS and SNTP.
//
// SRAM is almost all framebuffer, so lwIP's heap - and, with MEMP_MEM_MALLOC,
// every pool and packet buffer - lives in PSRAM (allocated by hw/net.cpp before
// lwIP starts). The CYW43 driver copies packets into its own SRAM buffer before
// any DMA, so nothing DMAs to or from PSRAM.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif
extern void *g_lwip_heap;
void tbp_sntp_set_time(unsigned int utc_seconds);
#ifdef __cplusplus
}
#endif

#define NO_SYS                      1
#define LWIP_SOCKET                 0
#define LWIP_NETCONN                0
#define SYS_LIGHTWEIGHT_PROT        1

#define MEM_LIBC_MALLOC             0
#define MEM_ALIGNMENT               4
#define MEM_SIZE                    (48 * 1024)
#define LWIP_RAM_HEAP_POINTER       g_lwip_heap
#define MEMP_MEM_MALLOC             1
#define PBUF_POOL_SIZE              12
#define MEMP_NUM_SYS_TIMEOUT        (LWIP_NUM_SYS_TIMEOUT_INTERNAL + 2)

#define LWIP_IPV4                   1
#define LWIP_IPV6                   0
#define LWIP_ARP                    1
#define LWIP_ETHERNET               1
#define LWIP_ICMP                   1
#define LWIP_RAW                    0
#define LWIP_UDP                    1
#define LWIP_TCP                    0
#define LWIP_DHCP                   1
#define LWIP_DNS                    1
#define DHCP_DOES_ARP_CHECK         0
#define LWIP_DHCP_DOES_ACD_CHECK    0
#define LWIP_NETIF_STATUS_CALLBACK  1
#define LWIP_NETIF_LINK_CALLBACK    1
#define LWIP_NETIF_HOSTNAME         1
#define LWIP_NETIF_TX_SINGLE_PBUF   1
#define LWIP_CHKSUM_ALGORITHM       3

#define LWIP_STATS                  0
#define LWIP_STATS_DISPLAY          0
#define LWIP_DEBUG                  0

// SNTP: two servers by name, quick retries, the result goes straight to the clock.
#define SNTP_SERVER_DNS             1
#define SNTP_MAX_SERVERS            2
#define SNTP_STARTUP_DELAY          0
#define SNTP_RECV_TIMEOUT           4000
#define SNTP_RETRY_TIMEOUT          4000
#define SNTP_RETRY_TIMEOUT_MAX      8000
#define SNTP_UPDATE_DELAY           (24 * 60 * 60 * 1000)
#define SNTP_SET_SYSTEM_TIME(sec)   tbp_sntp_set_time((unsigned int)(sec))
