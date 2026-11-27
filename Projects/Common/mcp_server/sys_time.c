/*
 * Copyright (c) 2026 Orel138
 *
 * SPDX-License-Identifier: MIT
 */

#include <stdlib.h>
#include <time.h>
#include <sys/time.h>

#include "logging_levels.h"
#define LOG_LEVEL    LOG_INFO
#include "logging.h"

#include "FreeRTOS.h"
#include "task.h"

#include "lwip/tcpip.h"
#include "lwip/apps/sntp.h"

#include "sys_time.h"

#define SYNC_POLL_PERIOD_MS    ( 100U )
#define US_PER_SEC             ( 1000000ULL )
#define US_PER_TICK            ( US_PER_SEC / configTICK_RATE_HZ )

static int64_t llEpochUsAtSync = 0;
static uint64_t ullTickUsAtSync = 0U;
static volatile bool xSynced = false;

/* 64-bit tick count: the overflow counter is kept by the kernel */
static uint64_t prvTickUs( void )
{
    TimeOut_t xNow;

    vTaskSetTimeOutState( &xNow );

    return ( ( ( ( uint64_t ) ( uint32_t ) xNow.xOverflowCount ) << 32 ) |
             ( uint64_t ) xNow.xTimeOnEntering ) * US_PER_TICK;
}

void sys_time_init( const char * pcTimezone )
{
    ( void ) setenv( "TZ", pcTimezone, 1 );
    tzset();
}

void sys_time_start_sntp( const char * pcServer )
{
    LOCK_TCPIP_CORE();
    sntp_setoperatingmode( SNTP_OPMODE_POLL );
    sntp_setservername( 0, pcServer );
    sntp_init();
    UNLOCK_TCPIP_CORE();
}

void sys_time_set( uint32_t ulSec, uint32_t ulUsec )
{
    uint64_t ullTickUs = prvTickUs();

    taskENTER_CRITICAL();
    llEpochUsAtSync = ( ( int64_t ) ulSec * ( int64_t ) US_PER_SEC ) + ( int64_t ) ulUsec;
    ullTickUsAtSync = ullTickUs;
    xSynced = true;
    taskEXIT_CRITICAL();
}

bool sys_time_is_synced( void )
{
    return xSynced;
}

bool sys_time_wait_sync( uint32_t ulTimeoutMs )
{
    uint32_t ulWaited = 0U;

    while( !xSynced && ( ulWaited < ulTimeoutMs ) )
    {
        vTaskDelay( pdMS_TO_TICKS( SYNC_POLL_PERIOD_MS ) );
        ulWaited += SYNC_POLL_PERIOD_MS;
    }

    return xSynced;
}

/* newlib time() and gettimeofday() backend (overrides the libnosys stub) */
int _gettimeofday( struct timeval * tv, void * tzvp )
{
    uint64_t ullTickUs = prvTickUs();
    int64_t llNowUs;

    ( void ) tzvp;

    if( tv == NULL )
    {
        return 0;
    }

    taskENTER_CRITICAL();
    llNowUs = llEpochUsAtSync + ( int64_t ) ( ullTickUs - ullTickUsAtSync );
    taskEXIT_CRITICAL();

    tv->tv_sec = ( time_t ) ( llNowUs / ( int64_t ) US_PER_SEC );
    tv->tv_usec = ( suseconds_t ) ( llNowUs % ( int64_t ) US_PER_SEC );

    return 0;
}
