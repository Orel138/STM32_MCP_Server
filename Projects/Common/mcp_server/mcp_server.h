/*
 * Copyright (c) 2026 Orel138
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef MCP_SERVER_H
#define MCP_SERVER_H

/* Creates the task that waits for an IP address, syncs the clock with SNTP
 * and starts the MCP server (HTTP transport, http://<ip>:8123/mcp) */
void mcp_server_start( void );

#endif /* MCP_SERVER_H */
