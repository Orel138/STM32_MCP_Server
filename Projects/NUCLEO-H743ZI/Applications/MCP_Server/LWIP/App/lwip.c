/**
  ******************************************************************************
  * File Name          : LWIP.c
  * Description        : LwIP initialization and DHCP client (native FreeRTOS).
  *                      Derived from the STM32CubeMX generated template.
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

#include "logging_levels.h"
#define LOG_LEVEL    LOG_INFO
#include "logging.h"

#include "lwip.h"
#include "lwip/init.h"
#include "lwip/dhcp.h"
#include "lwip/dns.h"
#include "lwip/apps/mdns.h"

#include "mcp_config.h"
#include "lwip/netifapi.h"

#include "FreeRTOS.h"
#include "task.h"

#define MAX_DHCP_TRIES             4U
#define DHCP_POLL_PERIOD_MS        500U
#define LINK_THREAD_STACK_SIZE     512U
#define LINK_THREAD_PRIO           16U
#define DHCP_THREAD_STACK_SIZE     512U
#define DHCP_THREAD_PRIO           15U
#define IP_STR_LEN                 16U

typedef enum
{
    DHCP_OFF = 0,
    DHCP_START,
    DHCP_WAIT_ADDRESS,
    DHCP_ADDRESS_ASSIGNED,
    DHCP_TIMEOUT,
    DHCP_LINK_DOWN
} DhcpState_t;

struct netif gnetif;

static volatile DhcpState_t xDhcpState = DHCP_OFF;

static void prvLogAddress( const char * pcPrefix, struct netif * netif )
{
    char cIp[ IP_STR_LEN ];

    ( void ) ip4addr_ntoa_r( netif_ip4_addr( netif ), cIp, sizeof( cIp ) );
    LogInfo( "%s%s", pcPrefix, cIp );
}

static void prvUseStaticAddress( struct netif * netif )
{
    ip4_addr_t ipaddr;
    ip4_addr_t netmask;
    ip4_addr_t gw;

    IP4_ADDR( &ipaddr, IP_ADDR0, IP_ADDR1, IP_ADDR2, IP_ADDR3 );
    IP4_ADDR( &netmask, NETMASK_ADDR0, NETMASK_ADDR1, NETMASK_ADDR2, NETMASK_ADDR3 );
    IP4_ADDR( &gw, GW_ADDR0, GW_ADDR1, GW_ADDR2, GW_ADDR3 );
    ( void ) netifapi_dhcp_stop( netif );
    ( void ) netifapi_netif_set_addr( netif, &ipaddr, &netmask, &gw );
    /* Most routers also act as DNS relay, needed to resolve the SNTP server name */
    LOCK_TCPIP_CORE();
    dns_setserver( 0, &gw );
    UNLOCK_TCPIP_CORE();
    prvLogAddress( "DHCP timeout, static IP address: ", netif );
}

static void prvDhcpThread( void * argument )
{
    struct netif * netif = ( struct netif * ) argument;

    for( ; ; )
    {
        switch( xDhcpState )
        {
            case DHCP_START:
                LogInfo( "Looking for a DHCP server..." );
                ( void ) netifapi_netif_set_addr( netif, IP4_ADDR_ANY4, IP4_ADDR_ANY4, IP4_ADDR_ANY4 );
                ( void ) netifapi_dhcp_start( netif );
                xDhcpState = DHCP_WAIT_ADDRESS;
                break;

            case DHCP_WAIT_ADDRESS:
            {
                struct dhcp * dhcp = netif_dhcp_data( netif );

                if( dhcp_supplied_address( netif ) )
                {
                    xDhcpState = DHCP_ADDRESS_ASSIGNED;
                    prvLogAddress( "IP address assigned by DHCP: ", netif );
                }
                else if( ( dhcp != NULL ) && ( dhcp->tries > MAX_DHCP_TRIES ) )
                {
                    xDhcpState = DHCP_TIMEOUT;
                    prvUseStaticAddress( netif );
                }
                break;
            }

            case DHCP_LINK_DOWN:
                LogInfo( "Ethernet link down" );
                xDhcpState = DHCP_OFF;
                break;

            default:
                break;
        }

        vTaskDelay( pdMS_TO_TICKS( DHCP_POLL_PERIOD_MS ) );
    }
}

static void ethernet_link_status_updated( struct netif * netif )
{
    xDhcpState = netif_is_up( netif ) ? DHCP_START : DHCP_LINK_DOWN;
}

static void prvMdnsTxt( struct mdns_service * service, void * txt_userdata )
{
    ( void ) txt_userdata;
    ( void ) mdns_resp_add_service_txtitem( service, "path=/mcp", sizeof( "path=/mcp" ) - 1U );
    ( void ) mdns_resp_add_service_txtitem( service, "board=NUCLEO-H743ZI", sizeof( "board=NUCLEO-H743ZI" ) - 1U );
}

/* Answers "<MCP_HOSTNAME>.local" and announces the MCP endpoint as an HTTP service.
 * Must be called with the TCP/IP core locked. */
static void prvMdnsInit( struct netif * netif )
{
    mdns_resp_init();

    if( mdns_resp_add_netif( netif, MCP_HOSTNAME ) != ERR_OK )
    {
        LogError( "mDNS: failed to add netif" );
        return;
    }

    if( mdns_resp_add_service( netif, MCP_MDNS_INSTANCE, "_http", DNSSD_PROTO_TCP, MCP_SERVER_PORT,
                               prvMdnsTxt, NULL ) < 0 )
    {
        LogError( "mDNS: failed to add service" );
        return;
    }

    LogInfo( "mDNS responder started: %s.local", MCP_HOSTNAME );
}

void MX_LWIP_Init( void )
{
    BaseType_t xResult;

    tcpip_init( NULL, NULL );

    LOCK_TCPIP_CORE();
    ( void ) netif_add( &gnetif, IP4_ADDR_ANY4, IP4_ADDR_ANY4, IP4_ADDR_ANY4, NULL, &ethernetif_init, &tcpip_input );
    netif_set_default( &gnetif );
    netif_set_up( &gnetif );
    netif_set_link_callback( &gnetif, ethernet_link_status_updated );
    prvMdnsInit( &gnetif );
    UNLOCK_TCPIP_CORE();

    xResult = xTaskCreate( ethernet_link_thread, "EthLink", LINK_THREAD_STACK_SIZE, &gnetif, LINK_THREAD_PRIO, NULL );
    configASSERT( xResult == pdPASS );

    ethernet_link_status_updated( &gnetif );

    xResult = xTaskCreate( prvDhcpThread, "DHCP", DHCP_THREAD_STACK_SIZE, &gnetif, DHCP_THREAD_PRIO, NULL );
    configASSERT( xResult == pdPASS );
}
