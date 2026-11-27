/**
  ******************************************************************************
  * File Name          : ethernetif.c
  * Description        : LwIP <-> STM32H7 ETH HAL glue (native FreeRTOS API).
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

#include <string.h>

#include "main.h"
#include "lwip/opt.h"
#include "lwip/timeouts.h"
#include "netif/ethernet.h"
#include "netif/etharp.h"
#include "lwip/ethip6.h"
#include "lwip/tcpip.h"
#include "ethernetif.h"
#include "lan8742.h"

#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"

#include "mcp_config.h"

#define TIME_WAITING_FOR_INPUT          ( portMAX_DELAY )
#define ETHIF_TX_TIMEOUT_MS             ( 2000U )
#define INTERFACE_THREAD_STACK_SIZE     ( 512U )
#define INTERFACE_THREAD_PRIO           ( 32U )
#define LINK_POLL_PERIOD_MS             ( 100U )

#define IFNAME0 's'
#define IFNAME1 't'

/*
 * Zero-copy mode:
 *  - Rx buffers are allocated from a LwIP memory pool placed in D2 SRAM,
 *  - Tx buffers are the LwIP pbufs themselves.
 * ETH_RX_BUFFER_SIZE is defined in lwipopts.h.
 */
typedef enum
{
    RX_ALLOC_OK    = 0x00,
    RX_ALLOC_ERROR = 0x01
} RxAllocStatusTypeDef;

typedef struct
{
    struct pbuf_custom pbuf_custom;
    uint8_t buff[ ( ETH_RX_BUFFER_SIZE + 31 ) & ~31 ] __ALIGNED( 32 );
} RxBuff_t;

#define ETH_RX_BUFFER_CNT    12U
LWIP_MEMPOOL_DECLARE( RX_POOL, ETH_RX_BUFFER_CNT, sizeof( RxBuff_t ), "Zero-copy RX PBUF pool" );

static volatile uint8_t RxAllocStatus;

ETH_DMADescTypeDef DMARxDscrTab[ ETH_RX_DESC_CNT ] __attribute__( ( section( ".RxDecripSection" ) ) );
ETH_DMADescTypeDef DMATxDscrTab[ ETH_TX_DESC_CNT ] __attribute__( ( section( ".TxDecripSection" ) ) );

__attribute__( ( section( ".Rx_PoolSection" ) ) ) extern u8_t memp_memory_RX_POOL_base[];

static SemaphoreHandle_t RxPktSemaphore = NULL;
static SemaphoreHandle_t TxPktSemaphore = NULL;

ETH_HandleTypeDef heth;
ETH_TxPacketConfigTypeDef TxConfig;

/* Must outlive low_level_init(): the HAL keeps a pointer to it */
static uint8_t MACAddr[ 6 ];

int32_t ETH_PHY_IO_Init( void );
int32_t ETH_PHY_IO_DeInit( void );
int32_t ETH_PHY_IO_ReadReg( uint32_t DevAddr, uint32_t RegAddr, uint32_t * pRegVal );
int32_t ETH_PHY_IO_WriteReg( uint32_t DevAddr, uint32_t RegAddr, uint32_t RegVal );
int32_t ETH_PHY_IO_GetTick( void );

lan8742_Object_t LAN8742;
lan8742_IOCtx_t LAN8742_IOCtx =
{
    ETH_PHY_IO_Init,
    ETH_PHY_IO_DeInit,
    ETH_PHY_IO_WriteReg,
    ETH_PHY_IO_ReadReg,
    ETH_PHY_IO_GetTick
};

void pbuf_free_custom( struct pbuf * p );

static void prvGiveFromISR( SemaphoreHandle_t xSem )
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;

    if( xSem != NULL )
    {
        ( void ) xSemaphoreGiveFromISR( xSem, &xHigherPriorityTaskWoken );
    }

    portYIELD_FROM_ISR( xHigherPriorityTaskWoken );
}

void HAL_ETH_RxCpltCallback( ETH_HandleTypeDef * handlerEth )
{
    ( void ) handlerEth;
    prvGiveFromISR( RxPktSemaphore );
}

void HAL_ETH_TxCpltCallback( ETH_HandleTypeDef * handlerEth )
{
    ( void ) handlerEth;
    prvGiveFromISR( TxPktSemaphore );
}

void HAL_ETH_ErrorCallback( ETH_HandleTypeDef * handlerEth )
{
    if( ( HAL_ETH_GetDMAError( handlerEth ) & ETH_DMACSR_RBU ) == ETH_DMACSR_RBU )
    {
        prvGiveFromISR( RxPktSemaphore );
    }
}

/* Locally administered unicast MAC address derived from the 96-bit device UID */
static void prvBuildMacAddress( uint8_t * pMac )
{
    uint32_t ulHash = HAL_GetUIDw0() ^ HAL_GetUIDw1() ^ HAL_GetUIDw2();

    pMac[ 0 ] = 0x02U;
    pMac[ 1 ] = 0x80U;
    pMac[ 2 ] = 0xE1U;
    pMac[ 3 ] = ( uint8_t ) ( ulHash >> 16 );
    pMac[ 4 ] = ( uint8_t ) ( ulHash >> 8 );
    pMac[ 5 ] = ( uint8_t ) ulHash;
}

static void prvApplyLinkState( struct netif * netif, int32_t PHYLinkState )
{
    ETH_MACConfigTypeDef MACConf = { 0 };
    uint32_t duplex;
    uint32_t speed;

    switch( PHYLinkState )
    {
        case LAN8742_STATUS_100MBITS_FULLDUPLEX:
            duplex = ETH_FULLDUPLEX_MODE;
            speed = ETH_SPEED_100M;
            break;

        case LAN8742_STATUS_100MBITS_HALFDUPLEX:
            duplex = ETH_HALFDUPLEX_MODE;
            speed = ETH_SPEED_100M;
            break;

        case LAN8742_STATUS_10MBITS_FULLDUPLEX:
            duplex = ETH_FULLDUPLEX_MODE;
            speed = ETH_SPEED_10M;
            break;

        case LAN8742_STATUS_10MBITS_HALFDUPLEX:
            duplex = ETH_HALFDUPLEX_MODE;
            speed = ETH_SPEED_10M;
            break;

        default:
            return;
    }

    ( void ) HAL_ETH_GetMACConfig( &heth, &MACConf );
    MACConf.DuplexMode = duplex;
    MACConf.Speed = speed;
    ( void ) HAL_ETH_SetMACConfig( &heth, &MACConf );
    ( void ) HAL_ETH_Start_IT( &heth );
    netif_set_up( netif );
    netif_set_link_up( netif );
}

/* Multicast frames (mDNS, 01:00:5E:00:00:FB) are dropped by the MAC filter otherwise */
static void prvEnableMulticastRx( void )
{
    ETH_MACFilterConfigTypeDef xFilter;

    ( void ) HAL_ETH_GetMACFilterConfig( &heth, &xFilter );
    xFilter.PassAllMulticast = ENABLE;
    ( void ) HAL_ETH_SetMACFilterConfig( &heth, &xFilter );
}

static void low_level_init( struct netif * netif )
{
    HAL_StatusTypeDef hal_eth_init_status;
    BaseType_t xResult;

    prvBuildMacAddress( MACAddr );
    heth.Instance = ETH;
    heth.Init.MACAddr = &MACAddr[ 0 ];
    heth.Init.MediaInterface = HAL_ETH_RMII_MODE;
    heth.Init.TxDesc = DMATxDscrTab;
    heth.Init.RxDesc = DMARxDscrTab;
    heth.Init.RxBuffLen = ETH_RX_BUFFER_SIZE;

    hal_eth_init_status = HAL_ETH_Init( &heth );

    ( void ) memset( &TxConfig, 0, sizeof( ETH_TxPacketConfigTypeDef ) );
    TxConfig.Attributes = ETH_TX_PACKETS_FEATURES_CSUM | ETH_TX_PACKETS_FEATURES_CRCPAD;
    TxConfig.ChecksumCtrl = ETH_CHECKSUM_IPHDR_PAYLOAD_INSERT_PHDR_CALC;
    TxConfig.CRCPadCtrl = ETH_CRC_PAD_INSERT;

    LWIP_MEMPOOL_INIT( RX_POOL );

    prvEnableMulticastRx();

    netif->hwaddr_len = ETH_HWADDR_LEN;
    ( void ) memcpy( netif->hwaddr, MACAddr, ETH_HWADDR_LEN );
    netif->mtu = ETH_MAX_PAYLOAD;
    netif->flags |= NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_IGMP;

    RxPktSemaphore = xSemaphoreCreateBinary();
    TxPktSemaphore = xSemaphoreCreateBinary();
    configASSERT( ( RxPktSemaphore != NULL ) && ( TxPktSemaphore != NULL ) );

    xResult = xTaskCreate( ethernetif_input, "EthIf", INTERFACE_THREAD_STACK_SIZE, netif,
                           INTERFACE_THREAD_PRIO, NULL );
    configASSERT( xResult == pdPASS );

    if( hal_eth_init_status != HAL_OK )
    {
        Error_Handler();
    }

    ( void ) LAN8742_RegisterBusIO( &LAN8742, &LAN8742_IOCtx );

    if( LAN8742_Init( &LAN8742 ) != LAN8742_STATUS_OK )
    {
        netif_set_link_down( netif );
        netif_set_down( netif );
        return;
    }

    prvApplyLinkState( netif, LAN8742_GetLinkState( &LAN8742 ) );
}

static err_t low_level_output( struct netif * netif, struct pbuf * p )
{
    uint32_t i = 0U;
    struct pbuf * q;
    err_t errval = ERR_OK;
    ETH_BufferTypeDef Txbuffer[ ETH_TX_DESC_CNT ];

    ( void ) netif;
    ( void ) memset( Txbuffer, 0, sizeof( Txbuffer ) );

    for( q = p; q != NULL; q = q->next )
    {
        if( i >= ETH_TX_DESC_CNT )
        {
            return ERR_IF;
        }

        Txbuffer[ i ].buffer = q->payload;
        Txbuffer[ i ].len = q->len;

        if( i > 0U )
        {
            Txbuffer[ i - 1U ].next = &Txbuffer[ i ];
        }

        i++;
    }

    TxConfig.Length = p->tot_len;
    TxConfig.TxBuffer = Txbuffer;
    TxConfig.pData = p;

    pbuf_ref( p );

    do
    {
        if( HAL_ETH_Transmit_IT( &heth, &TxConfig ) == HAL_OK )
        {
            errval = ERR_OK;
        }
        else if( ( HAL_ETH_GetError( &heth ) & HAL_ETH_ERROR_BUSY ) != 0U )
        {
            /* Wait for descriptors to become available */
            ( void ) xSemaphoreTake( TxPktSemaphore, pdMS_TO_TICKS( ETHIF_TX_TIMEOUT_MS ) );
            ( void ) HAL_ETH_ReleaseTxPacket( &heth );
            errval = ERR_BUF;
        }
        else
        {
            /* MAC stopped (link down) or other error */
            ( void ) pbuf_free( p );
            errval = ERR_IF;
        }
    } while( errval == ERR_BUF );

    return errval;
}

static struct pbuf * low_level_input( struct netif * netif )
{
    struct pbuf * p = NULL;

    ( void ) netif;

    if( RxAllocStatus == RX_ALLOC_OK )
    {
        ( void ) HAL_ETH_ReadData( &heth, ( void ** ) &p );
    }

    return p;
}

void ethernetif_input( void * argument )
{
    struct pbuf * p;
    struct netif * netif = ( struct netif * ) argument;

    for( ; ; )
    {
        if( xSemaphoreTake( RxPktSemaphore, TIME_WAITING_FOR_INPUT ) != pdTRUE )
        {
            continue;
        }

        do
        {
            p = low_level_input( netif );

            if( ( p != NULL ) && ( netif->input( p, netif ) != ERR_OK ) )
            {
                ( void ) pbuf_free( p );
            }
        } while( p != NULL );
    }
}

err_t ethernetif_init( struct netif * netif )
{
    LWIP_ASSERT( "netif != NULL", ( netif != NULL ) );

#if LWIP_NETIF_HOSTNAME
    netif->hostname = MCP_HOSTNAME;
#endif

    netif->name[ 0 ] = IFNAME0;
    netif->name[ 1 ] = IFNAME1;
    netif->output = etharp_output;
#if LWIP_IPV6
    netif->output_ip6 = ethip6_output;
#endif
    netif->linkoutput = low_level_output;

    low_level_init( netif );

    return ERR_OK;
}

void pbuf_free_custom( struct pbuf * p )
{
    struct pbuf_custom * custom_pbuf = ( struct pbuf_custom * ) p;

    LWIP_MEMPOOL_FREE( RX_POOL, custom_pbuf );

    /* The pool was exhausted: wake the input task to rebuild the Rx descriptors */
    if( RxAllocStatus == RX_ALLOC_ERROR )
    {
        RxAllocStatus = RX_ALLOC_OK;
        ( void ) xSemaphoreGive( RxPktSemaphore );
    }
}

/*******************************************************************************
                       PHY IO Functions
*******************************************************************************/
int32_t ETH_PHY_IO_Init( void )
{
    HAL_ETH_SetMDIOClockRange( &heth );
    return 0;
}

int32_t ETH_PHY_IO_DeInit( void )
{
    return 0;
}

int32_t ETH_PHY_IO_ReadReg( uint32_t DevAddr, uint32_t RegAddr, uint32_t * pRegVal )
{
    return ( HAL_ETH_ReadPHYRegister( &heth, DevAddr, RegAddr, pRegVal ) == HAL_OK ) ? 0 : -1;
}

int32_t ETH_PHY_IO_WriteReg( uint32_t DevAddr, uint32_t RegAddr, uint32_t RegVal )
{
    return ( HAL_ETH_WritePHYRegister( &heth, DevAddr, RegAddr, RegVal ) == HAL_OK ) ? 0 : -1;
}

int32_t ETH_PHY_IO_GetTick( void )
{
    return ( int32_t ) HAL_GetTick();
}

/* Polls the PHY and updates the MAC and the netif */
void ethernet_link_thread( void * argument )
{
    struct netif * netif = ( struct netif * ) argument;
    int32_t PHYLinkState;

    for( ; ; )
    {
        vTaskDelay( pdMS_TO_TICKS( LINK_POLL_PERIOD_MS ) );

        PHYLinkState = LAN8742_GetLinkState( &LAN8742 );

        if( netif_is_link_up( netif ) && ( PHYLinkState <= LAN8742_STATUS_LINK_DOWN ) )
        {
            LOCK_TCPIP_CORE();
            ( void ) HAL_ETH_Stop_IT( &heth );
            netif_set_down( netif );
            netif_set_link_down( netif );
            UNLOCK_TCPIP_CORE();
        }
        else if( ( netif_is_link_up( netif ) == 0U ) && ( PHYLinkState > LAN8742_STATUS_LINK_DOWN ) )
        {
            LOCK_TCPIP_CORE();
            prvApplyLinkState( netif, PHYLinkState );
            UNLOCK_TCPIP_CORE();
        }
    }
}

void HAL_ETH_RxAllocateCallback( uint8_t ** buff )
{
    struct pbuf_custom * p = LWIP_MEMPOOL_ALLOC( RX_POOL );

    if( p == NULL )
    {
        RxAllocStatus = RX_ALLOC_ERROR;
        *buff = NULL;
        return;
    }

    *buff = ( uint8_t * ) p + offsetof( RxBuff_t, buff );
    p->custom_free_function = pbuf_free_custom;
    /* Re-initialize the pbuf each time: LwIP may have changed it */
    ( void ) pbuf_alloced_custom( PBUF_RAW, 0, PBUF_REF, p, *buff, ETH_RX_BUFFER_SIZE );
}

void HAL_ETH_RxLinkCallback( void ** pStart, void ** pEnd, uint8_t * buff, uint16_t Length )
{
    struct pbuf ** ppStart = ( struct pbuf ** ) pStart;
    struct pbuf ** ppEnd = ( struct pbuf ** ) pEnd;
    struct pbuf * p;

    p = ( struct pbuf * ) ( buff - offsetof( RxBuff_t, buff ) );
    p->next = NULL;
    p->tot_len = 0;
    p->len = Length;

    if( *ppStart == NULL )
    {
        *ppStart = p;
    }
    else
    {
        ( *ppEnd )->next = p;
    }

    *ppEnd = p;

    for( p = *ppStart; p != NULL; p = p->next )
    {
        p->tot_len += Length;
    }

    /* The Rx DMA wrote to memory: drop the stale cache lines */
    SCB_InvalidateDCache_by_Addr( ( uint32_t * ) buff, Length );
}

void HAL_ETH_TxFreeCallback( uint32_t * buff )
{
    ( void ) pbuf_free( ( struct pbuf * ) buff );
}
