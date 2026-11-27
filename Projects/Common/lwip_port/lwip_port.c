/*
 * Copyright (c) 2026 Orel138
 *
 * SPDX-License-Identifier: MIT
 */

#include <stdio.h>
#include <stdarg.h>

#include "logging_levels.h"
#define LOG_LEVEL    LOG_DEBUG
#include "logging.h"

#include "FreeRTOS.h"
#include "task.h"

#include "arch/cc.h"

#define DIAG_BUF_LEN    128U

void lwip_port_diag( const char * pcFormat, ... )
{
    static char cBuf[ DIAG_BUF_LEN ];
    va_list xArgs;

    va_start( xArgs, pcFormat );
    ( void ) vsnprintf( cBuf, sizeof( cBuf ), pcFormat, xArgs );
    va_end( xArgs );

    LogDebug( "lwip: %s", cBuf );
}

void lwip_port_assert( const char * pcMessage, const char * pcFile, int lLine )
{
    LogError( "lwIP assertion \"%s\" failed at %s:%d", pcMessage, pcFile, lLine );
    configASSERT( 0 );
}
