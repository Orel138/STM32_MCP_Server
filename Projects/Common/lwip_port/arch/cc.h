/*
 * Copyright (c) 2026 Orel138
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef LWIP_ARCH_CC_H
#define LWIP_ARCH_CC_H

#include <stdint.h>
#include <stdlib.h>

#if defined( __GNUC__ )
#define LWIP_TIMEVAL_PRIVATE    0
#include <sys/time.h>
#endif

typedef uint32_t sys_prot_t;

#define PACK_STRUCT_BEGIN
#define PACK_STRUCT_STRUCT      __attribute__( ( __packed__ ) )
#define PACK_STRUCT_END
#define PACK_STRUCT_FIELD( x )  x

void lwip_port_diag( const char * pcFormat, ... ) __attribute__( ( format( printf, 1, 2 ) ) );
void lwip_port_assert( const char * pcMessage, const char * pcFile, int lLine );

#define LWIP_PLATFORM_DIAG( x )      do { lwip_port_diag x; } while( 0 )
#define LWIP_PLATFORM_ASSERT( x )    do { lwip_port_assert( ( x ), __FILE__, __LINE__ ); } while( 0 )

#define LWIP_RAND()                  ( ( uint32_t ) rand() )

#endif /* LWIP_ARCH_CC_H */
