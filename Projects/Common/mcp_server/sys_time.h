/*
 * Copyright (c) 2026 Orel138
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef SYS_TIME_H
#define SYS_TIME_H

#include <stdint.h>
#include <stdbool.h>

/*
 * Wall clock for newlib: time(), gettimeofday() and localtime_r() work once the
 * LwIP SNTP client has called sys_time_set(). The clock runs on the FreeRTOS tick.
 */

/* Sets the TZ variable used by localtime_r() */
void sys_time_init( const char * pcTimezone );

/* Starts the SNTP client (the caller must not hold the LwIP core lock) */
void sys_time_start_sntp( const char * pcServer );

/* Called by the LwIP SNTP client through SNTP_SET_SYSTEM_TIME_US() */
void sys_time_set( uint32_t ulSec, uint32_t ulUsec );

bool sys_time_is_synced( void );

bool sys_time_wait_sync( uint32_t ulTimeoutMs );

#endif /* SYS_TIME_H */
