/*
 * Copyright (c) 2026 Orel138
 *
 * SPDX-License-Identifier: MIT
 */

#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>

#include "logging_levels.h"
#define LOG_LEVEL    LOG_INFO
#include "logging.h"

#include "FreeRTOS.h"
#include "task.h"

#include "lwip/api.h"

#include "http_server.h"

#define HTTPD_TASK_STACK_SIZE    ( 2048U )
#define HTTPD_TASK_PRIO          ( 12U )
#define HTTPD_RX_BUF_LEN         ( 2048U )
#define HTTPD_RESP_HDR_LEN       ( 512U )
#define HTTPD_RECV_TIMEOUT_MS    ( 5000 )

typedef struct
{
    struct netconn * listener;
    const httpd_uri_t * uris;
    size_t uri_count;
} HttpdCtx_t;

static HttpdCtx_t xCtx;

/* One connection at a time: the buffers can be static */
static char cRxBuf[ HTTPD_RX_BUF_LEN ];
static char cRespHdr[ HTTPD_RESP_HDR_LEN ];

/* Appends a netbuf chain to the request buffer. Bytes that do not fit are dropped,
 * which only happens for oversized requests that are rejected anyway. */
static int prvReadMore( httpd_req_t * req )
{
    struct netbuf * nb = NULL;
    size_t total = 0U;
    err_t err;

    err = netconn_recv( ( struct netconn * ) req->conn, &nb );

    if( err == ERR_TIMEOUT )
    {
        return HTTPD_SOCK_ERR_TIMEOUT;
    }

    if( err != ERR_OK )
    {
        return HTTPD_SOCK_ERR_FAIL;
    }

    do
    {
        void * data = NULL;
        u16_t len = 0U;
        size_t room = req->buf_size - 1U - req->buf_fill;
        size_t n;

        ( void ) netbuf_data( nb, &data, &len );
        n = ( len < room ) ? len : room;
        ( void ) memcpy( &req->buf[ req->buf_fill ], data, n );
        req->buf_fill += n;
        total += n;
    } while( netbuf_next( nb ) >= 0 );

    netbuf_delete( nb );
    req->buf[ req->buf_fill ] = '\0';

    return ( total == 0U ) ? HTTPD_SOCK_ERR_FAIL : ( int ) total;
}

static httpd_method_t prvParseMethod( const char * pcMethod )
{
    if( strcmp( pcMethod, "GET" ) == 0 )
    {
        return HTTP_GET;
    }

    if( strcmp( pcMethod, "POST" ) == 0 )
    {
        return HTTP_POST;
    }

    if( strcmp( pcMethod, "OPTIONS" ) == 0 )
    {
        return HTTP_OPTIONS;
    }

    return HTTP_OTHER;
}

static void prvTrimRight( char * pcStr )
{
    size_t len = strlen( pcStr );

    while( ( len > 0U ) && ( ( pcStr[ len - 1U ] == ' ' ) || ( pcStr[ len - 1U ] == '\t' ) ) )
    {
        len--;
        pcStr[ len ] = '\0';
    }
}

static void prvParseHeaderLine( httpd_req_t * req, char * pcLine )
{
    char * pcColon = strchr( pcLine, ':' );
    char * pcValue;

    if( ( pcColon == NULL ) || ( req->req_hdr_count >= HTTPD_MAX_REQ_HEADERS ) )
    {
        return;
    }

    *pcColon = '\0';
    pcValue = pcColon + 1;

    while( ( *pcValue == ' ' ) || ( *pcValue == '\t' ) )
    {
        pcValue++;
    }

    prvTrimRight( pcValue );
    req->req_hdr[ req->req_hdr_count ].name = pcLine;
    req->req_hdr[ req->req_hdr_count ].value = pcValue;
    req->req_hdr_count++;
}

static int prvParseRequestLine( httpd_req_t * req, char * pcLine )
{
    char * pcUri;
    char * pcEnd;
    char * pcQuery;

    pcUri = strchr( pcLine, ' ' );

    if( pcUri == NULL )
    {
        return HTTPD_FAIL;
    }

    *pcUri = '\0';
    pcUri++;
    pcEnd = strchr( pcUri, ' ' );

    if( pcEnd == NULL )
    {
        return HTTPD_FAIL;
    }

    *pcEnd = '\0';
    pcQuery = strchr( pcUri, '?' );

    if( pcQuery != NULL )
    {
        *pcQuery = '\0';
    }

    if( strlen( pcUri ) >= HTTPD_MAX_URI_LEN )
    {
        return HTTPD_FAIL;
    }

    req->method = prvParseMethod( pcLine );
    ( void ) strcpy( req->uri, pcUri );

    return HTTPD_OK;
}

static int prvParseContentLength( httpd_req_t * req )
{
    char cValue[ 12 ];
    char * pcEnd = NULL;
    unsigned long ulLen;

    if( httpd_req_get_hdr_value_str( req, "Content-Length", cValue, sizeof( cValue ) ) == HTTPD_ERR_NOT_FOUND )
    {
        req->content_len = 0U;
        return HTTPD_OK;
    }

    ulLen = strtoul( cValue, &pcEnd, 10 );

    if( ( pcEnd == cValue ) || ( *pcEnd != '\0' ) )
    {
        return HTTPD_FAIL;
    }

    req->content_len = ( size_t ) ulLen;
    return HTTPD_OK;
}

/* Splits the header block (terminated at pcHdrEnd) in place */
static int prvParseRequest( httpd_req_t * req, char * pcHdrEnd )
{
    char * pcLine = req->buf;
    char * pcNext;

    *pcHdrEnd = '\0';
    req->body_pos = ( size_t ) ( pcHdrEnd - req->buf ) + 4U;

    pcNext = strstr( pcLine, "\r\n" );

    if( pcNext != NULL )
    {
        *pcNext = '\0';
    }

    if( prvParseRequestLine( req, pcLine ) != HTTPD_OK )
    {
        return HTTPD_FAIL;
    }

    while( pcNext != NULL )
    {
        pcLine = pcNext + 2;
        pcNext = strstr( pcLine, "\r\n" );

        if( pcNext != NULL )
        {
            *pcNext = '\0';
        }

        prvParseHeaderLine( req, pcLine );
    }

    return prvParseContentLength( req );
}

static void prvSendStatus( httpd_req_t * req, const char * pcStatus )
{
    httpd_resp_set_status( req, pcStatus );
    ( void ) httpd_resp_send( req, NULL, 0U );
}

static const httpd_uri_t * prvFindHandler( const httpd_req_t * req, bool * pxUriFound )
{
    *pxUriFound = false;

    for( size_t i = 0U; i < xCtx.uri_count; i++ )
    {
        if( strcmp( xCtx.uris[ i ].uri, req->uri ) != 0 )
        {
            continue;
        }

        *pxUriFound = true;

        if( xCtx.uris[ i ].method == req->method )
        {
            return &xCtx.uris[ i ];
        }
    }

    return NULL;
}

/* Reads until the end of the header block. Returns its position or NULL. */
static char * prvReceiveHeaders( httpd_req_t * req )
{
    char * pcHdrEnd = NULL;

    while( pcHdrEnd == NULL )
    {
        if( prvReadMore( req ) < 0 )
        {
            if( req->buf_fill >= ( req->buf_size - 1U ) )
            {
                prvSendStatus( req, "431 Request Header Fields Too Large" );
            }

            return NULL;
        }

        pcHdrEnd = strstr( req->buf, "\r\n\r\n" );
    }

    return pcHdrEnd;
}

static void prvServeConnection( struct netconn * pxClient )
{
    static httpd_req_t xReq;
    const httpd_uri_t * pxUri;
    char * pcHdrEnd;
    bool xUriFound;

    ( void ) memset( &xReq, 0, sizeof( xReq ) );
    xReq.conn = pxClient;
    xReq.buf = cRxBuf;
    xReq.buf_size = sizeof( cRxBuf );
    xReq.status = "200 OK";
    xReq.content_type = "text/html";

    netconn_set_recvtimeout( pxClient, HTTPD_RECV_TIMEOUT_MS );

    pcHdrEnd = prvReceiveHeaders( &xReq );

    if( pcHdrEnd == NULL )
    {
        return;
    }

    if( prvParseRequest( &xReq, pcHdrEnd ) != HTTPD_OK )
    {
        prvSendStatus( &xReq, "400 Bad Request" );
        return;
    }

    pxUri = prvFindHandler( &xReq, &xUriFound );

    if( pxUri == NULL )
    {
        prvSendStatus( &xReq, xUriFound ? "405 Method Not Allowed" : "404 Not Found" );
        return;
    }

    ( void ) pxUri->handler( &xReq );

    if( !xReq.sent )
    {
        prvSendStatus( &xReq, "500 Internal Server Error" );
    }
}

static void prvServerTask( void * pvParameters )
{
    struct netconn * pxClient = NULL;

    ( void ) pvParameters;

    for( ; ; )
    {
        if( netconn_accept( xCtx.listener, &pxClient ) != ERR_OK )
        {
            continue;
        }

        prvServeConnection( pxClient );
        ( void ) netconn_close( pxClient );
        ( void ) netconn_delete( pxClient );
    }
}

int httpd_start( uint16_t port, const httpd_uri_t * uris, size_t uri_count )
{
    struct netconn * pxListener;
    BaseType_t xResult;

    pxListener = netconn_new( NETCONN_TCP );

    if( pxListener == NULL )
    {
        return HTTPD_FAIL;
    }

    if( ( netconn_bind( pxListener, IP_ADDR_ANY, port ) != ERR_OK ) ||
        ( netconn_listen( pxListener ) != ERR_OK ) )
    {
        ( void ) netconn_delete( pxListener );
        return HTTPD_FAIL;
    }

    xCtx.listener = pxListener;
    xCtx.uris = uris;
    xCtx.uri_count = uri_count;

    xResult = xTaskCreate( prvServerTask, "httpd", HTTPD_TASK_STACK_SIZE, NULL, HTTPD_TASK_PRIO, NULL );

    if( xResult != pdPASS )
    {
        ( void ) netconn_delete( pxListener );
        return HTTPD_FAIL;
    }

    return HTTPD_OK;
}

static const char * prvFindHeader( const httpd_req_t * req, const char * field )
{
    for( uint32_t i = 0U; i < req->req_hdr_count; i++ )
    {
        if( strcasecmp( req->req_hdr[ i ].name, field ) == 0 )
        {
            return req->req_hdr[ i ].value;
        }
    }

    return NULL;
}

size_t httpd_req_get_hdr_value_len( const httpd_req_t * req, const char * field )
{
    const char * pcValue = prvFindHeader( req, field );

    return ( pcValue == NULL ) ? 0U : strlen( pcValue );
}

int httpd_req_get_hdr_value_str( const httpd_req_t * req, const char * field, char * val, size_t val_size )
{
    const char * pcValue = prvFindHeader( req, field );
    size_t len;

    if( pcValue == NULL )
    {
        return HTTPD_ERR_NOT_FOUND;
    }

    if( val_size == 0U )
    {
        return HTTPD_ERR_RESULT_TRUNC;
    }

    len = strlen( pcValue );

    if( len >= val_size )
    {
        ( void ) memcpy( val, pcValue, val_size - 1U );
        val[ val_size - 1U ] = '\0';
        return HTTPD_ERR_RESULT_TRUNC;
    }

    ( void ) memcpy( val, pcValue, len + 1U );
    return HTTPD_OK;
}

int httpd_req_recv( httpd_req_t * req, char * buf, size_t buf_len )
{
    size_t remaining = req->content_len - req->body_read;
    size_t avail;
    size_t n;

    if( ( remaining == 0U ) || ( buf_len == 0U ) )
    {
        return 0;
    }

    avail = req->buf_fill - ( req->body_pos + req->body_read );

    if( avail == 0U )
    {
        int r = prvReadMore( req );

        if( r < 0 )
        {
            return r;
        }

        avail = req->buf_fill - ( req->body_pos + req->body_read );
    }

    n = ( buf_len < remaining ) ? buf_len : remaining;
    n = ( n < avail ) ? n : avail;
    ( void ) memcpy( buf, &req->buf[ req->body_pos + req->body_read ], n );
    req->body_read += n;

    return ( int ) n;
}

void httpd_resp_set_status( httpd_req_t * req, const char * status )
{
    req->status = status;
}

void httpd_resp_set_type( httpd_req_t * req, const char * type )
{
    req->content_type = type;
}

int httpd_resp_set_hdr( httpd_req_t * req, const char * field, const char * value )
{
    if( req->resp_hdr_count >= HTTPD_MAX_RESP_HEADERS )
    {
        return HTTPD_FAIL;
    }

    req->resp_hdr[ req->resp_hdr_count ].name = field;
    req->resp_hdr[ req->resp_hdr_count ].value = value;
    req->resp_hdr_count++;

    return HTTPD_OK;
}

static bool prvAppend( size_t * pxPos, const char * pcFormat, ... )
{
    va_list xArgs;
    int n;

    va_start( xArgs, pcFormat );
    n = vsnprintf( &cRespHdr[ *pxPos ], sizeof( cRespHdr ) - *pxPos, pcFormat, xArgs );
    va_end( xArgs );

    if( ( n < 0 ) || ( ( size_t ) n >= ( sizeof( cRespHdr ) - *pxPos ) ) )
    {
        return false;
    }

    *pxPos += ( size_t ) n;
    return true;
}

static bool prvBuildHeader( const httpd_req_t * req, size_t body_len, size_t * pxHdrLen )
{
    size_t pos = 0U;
    bool ok;

    ok = prvAppend( &pos, "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %u\r\nConnection: close\r\n",
                    req->status, req->content_type, ( unsigned int ) body_len );

    for( uint32_t i = 0U; ok && ( i < req->resp_hdr_count ); i++ )
    {
        ok = prvAppend( &pos, "%s: %s\r\n", req->resp_hdr[ i ].name, req->resp_hdr[ i ].value );
    }

    ok = ok && prvAppend( &pos, "\r\n" );
    *pxHdrLen = pos;

    return ok;
}

int httpd_resp_send( httpd_req_t * req, const char * buf, size_t buf_len )
{
    struct netconn * pxConn = ( struct netconn * ) req->conn;
    size_t hdr_len = 0U;

    if( req->sent )
    {
        return HTTPD_FAIL;
    }

    if( buf == NULL )
    {
        buf_len = 0U;
    }
    else if( buf_len == HTTPD_RESP_USE_STRLEN )
    {
        buf_len = strlen( buf );
    }

    req->sent = true;

    if( !prvBuildHeader( req, buf_len, &hdr_len ) )
    {
        LogError( "HTTP response header too large" );
        return HTTPD_FAIL;
    }

    if( netconn_write( pxConn, cRespHdr, hdr_len, NETCONN_COPY ) != ERR_OK )
    {
        return HTTPD_FAIL;
    }

    if( ( buf_len > 0U ) && ( netconn_write( pxConn, buf, buf_len, NETCONN_COPY ) != ERR_OK ) )
    {
        return HTTPD_FAIL;
    }

    return HTTPD_OK;
}
