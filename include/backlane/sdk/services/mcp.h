#pragma once
#include "backlane/sdk/base.h"

#define BACKLANE_MCP_SERVICE_V1_ID "backlane.mcp"
#define BACKLANE_MCP_SERVICE_V1_VERSION 1u

#ifdef __cplusplus
extern "C" {
#endif

typedef enum BacklaneMcpDomainV1 {
    BACKLANE_MCP_DOMAIN_V1_LIFECYCLE = 1,
    BACKLANE_MCP_DOMAIN_V1_WORKER = 2,
    BACKLANE_MCP_DOMAIN_V1_GAME = 3
} BacklaneMcpDomainV1;

typedef enum BacklaneMcpToolFlagsV1 {
    BACKLANE_MCP_TOOL_V1_NONE = 0,
    BACKLANE_MCP_TOOL_V1_READ_ONLY = 1u << 0u,
    BACKLANE_MCP_TOOL_V1_DESTRUCTIVE = 1u << 1u
} BacklaneMcpToolFlagsV1;

typedef struct BacklaneMcpToolSpecV1 {
    uint32_t struct_size;
    uint32_t domain;
    uint32_t flags;
    uint32_t reserved;
    // Local tool name; the host prefixes it with the owning plugin ID.
    BacklaneStringViewV1 name;
    BacklaneStringViewV1 title;
    BacklaneStringViewV1 description;
    // UTF-8 JSON Schema object, copied before register_tool returns.
    BacklaneStringViewV1 input_schema;
} BacklaneMcpToolSpecV1;

// arguments is borrowed for the callback duration. Copy it for asynchronous work.
// Complete exactly once with a standard MCP CallToolResult JSON object.
typedef void (BACKLANE_CALL *BacklaneMcpToolCallbackV1)(
    void* user, BacklaneGenerationHandleV1 request, BacklaneStringViewV1 arguments);

typedef struct BacklaneMcpServiceV1 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    BacklaneStatusV1 (BACKLANE_CALL *register_tool)(
        void* user, const BacklaneMcpToolSpecV1* spec, BacklaneMcpToolCallbackV1 callback,
        void* callback_user, BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *release_tool)(
        void* user, BacklaneGenerationHandleV1 handle);
    // Result supports text and inline image content, e.g.
    // {"content":[{"type":"image","mimeType":"image/png","data":"<base64>"}]}.
    // The host copies result_json without parsing or I/O on the caller's domain.
    BacklaneStatusV1 (BACKLANE_CALL *complete)(
        void* user, BacklaneGenerationHandleV1 request, BacklaneStringViewV1 result_json);
    // Deferred Game work must check this immediately before applying a change.
    // Expired, cancelled, completed or stopped requests report active = 0.
    BacklaneStatusV1 (BACKLANE_CALL *request_active)(
        void* user, BacklaneGenerationHandleV1 request, int32_t* active);
} BacklaneMcpServiceV1;

#ifdef __cplusplus
}
#endif
