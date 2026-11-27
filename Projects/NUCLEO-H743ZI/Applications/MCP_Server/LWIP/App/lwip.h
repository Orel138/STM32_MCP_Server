/**
  ******************************************************************************
  * File Name          : LWIP.h
  * Description        : LwIP initialization (native FreeRTOS API).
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

#ifndef __mx_lwip_H
#define __mx_lwip_H

#include "lwip/opt.h"
#include "lwip/netif.h"
#include "lwip/tcpip.h"
#include "ethernetif.h"

/* Static IPv4 configuration used when no DHCP server answers */
#define IP_ADDR0         ( ( uint8_t ) 192U )
#define IP_ADDR1         ( ( uint8_t ) 168U )
#define IP_ADDR2         ( ( uint8_t ) 1U )
#define IP_ADDR3         ( ( uint8_t ) 142U )

#define NETMASK_ADDR0    ( ( uint8_t ) 255U )
#define NETMASK_ADDR1    ( ( uint8_t ) 255U )
#define NETMASK_ADDR2    ( ( uint8_t ) 255U )
#define NETMASK_ADDR3    ( ( uint8_t ) 0U )

#define GW_ADDR0         ( ( uint8_t ) 192U )
#define GW_ADDR1         ( ( uint8_t ) 168U )
#define GW_ADDR2         ( ( uint8_t ) 1U )
#define GW_ADDR3         ( ( uint8_t ) 1U )

extern struct netif gnetif;

void MX_LWIP_Init( void );

#endif /* __mx_lwip_H */
