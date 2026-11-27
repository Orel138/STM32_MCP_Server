/*
 * Copyright (c) 2026 Orel138
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef MCP_LED_H
#define MCP_LED_H

#include <stdint.h>

/* PWM driven LED used by the led_pulse tool (LD3, red, on the NUCLEO-H743ZI) */
void mcp_led_init( void );

/* Intensity in percent (0 = off, 100 = maximum) */
void mcp_led_set( uint32_t ulPercent );

#endif /* MCP_LED_H */
