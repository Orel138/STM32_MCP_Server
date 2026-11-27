/*
 * Copyright (c) 2026 Orel138
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef MCP_CONFIG_H
#define MCP_CONFIG_H

/* Equivalent of the Kconfig "MCP Server Configuration" menu of the ESP32 project */

/* Network host name: sent in the DHCP request and announced by mDNS,
 * so the server is reachable as http://<name>.local:8123/mcp */
#define MCP_HOSTNAME                "stm32mcp"

/* DNS-SD instance name of the "_http._tcp" service announced by mDNS */
#define MCP_MDNS_INSTANCE           "STM32 MCP Server"

/* TCP port of the HTTP transport */
#define MCP_SERVER_PORT             ( 8123U )

/* Name and version returned in "serverInfo" */
#define MCP_SERVER_NAME             "stm32h7-mcp"
#define MCP_SERVER_VERSION          "0.1.0"

/* Only browser origin allowed to call the server (CORS), never "*" */
#define MCP_ALLOWED_ORIGIN          "http://localhost:8080"

/* SNTP server queried at startup */
#define MCP_SNTP_SERVER             "pool.ntp.org"

/* libc TZ string used by get_date_time */
#define MCP_LOCAL_TIMEZONE          "CET-1CEST,M3.5.0,M10.5.0/3"

/* Max time to wait for the first SNTP answer before starting the server anyway */
#define MCP_SNTP_SYNC_TIMEOUT_MS    ( 30000U )

/* Set to 1 to log every JSON object received and sent */
#define MCP_JSON_DEBUG              1

#endif /* MCP_CONFIG_H */
