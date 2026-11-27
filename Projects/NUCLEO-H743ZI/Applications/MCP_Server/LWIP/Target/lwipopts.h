/**
  ******************************************************************************
  * File Name          : lwipopts.h
  * Description        : LwIP configuration overriding opt.h defaults.
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */

#ifndef __LWIPOPTS__H__
#define __LWIPOPTS__H__

/* ---------- OS / port ---------- */
#define NO_SYS                          0
#define SYS_LIGHTWEIGHT_PROT            1
#define LWIP_TCPIP_CORE_LOCKING         1
#define LWIP_COMPAT_MUTEX               0
#define LWIP_FREERTOS_CHECK_CORE_LOCKING 0
#define LWIP_PROVIDE_ERRNO              0
#define LWIP_ERRNO_STDINCLUDE           1

/* ---------- Memory ---------- */
#define MEM_ALIGNMENT                   4
#define MEM_SIZE                        ( 14 * 1024 )
/* LwIP heap in D2 SRAM (non-cacheable MPU region, reachable by the ETH DMA) */
#define LWIP_RAM_HEAP_POINTER           0x30004000
#define LWIP_SUPPORT_CUSTOM_PBUF        1
#define MEMP_NUM_UDP_PCB                6
#define MEMP_NUM_TCP_PCB                10

/* Rx buffer size given to the ETH DMA (zero-copy Rx pool in ethernetif.c) */
#define ETH_RX_BUFFER_SIZE              1000

/* ---------- Protocols ---------- */
#define LWIP_ETHERNET                   1
#define LWIP_ARP                        1
#define LWIP_IPV4                       1
#define LWIP_IPV6                       0
#define LWIP_DHCP                       1
#define LWIP_IGMP                       1
#define LWIP_DNS                        1
#define LWIP_DNS_SECURE                 7
#define LWIP_RAW                        1
#define LWIP_UDP                        1
#define LWIP_TCP                        1
#define TCP_MSS                         1460
#define TCP_SND_BUF                     ( 4 * TCP_MSS )
#define TCP_WND                         ( 4 * TCP_MSS )

/* ---------- Netif ---------- */
#define LWIP_NETIF_API                  1
#define LWIP_NETIF_HOSTNAME             1
#define LWIP_NETIF_LINK_CALLBACK        1
#define LWIP_NETIF_STATUS_CALLBACK      0
/* mDNS re-announces itself when the netif address changes (DHCP) */
#define LWIP_NETIF_EXT_STATUS_CALLBACK  1
/* One netif client data slot is used by the mDNS responder */
#define LWIP_NUM_NETIF_CLIENT_DATA      1

/* ---------- Threads (stack sizes in bytes) ---------- */
#define TCPIP_THREAD_NAME               "tcpip"
#define TCPIP_THREAD_STACKSIZE          4096
#define TCPIP_THREAD_PRIO               24
#define TCPIP_MBOX_SIZE                 16
#define DEFAULT_THREAD_STACKSIZE        2048
#define DEFAULT_THREAD_PRIO             3
#define DEFAULT_UDP_RECVMBOX_SIZE       8
#define DEFAULT_TCP_RECVMBOX_SIZE       8
#define DEFAULT_ACCEPTMBOX_SIZE         8
#define DEFAULT_RAW_RECVMBOX_SIZE       8

/* ---------- SNTP (wall clock for the MCP time tools) ---------- */
#include "sys_time.h"
#define SNTP_SERVER_DNS                 1
#define SNTP_SET_SYSTEM_TIME_US( sec, us )    sys_time_set( ( uint32_t ) ( sec ), ( uint32_t ) ( us ) )
/* ---------- mDNS responder (http://<MCP_HOSTNAME>.local) ---------- */
#define LWIP_MDNS_RESPONDER             1
#define MDNS_MAX_SERVICES               1

/* Extra timeouts: 1 for the SNTP client, up to 6 for the mDNS responder */
#define MEMP_NUM_SYS_TIMEOUT            ( LWIP_NUM_SYS_TIMEOUT_INTERNAL + 7 )

/* ---------- APIs ---------- */
#define LWIP_NETCONN                    1
#define LWIP_SO_RCVTIMEO                1
#define LWIP_SOCKET                     0
#define LWIP_STATS                      0

/* ---------- Checksum offload (done by the ETH MAC) ---------- */
#define CHECKSUM_GEN_IP                 0
#define CHECKSUM_GEN_UDP                0
#define CHECKSUM_GEN_TCP                0
#define CHECKSUM_CHECK_IP               0
#define CHECKSUM_CHECK_UDP              0
#define CHECKSUM_CHECK_TCP              0

#endif /* __LWIPOPTS__H__ */
