#pragma once

#include "backlane/sdk/base.h"

#define BACKLANE_IPC_SERVICE_V1_ID "backlane.ipc"
#define BACKLANE_IPC_SERVICE_V1_VERSION 1u
#define BACKLANE_IPC_SCHEMA_HASH_V1_SIZE 32u

#ifdef __cplusplus
extern "C" {
#endif

typedef enum BacklaneIpcModeV1 {
    BACKLANE_IPC_MODE_V1_SYNC_REQUEST = 1u << 0u,
    BACKLANE_IPC_MODE_V1_ASYNC_REQUEST = 1u << 1u,
    BACKLANE_IPC_MODE_V1_EVENT = 1u << 2u
} BacklaneIpcModeV1;

typedef enum BacklaneIpcAffinityV1 {
    BACKLANE_IPC_AFFINITY_V1_CALLER = 0,
    BACKLANE_IPC_AFFINITY_V1_WORKER = 1,
    BACKLANE_IPC_AFFINITY_V1_LIFECYCLE = 2,
    BACKLANE_IPC_AFFINITY_V1_GAME = 3,
    BACKLANE_IPC_AFFINITY_V1_RENDER = 4
} BacklaneIpcAffinityV1;

typedef enum BacklaneIpcReentrancyV1 {
    BACKLANE_IPC_REENTRANCY_V1_REJECT = 0,
    BACKLANE_IPC_REENTRANCY_V1_ALLOW = 1
} BacklaneIpcReentrancyV1;

typedef enum BacklaneIpcErrorV1 {
    BACKLANE_IPC_ERROR_V1_NONE = 0,
    BACKLANE_IPC_ERROR_V1_PROVIDER_MISSING = 1,
    BACKLANE_IPC_ERROR_V1_VERSION_MISMATCH = 2,
    BACKLANE_IPC_ERROR_V1_SCHEMA_MISMATCH = 3,
    BACKLANE_IPC_ERROR_V1_MODE_UNAVAILABLE = 4,
    BACKLANE_IPC_ERROR_V1_TIMEOUT = 5,
    BACKLANE_IPC_ERROR_V1_REENTRANT_CYCLE = 6,
    BACKLANE_IPC_ERROR_V1_QUEUE_FULL = 7,
    BACKLANE_IPC_ERROR_V1_STALE_GENERATION = 8,
    BACKLANE_IPC_ERROR_V1_DEPENDENCY_REQUIRED = 9
} BacklaneIpcErrorV1;

typedef struct BacklaneIpcSchemaHashV1 {
    uint8_t bytes[BACKLANE_IPC_SCHEMA_HASH_V1_SIZE];
} BacklaneIpcSchemaHashV1;

typedef struct BacklaneIpcEndpointDescriptorV1 {
    uint32_t struct_size;
    BacklaneStringViewV1 endpoint_id;
    uint32_t major_version;
    uint32_t minor_version;
    BacklaneIpcSchemaHashV1 request_schema;
    BacklaneIpcSchemaHashV1 response_schema;
    BacklaneIpcSchemaHashV1 event_schema;
    uint32_t modes;
    uint32_t affinity;
    uint32_t timeout_milliseconds;
    uint32_t reentrancy;
    uint32_t maximum_request_bytes;
    uint32_t maximum_response_bytes;
    uint32_t maximum_event_bytes;
    uint32_t maximum_queue_depth;
} BacklaneIpcEndpointDescriptorV1;

typedef struct BacklaneIpcEndpointSelectorV1 {
    uint32_t struct_size;
    BacklaneStringViewV1 endpoint_id;
    uint32_t major_version;
    uint32_t minimum_minor_version;
    BacklaneIpcSchemaHashV1 request_schema;
    BacklaneIpcSchemaHashV1 response_schema;
    BacklaneIpcSchemaHashV1 event_schema;
} BacklaneIpcEndpointSelectorV1;

typedef struct BacklaneIpcRequestContextV1 {
    uint32_t struct_size;
    uint32_t reserved;
    uint64_t request_id;
    BacklaneStringViewV1 caller_plugin_id;
} BacklaneIpcRequestContextV1;

typedef BacklaneStatusV1 (BACKLANE_CALL *BacklaneIpcRequestHandlerV1)(
    void* user,
    const BacklaneIpcRequestContextV1* context,
    BacklaneByteSpanV1 request,
    BacklaneMutableByteSpanV1 response,
    size_t* response_size);

typedef void (BACKLANE_CALL *BacklaneIpcCompletionCallbackV1)(
    void* user,
    BacklaneGenerationHandleV1 pending_call,
    BacklaneStatusV1 status,
    BacklaneByteSpanV1 response);

typedef void (BACKLANE_CALL *BacklaneIpcEventCallbackV1)(
    void* user,
    BacklaneStringViewV1 endpoint_id,
    BacklaneByteSpanV1 event);

typedef struct BacklaneIpcServiceV1 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    BacklaneStatusV1 (BACKLANE_CALL *register_endpoint)(
        void* user,
        const BacklaneIpcEndpointDescriptorV1* descriptor,
        BacklaneIpcRequestHandlerV1 request_handler,
        void* callback_user,
        BacklaneGenerationHandleV1* endpoint);
    BacklaneStatusV1 (BACKLANE_CALL *unregister_endpoint)(
        void* user, BacklaneGenerationHandleV1 endpoint);
    BacklaneStatusV1 (BACKLANE_CALL *invoke)(
        void* user,
        const BacklaneIpcEndpointSelectorV1* selector,
        BacklaneByteSpanV1 request,
        BacklaneMutableByteSpanV1 response,
        size_t* response_size);
    BacklaneStatusV1 (BACKLANE_CALL *invoke_async)(
        void* user,
        const BacklaneIpcEndpointSelectorV1* selector,
        BacklaneByteSpanV1 request,
        BacklaneIpcCompletionCallbackV1 completion,
        void* completion_user,
        BacklaneGenerationHandleV1* pending_call);
    BacklaneStatusV1 (BACKLANE_CALL *cancel)(
        void* user, BacklaneGenerationHandleV1 pending_call);
    BacklaneStatusV1 (BACKLANE_CALL *subscribe)(
        void* user,
        const BacklaneIpcEndpointSelectorV1* selector,
        BacklaneIpcEventCallbackV1 callback,
        void* callback_user,
        BacklaneGenerationHandleV1* subscription);
    BacklaneStatusV1 (BACKLANE_CALL *unsubscribe)(
        void* user, BacklaneGenerationHandleV1 subscription);
    BacklaneStatusV1 (BACKLANE_CALL *publish)(
        void* user,
        BacklaneGenerationHandleV1 endpoint,
        BacklaneByteSpanV1 event);
} BacklaneIpcServiceV1;

#ifdef __cplusplus
}
#endif
