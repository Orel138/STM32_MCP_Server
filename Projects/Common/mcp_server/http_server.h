/*
 * Copyright (c) 2026 Orel138
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef HTTP_SERVER_H
#define HTTP_SERVER_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

/*
 * Minimal HTTP/1.1 server on top of the LwIP netconn API.
 * The API mimics the subset of esp_http_server used by the ESP32 MCP server,
 * so that the MCP code stays close to the original.
 * One connection is served at a time and closed after each response.
 */

#define HTTPD_OK                  ( 0 )
#define HTTPD_FAIL                ( -1 )
#define HTTPD_ERR_NOT_FOUND       ( -2 )
#define HTTPD_ERR_RESULT_TRUNC    ( -3 )

/* httpd_req_recv() error codes */
#define HTTPD_SOCK_ERR_FAIL       ( -1 )
#define HTTPD_SOCK_ERR_TIMEOUT    ( -3 )

/* httpd_resp_send() length meaning "use strlen( buf )" */
#define HTTPD_RESP_USE_STRLEN     ( ( size_t ) -1 )

#define HTTPD_MAX_URI_LEN         ( 64U )
#define HTTPD_MAX_REQ_HEADERS     ( 20U )
#define HTTPD_MAX_RESP_HEADERS    ( 6U )

typedef enum
{
    HTTP_GET = 0,
    HTTP_POST,
    HTTP_OPTIONS,
    HTTP_OTHER
} httpd_method_t;

typedef struct
{
    const char * name;
    const char * value;
} httpd_hdr_t;

typedef struct httpd_req
{
    httpd_method_t method;
    char uri[ HTTPD_MAX_URI_LEN ];
    size_t content_len;

    /* Private: request parsing state */
    void * conn;
    char * buf;
    size_t buf_size;
    size_t buf_fill;
    size_t body_pos;
    size_t body_read;
    httpd_hdr_t req_hdr[ HTTPD_MAX_REQ_HEADERS ];
    uint32_t req_hdr_count;

    /* Private: response state */
    const char * status;
    const char * content_type;
    httpd_hdr_t resp_hdr[ HTTPD_MAX_RESP_HEADERS ];
    uint32_t resp_hdr_count;
    bool sent;
} httpd_req_t;

typedef int ( * httpd_handler_t )( httpd_req_t * req );

typedef struct
{
    const char * uri;
    httpd_method_t method;
    httpd_handler_t handler;
} httpd_uri_t;

/* The uri table must stay valid while the server runs */
int httpd_start( uint16_t port, const httpd_uri_t * uris, size_t uri_count );

size_t httpd_req_get_hdr_value_len( const httpd_req_t * req, const char * field );
int httpd_req_get_hdr_value_str( const httpd_req_t * req, const char * field, char * val, size_t val_size );

/* Returns the number of body bytes copied, 0 at end of body, or an HTTPD_SOCK_ERR_* code */
int httpd_req_recv( httpd_req_t * req, char * buf, size_t buf_len );

/* Status, type and header strings are not copied: they must stay valid until httpd_resp_send() */
void httpd_resp_set_status( httpd_req_t * req, const char * status );
void httpd_resp_set_type( httpd_req_t * req, const char * type );
int httpd_resp_set_hdr( httpd_req_t * req, const char * field, const char * value );
int httpd_resp_send( httpd_req_t * req, const char * buf, size_t buf_len );

#endif /* HTTP_SERVER_H */
