/*
 * Copyright (c) 2026 Orel138
 *
 * SPDX-License-Identifier: MIT
 *
 * MCP server (Model Context Protocol, HTTP transport) for STM32 + FreeRTOS + LwIP.
 */

#include <string.h>
#include <stdio.h>
#include <stdbool.h>
#include <time.h>

#include "logging_levels.h"
#define LOG_LEVEL    LOG_DEBUG
#include "logging.h"

#include "FreeRTOS.h"
#include "task.h"

#include "lwip/netif.h"
#include "lwip/ip4_addr.h"

#include "cJSON.h"

#include "http_server.h"
#include "mcp_config.h"
#include "mcp_errorcode.h"
#include "mcp_led.h"
#include "mcp_server.h"
#include "sys_time.h"

#define MCP_TASK_STACK_SIZE    ( 1024U )
#define MCP_TASK_PRIO          ( 9U )
#define IP_POLL_PERIOD_MS      ( 500U )
#define IP_STR_LEN             ( 16U )

#define PULSE_NAME             "led_pulse"
#define PULSE_ON_MS            ( 100U )
#define PULSE_OFF_MS           ( 300U )

// Supported MCP protocol versions, most recent first (first entry is our default)
static const char * const SUPPORTED_VERSIONS[] =
{
    "2025-11-25",
    "2025-06-18",
};

#define SUPPORTED_VERSIONS_COUNT    ( sizeof( SUPPORTED_VERSIONS ) / sizeof( SUPPORTED_VERSIONS[ 0 ] ) )

static void json_debug( const char * pcPrefix, const cJSON * json )
{
#if MCP_JSON_DEBUG
    char * pretty = cJSON_Print( json );

    if( pretty != NULL )
    {
        LogDebug( "%s:\r\n%s", pcPrefix, pretty );
        cJSON_free( pretty );
    }
#else
    ( void ) pcPrefix;
    ( void ) json;
#endif
}

static int hello_handler( httpd_req_t * req )
{
    const char * resp = "Hello from STM32H743 (FreeRTOS + LwIP)!\n";

    return httpd_resp_send( req, resp, HTTPD_RESP_USE_STRLEN );
}

static bool origin_is_allowed( const httpd_req_t * req )
{
    char origin[ 64 ];

    // no Origin header => native client (curl, MCP client), not a browser
    if( httpd_req_get_hdr_value_str( req, "Origin", origin, sizeof( origin ) ) != HTTPD_OK )
    {
        return true;
    }

    return strcmp( origin, MCP_ALLOWED_ORIGIN ) == 0;
}

// Returns true if v is a protocol version this server supports
static bool is_supported_version( const char * v )
{
    if( v == NULL )
    {
        return false;
    }

    for( size_t i = 0U; i < SUPPORTED_VERSIONS_COUNT; i++ )
    {
        if( strcmp( v, SUPPORTED_VERSIONS[ i ] ) == 0 )
        {
            return true;
        }
    }

    return false;
}

// HTTP transport: sends a JSON-RPC response object as the HTTP body, then frees it
static void send_json_response( httpd_req_t * req, cJSON * resp )
{
    char * out = cJSON_PrintUnformatted( resp );

    if( out == NULL )
    {
        cJSON_Delete( resp );
        httpd_resp_set_status( req, "500 Internal Server Error" );
        ( void ) httpd_resp_send( req, NULL, 0U );
        return;
    }

    httpd_resp_set_type( req, "application/json" );
    ( void ) httpd_resp_send( req, out, strlen( out ) );
    cJSON_free( out );
    json_debug( "SEND", resp );
    cJSON_Delete( resp );
}

// Sends a JSON-RPC error response.
// Pass id_node = NULL when no valid id could be extracted (e.g. parse failure):
// per spec, the response then uses JSON null for id.
static void send_error( httpd_req_t * req, const cJSON * id_node, int code, const char * message )
{
    cJSON * resp = cJSON_CreateObject();
    cJSON * error = cJSON_CreateObject();

    cJSON_AddStringToObject( resp, "jsonrpc", "2.0" );

    if( id_node != NULL )
    {
        cJSON_AddItemToObject( resp, "id", cJSON_Duplicate( id_node, 1 ) );
    }
    else
    {
        cJSON_AddItemToObject( resp, "id", cJSON_CreateNull() );
    }

    cJSON_AddNumberToObject( error, "code", code );
    cJSON_AddStringToObject( error, "message", message );
    cJSON_AddItemToObject( resp, "error", error );

    send_json_response( req, resp );
}

// Builds { "jsonrpc": "2.0", "id": <id>, "result": { "content": [ { "type": "text", "text": <text> } ] } }
static cJSON * create_text_result( const cJSON * id, const char * text )
{
    cJSON * resp = cJSON_CreateObject();
    cJSON * result = cJSON_CreateObject();
    cJSON * content = cJSON_CreateArray();
    cJSON * text_block = cJSON_CreateObject();

    cJSON_AddStringToObject( resp, "jsonrpc", "2.0" );
    cJSON_AddItemToObject( resp, "id", cJSON_Duplicate( id, 1 ) );

    cJSON_AddStringToObject( text_block, "type", "text" );
    cJSON_AddStringToObject( text_block, "text", text );

    cJSON_AddItemToArray( content, text_block );
    cJSON_AddItemToObject( result, "content", content );
    cJSON_AddItemToObject( resp, "result", result );

    return resp;
}

// Reply to handshake
static void handle_initialize( httpd_req_t * req, cJSON * id, cJSON * params )
{
    LogInfo( "%s", __FUNCTION__ );

    cJSON * resp = cJSON_CreateObject();
    cJSON_AddStringToObject( resp, "jsonrpc", "2.0" );
    cJSON_AddItemToObject( resp, "id", cJSON_Duplicate( id, 1 ) );

    cJSON * result = cJSON_CreateObject();
    cJSON * req_ver = cJSON_GetObjectItem( params, "protocolVersion" );
    const char * version = ( cJSON_IsString( req_ver ) && is_supported_version( req_ver->valuestring ) )
                           ? req_ver->valuestring
                           : SUPPORTED_VERSIONS[ 0 ];
    cJSON_AddStringToObject( result, "protocolVersion", version );

    cJSON * capabilities = cJSON_CreateObject();
    cJSON_AddItemToObject( capabilities, "tools", cJSON_CreateObject() );
    cJSON_AddItemToObject( result, "capabilities", capabilities );

    cJSON * server_info = cJSON_CreateObject();
    cJSON_AddStringToObject( server_info, "name", MCP_SERVER_NAME );
    cJSON_AddStringToObject( server_info, "version", MCP_SERVER_VERSION );
    cJSON_AddItemToObject( result, "serverInfo", server_info );

    cJSON_AddItemToObject( resp, "result", result );
    send_json_response( req, resp );
}

static void handle_ping( httpd_req_t * req, cJSON * id )
{
    LogInfo( "%s", __FUNCTION__ );

    cJSON * resp = cJSON_CreateObject();
    cJSON_AddStringToObject( resp, "jsonrpc", "2.0" );
    cJSON_AddItemToObject( resp, "id", cJSON_Duplicate( id, 1 ) );
    cJSON_AddItemToObject( resp, "result", cJSON_CreateObject() );
    send_json_response( req, resp );
}

static const char TOOLS_LIST_TEMPLATE[] =
    "{"
    "\"jsonrpc\":\"2.0\","
    "\"id\":null,"
    "\"result\":{"
    "\"tools\":[{"
    "\"name\":\"get_unix_time\","
    "\"description\":\"Returns the current Unix timestamp of the host running this server.\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{}}"
    "},{"
    "\"name\":\"get_date_time\","
    "\"description\":\"Returns the current local date and time of the host running this server.\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{}}"
    "},{"
    "\"name\": \"" PULSE_NAME "\","
    "\"description\": \"gives a fixed number of short pulses.\","
    "\"inputSchema\": {"
    "\"type\": \"object\","
    "\"properties\": {"
    "\"intensity\": {"
    "\"type\": \"integer\", \"minimum\": 1, \"maximum\": 99,"
    "\"description\": \"Intensity, from 1 (very low) to 99 (maximum).\""
    "},"
    "\"count\": {"
    "\"type\": \"integer\", \"minimum\": 1, \"maximum\": 10,"
    "\"description\": \"Number of pulses, from 1 to 10.\""
    "}"
    "},"
    "\"required\": [\"intensity\", \"count\"],"
    "\"additionalProperties\": false"
    "}"
    "}]"
    "}"
    "}";

static void handle_tools_list( httpd_req_t * req, cJSON * id )
{
    LogInfo( "%s", __FUNCTION__ );

    cJSON * resp = cJSON_Parse( TOOLS_LIST_TEMPLATE );

    if( resp == NULL )
    {
        send_error( req, id, JSONRPC_INTERNAL_ERROR, "Internal error: tools list template is invalid" );
        return;
    }

    // replace the "id" placeholder with the real one from the request
    cJSON_ReplaceItemInObject( resp, "id", cJSON_Duplicate( id, 1 ) );

    send_json_response( req, resp );
}

static void tool_get_unix_time( httpd_req_t * req, cJSON * id )
{
    char buf[ 32 ];

    if( !sys_time_is_synced() )
    {
        send_error( req, id, APP_TIME_NOT_SYNCED, "Time not synchronized yet (SNTP)" );
        return;
    }

    ( void ) snprintf( buf, sizeof( buf ), "%lu", ( unsigned long ) time( NULL ) );
    send_json_response( req, create_text_result( id, buf ) );
}

static void tool_get_date_time( httpd_req_t * req, cJSON * id )
{
    char buf[ 64 ];
    struct tm localtm;
    time_t now;

    if( !sys_time_is_synced() )
    {
        send_error( req, id, APP_TIME_NOT_SYNCED, "Time not synchronized yet (SNTP)" );
        return;
    }

    ( void ) time( &now );
    ( void ) localtime_r( &now, &localtm );
    ( void ) strftime( buf, sizeof( buf ), "%A %b %d %Y %H:%M:%S", &localtm );
    send_json_response( req, create_text_result( id, buf ) );
}

// Returns true and the value if node is an integer in [min, max]
static bool get_int_in_range( const cJSON * node, const char * name, int min, int max, int * value )
{
    if( !cJSON_IsNumber( node ) )
    {
        LogError( "Missing or non numeric %s", name );
        return false;
    }

    if( node->valuedouble != ( double ) ( int ) node->valuedouble )
    {
        LogError( "Bad %s value: not an integer", name );
        return false;
    }

    if( ( node->valueint < min ) || ( node->valueint > max ) )
    {
        LogError( "Bad %s value: %d", name, node->valueint );
        return false;
    }

    *value = node->valueint;
    return true;
}

static void tool_led_pulse( httpd_req_t * req, cJSON * id, cJSON * params )
{
    cJSON * arguments = cJSON_GetObjectItem( params, "arguments" );
    int intensity = 0;
    int count = 0;
    char buf[ 96 ];

    if( ( arguments == NULL ) || !cJSON_IsObject( arguments ) )
    {
        send_error( req, id, JSONRPC_INVALID_PARAMS, "Missing or invalid arguments" );
        return;
    }

    if( !get_int_in_range( cJSON_GetObjectItem( arguments, "intensity" ), "intensity", 1, 99, &intensity ) )
    {
        send_error( req, id, JSONRPC_INVALID_PARAMS, "intensity must be an integer between 1 and 99" );
        return;
    }

    if( !get_int_in_range( cJSON_GetObjectItem( arguments, "count" ), "count", 1, 10, &count ) )
    {
        send_error( req, id, JSONRPC_INVALID_PARAMS, "count must be an integer between 1 and 10" );
        return;
    }

    LogInfo( "pulses arguments: intensity=%d count=%d", intensity, count );

    ( void ) snprintf( buf, sizeof( buf ), PULSE_NAME " received: intensity=%d count=%d", intensity, count );
    cJSON * resp = create_text_result( id, buf );

    for( int i = 0; i < count; i++ )
    {
        mcp_led_set( ( uint32_t ) intensity );
        vTaskDelay( pdMS_TO_TICKS( PULSE_ON_MS ) );
        mcp_led_set( 0U );
        vTaskDelay( pdMS_TO_TICKS( PULSE_OFF_MS ) );
    }

    send_json_response( req, resp );
}

// handle tool calls
static void handle_tools_call( httpd_req_t * req, cJSON * id, cJSON * params )
{
    LogInfo( "%s", __FUNCTION__ );

    if( ( params == NULL ) || !cJSON_IsObject( params ) )
    {
        send_error( req, id, JSONRPC_INVALID_PARAMS, "Missing or invalid params" );
        return;
    }

    cJSON * name_node = cJSON_GetObjectItem( params, "name" );

    if( ( name_node == NULL ) || !cJSON_IsString( name_node ) )
    {
        send_error( req, id, JSONRPC_INVALID_PARAMS, "Missing or invalid tool name" );
        return;
    }

    if( strcmp( name_node->valuestring, "get_unix_time" ) == 0 )
    {
        tool_get_unix_time( req, id );
    }
    else if( strcmp( name_node->valuestring, "get_date_time" ) == 0 )
    {
        tool_get_date_time( req, id );
    }
    else if( strcmp( name_node->valuestring, PULSE_NAME ) == 0 )
    {
        tool_led_pulse( req, id, params );
    }
    else
    {
        char msg[ 96 ];
        ( void ) snprintf( msg, sizeof( msg ), "Unknown tool: %s", name_node->valuestring );
        send_error( req, id, JSONRPC_INVALID_PARAMS, msg );
    }
}

// needed by llama-serve (llama.cpp) web interface
static int mcp_options_handler( httpd_req_t * req )
{
    LogInfo( "%s", __FUNCTION__ );

    if( origin_is_allowed( req ) )
    {
        ( void ) httpd_resp_set_hdr( req, "Access-Control-Allow-Origin", MCP_ALLOWED_ORIGIN );
        ( void ) httpd_resp_set_hdr( req, "Access-Control-Allow-Methods", "POST, OPTIONS" );
        ( void ) httpd_resp_set_hdr( req, "Access-Control-Allow-Headers", "Content-Type, MCP-Protocol-Version" );
    }

    httpd_resp_set_status( req, "204 No Content" );
    return httpd_resp_send( req, NULL, 0U );
}

static int send_empty_status( httpd_req_t * req, const char * status )
{
    httpd_resp_set_status( req, status );
    ( void ) httpd_resp_send( req, NULL, 0U );
    return HTTPD_OK;
}

// Origin, CORS and MCP-Protocol-Version checks. Returns false when a response was already sent.
static bool check_http_headers( httpd_req_t * req )
{
    char ver[ 16 ];
    size_t ver_len;

    // Browsers always send Origin; native MCP clients don't
    if( ( httpd_req_get_hdr_value_len( req, "Origin" ) > 0U ) && !origin_is_allowed( req ) )
    {
        ( void ) send_empty_status( req, "403 Forbidden" );
        return false;
    }

    ( void ) httpd_resp_set_hdr( req, "Access-Control-Allow-Origin", MCP_ALLOWED_ORIGIN ); // never "*"

    // Clients send MCP-Protocol-Version on every request after initialize; reject unsupported versions.
    // Absent header: spec says assume 2025-03-26; we let it through (no batching support)
    ver_len = httpd_req_get_hdr_value_len( req, "MCP-Protocol-Version" );

    if( ver_len == 0U )
    {
        return true;
    }

    if( ( ver_len >= sizeof( ver ) ) ||
        ( httpd_req_get_hdr_value_str( req, "MCP-Protocol-Version", ver, sizeof( ver ) ) != HTTPD_OK ) ||
        !is_supported_version( ver ) )
    {
        ( void ) send_empty_status( req, "400 Bad Request" );
        return false;
    }

    return true;
}

// httpd_req_recv() may return fewer bytes than requested (body split across TCP segments),
// so loop until the whole body is read. HTTPD_SOCK_ERR_TIMEOUT is transient: retry a few times.
static int receive_body( httpd_req_t * req, char * buf )
{
    int received = 0;
    int retries = 0;

    while( received < ( int ) req->content_len )
    {
        int r = httpd_req_recv( req, buf + received, req->content_len - ( size_t ) received );

        if( ( r == HTTPD_SOCK_ERR_TIMEOUT ) && ( ++retries < 3 ) )
        {
            continue; // retry on timeout, but don't stall the server forever
        }

        if( r <= 0 )
        {
            return HTTPD_FAIL;
        }

        received += r;
    }

    buf[ received ] = '\0';
    return HTTPD_OK;
}

static void dispatch( httpd_req_t * req, cJSON * jsonrequest, cJSON * method, cJSON * id )
{
    if( strcmp( method->valuestring, "initialize" ) == 0 )
    {
        handle_initialize( req, id, cJSON_GetObjectItem( jsonrequest, "params" ) );
    }
    else if( strcmp( method->valuestring, "tools/list" ) == 0 )
    {
        handle_tools_list( req, id );
    }
    else if( strcmp( method->valuestring, "tools/call" ) == 0 )
    {
        handle_tools_call( req, id, cJSON_GetObjectItem( jsonrequest, "params" ) );
    }
    else if( strcmp( method->valuestring, "ping" ) == 0 )
    {
        handle_ping( req, id );
    }
    else
    {
        send_error( req, id, JSONRPC_METHOD_NOT_FOUND, "Method not found" );
    }
}

// handle POST request we receive
static int mcp_post_handler( httpd_req_t * req )
{
    // MCP JSON-RPC payloads are small. Reject oversized bodies up front instead of truncating them.
    char buf[ 1024 ];

    if( !check_http_headers( req ) )
    {
        return HTTPD_OK;
    }

    if( req->content_len >= sizeof( buf ) )
    {
        send_error( req, NULL, JSONRPC_INVALID_REQUEST, "Request too large" );
        return HTTPD_FAIL;
    }

    if( receive_body( req, buf ) != HTTPD_OK )
    {
        send_error( req, NULL, JSONRPC_INTERNAL_ERROR, "Failed to receive request" );
        return HTTPD_FAIL;
    }

    cJSON * jsonrequest = cJSON_Parse( buf );

    if( jsonrequest == NULL )
    {
        send_error( req, NULL, JSONRPC_PARSE_ERROR, "Parse error" );
        return HTTPD_OK;
    }

    cJSON * method = cJSON_GetObjectItem( jsonrequest, "method" );
    cJSON * id = cJSON_GetObjectItem( jsonrequest, "id" );

    // JSON-RPC responses from the client (id + result/error, no method): we never send
    // requests to the client, so just acknowledge and drop
    if( ( method == NULL ) && ( id != NULL ) &&
        ( ( cJSON_GetObjectItem( jsonrequest, "result" ) != NULL ) ||
          ( cJSON_GetObjectItem( jsonrequest, "error" ) != NULL ) ) )
    {
        cJSON_Delete( jsonrequest );
        return send_empty_status( req, "202 Accepted" );
    }

    if( ( method == NULL ) || !cJSON_IsString( method ) || cJSON_IsNull( id ) )
    {
        send_error( req, id, JSONRPC_INVALID_REQUEST, "Invalid Request" );
        cJSON_Delete( jsonrequest );
        return HTTPD_OK;
    }

    // Notifications (no "id") expect no JSON-RPC reply; over HTTP we still close the request with a 202
    if( id == NULL )
    {
        cJSON_Delete( jsonrequest );
        return send_empty_status( req, "202 Accepted" );
    }

    json_debug( "GET", jsonrequest );
    dispatch( req, jsonrequest, method, id );

    // Never forget it, especially on a MCU with little SRAM
    cJSON_Delete( jsonrequest );
    return HTTPD_OK;
}

static const httpd_uri_t server_uris[] =
{
    { "/hello", HTTP_GET,     hello_handler       },
    { "/mcp",   HTTP_POST,    mcp_post_handler    },
    { "/mcp",   HTTP_OPTIONS, mcp_options_handler },
};

static void wait_for_ip_address( void )
{
    while( ( netif_default == NULL ) || ip4_addr_isany_val( *netif_ip4_addr( netif_default ) ) )
    {
        vTaskDelay( pdMS_TO_TICKS( IP_POLL_PERIOD_MS ) );
    }
}

static void log_utc_time( void )
{
    char buf[ 80 ];
    struct tm utctm;
    time_t now = time( NULL );

    ( void ) gmtime_r( &now, &utctm );
    ( void ) strftime( buf, sizeof( buf ), "%b %d %Y %H:%M:%S", &utctm );
    LogInfo( "NTP update. Time set to: %s UTC (%lu)", buf, ( unsigned long ) now );
}

static void sync_time( void )
{
    LogInfo( "Syncing time from %s...", MCP_SNTP_SERVER );
    sys_time_start_sntp( MCP_SNTP_SERVER );

    if( !sys_time_wait_sync( MCP_SNTP_SYNC_TIMEOUT_MS ) )
    {
        LogError( "Timeout! Failed to update system time within %u s, time tools disabled until sync",
                  ( unsigned int ) ( MCP_SNTP_SYNC_TIMEOUT_MS / 1000U ) );
        return;
    }

    log_utc_time();
}

static void mcp_task( void * pvParameters )
{
    char ip[ IP_STR_LEN ];

    ( void ) pvParameters;

    wait_for_ip_address();
    sync_time();

    if( httpd_start( MCP_SERVER_PORT, server_uris, sizeof( server_uris ) / sizeof( server_uris[ 0 ] ) ) != HTTPD_OK )
    {
        LogError( "Failed to start the HTTP server" );
        vTaskDelete( NULL );
    }

    ( void ) ip4addr_ntoa_r( netif_ip4_addr( netif_default ), ip, sizeof( ip ) );
    LogInfo( "Server started: http://%s:%u/mcp (or http://%s.local:%u/mcp)",
             ip, ( unsigned int ) MCP_SERVER_PORT, MCP_HOSTNAME, ( unsigned int ) MCP_SERVER_PORT );

    vTaskDelete( NULL );
}

void mcp_server_start( void )
{
    cJSON_Hooks hooks = { pvPortMalloc, vPortFree };
    BaseType_t xResult;

    // cJSON allocations go to the thread-safe FreeRTOS heap
    cJSON_InitHooks( &hooks );
    sys_time_init( MCP_LOCAL_TIMEZONE );
    mcp_led_init();

    xResult = xTaskCreate( mcp_task, "MCP", MCP_TASK_STACK_SIZE, NULL, MCP_TASK_PRIO, NULL );
    configASSERT( xResult == pdPASS );
}
