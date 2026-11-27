/*
 * Copyright (c) 2026 Orel138
 *
 * SPDX-License-Identifier: MIT
 */

#include "main.h"

#include "mcp_led.h"

#define LED_MAX_PERCENT    ( 100U )

void mcp_led_init( void )
{
    mcp_led_set( 0U );
    ( void ) HAL_TIM_PWM_Start( &LED_PWM_TIM_HANDLE, LED_PWM_CHANNEL );
}

void mcp_led_set( uint32_t ulPercent )
{
    uint32_t ulPeriod = __HAL_TIM_GET_AUTORELOAD( &LED_PWM_TIM_HANDLE ) + 1U;

    if( ulPercent > LED_MAX_PERCENT )
    {
        ulPercent = LED_MAX_PERCENT;
    }

    __HAL_TIM_SET_COMPARE( &LED_PWM_TIM_HANDLE, LED_PWM_CHANNEL, ( ulPeriod * ulPercent ) / LED_MAX_PERCENT );
}
