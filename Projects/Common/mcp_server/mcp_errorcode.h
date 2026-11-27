#pragma once
// JSON-RPC 2.0 reserved codes + MCP-specific server codes.
// Source: https://www.jsonrpc.org/specification#error_object
//         https://modelcontextprotocol.io (server error range -32000..-32099)

// --- JSON-RPC 2.0 standard errors (fixed by the spec, do not renumber) ---
#define JSONRPC_PARSE_ERROR      -32700 // Invalid JSON received
#define JSONRPC_INVALID_REQUEST  -32600 // Valid JSON, but not a conforming JSON-RPC request
#define JSONRPC_METHOD_NOT_FOUND -32601 // Unknown "method"
#define JSONRPC_INVALID_PARAMS   -32602 // Method exists, but params are wrong
#define JSONRPC_INTERNAL_ERROR   -32603 // Generic server-side failure

// -32000 to -32099 reserved for implementation-defined server errors.
// MCP itself defines a few conventional ones in that range:
#define MCP_CONNECTION_CLOSED    -32000 // Connection closed unexpectedly
#define MCP_REQUEST_TIMEOUT      -32001 // Request timed out
#define MCP_REQUEST_CANCELLED    -32002 // Request was cancelled (notifications/cancelled)

// Free range for this project's own application-level errors
#define APP_TIME_NOT_SYNCED      -32010 // SNTP has not set the clock yet
