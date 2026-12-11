# Inter-plugin IPC

Corresponding header: `services/ipc.h`. This is the **only** mechanism for communication between plugins; it is not the [diagnostics CLI protocol](../user-guide/diagnostics-cli.md). All endpoints, subscriptions and pending call resources are bound to the plugin ID and generation. Payloads are bounded bytes owned by the caller. For general conventions see the [API reference overview](README.md).

- **ID**: `"backlane.ipc"` · **version** 1 · **capability** `ipc`
- **schema hash size**: `BACKLANE_IPC_SCHEMA_HASH_V1_SIZE` = 32 bytes

## Enumerations

```c
typedef enum BacklaneIpcModeV1 {                  // bit flags
    BACKLANE_IPC_MODE_V1_SYNC_REQUEST  = 1u << 0u,
    BACKLANE_IPC_MODE_V1_ASYNC_REQUEST = 1u << 1u,
    BACKLANE_IPC_MODE_V1_EVENT         = 1u << 2u
} BacklaneIpcModeV1;

typedef enum BacklaneIpcAffinityV1 {
    BACKLANE_IPC_AFFINITY_V1_CALLER = 0, BACKLANE_IPC_AFFINITY_V1_WORKER = 1,
    BACKLANE_IPC_AFFINITY_V1_LIFECYCLE = 2, BACKLANE_IPC_AFFINITY_V1_GAME = 3,
    BACKLANE_IPC_AFFINITY_V1_RENDER = 4
} BacklaneIpcAffinityV1;

typedef enum BacklaneIpcReentrancyV1 {
    BACKLANE_IPC_REENTRANCY_V1_REJECT = 0, BACKLANE_IPC_REENTRANCY_V1_ALLOW = 1
} BacklaneIpcReentrancyV1;

typedef enum BacklaneIpcErrorV1 {
    BACKLANE_IPC_ERROR_V1_NONE = 0, BACKLANE_IPC_ERROR_V1_PROVIDER_MISSING = 1,
    BACKLANE_IPC_ERROR_V1_VERSION_MISMATCH = 2, BACKLANE_IPC_ERROR_V1_SCHEMA_MISMATCH = 3,
    BACKLANE_IPC_ERROR_V1_MODE_UNAVAILABLE = 4, BACKLANE_IPC_ERROR_V1_TIMEOUT = 5,
    BACKLANE_IPC_ERROR_V1_REENTRANT_CYCLE = 6, BACKLANE_IPC_ERROR_V1_QUEUE_FULL = 7,
    BACKLANE_IPC_ERROR_V1_STALE_GENERATION = 8, BACKLANE_IPC_ERROR_V1_DEPENDENCY_REQUIRED = 9
} BacklaneIpcErrorV1;
```

## Descriptor and selector structs

```c
typedef struct BacklaneIpcSchemaHashV1 { uint8_t bytes[BACKLANE_IPC_SCHEMA_HASH_V1_SIZE]; } BacklaneIpcSchemaHashV1;

typedef struct BacklaneIpcEndpointDescriptorV1 {
    uint32_t struct_size;
    BacklaneStringViewV1 endpoint_id;
    uint32_t major_version, minor_version;
    BacklaneIpcSchemaHashV1 request_schema, response_schema, event_schema;
    uint32_t modes;         // combination of BacklaneIpcModeV1 bits
    uint32_t affinity;      // BacklaneIpcAffinityV1
    uint32_t timeout_milliseconds;
    uint32_t reentrancy;    // BacklaneIpcReentrancyV1
    uint32_t maximum_request_bytes, maximum_response_bytes, maximum_event_bytes;
    uint32_t maximum_queue_depth;
} BacklaneIpcEndpointDescriptorV1;

typedef struct BacklaneIpcEndpointSelectorV1 {
    uint32_t struct_size;
    BacklaneStringViewV1 endpoint_id;
    uint32_t major_version, minimum_minor_version;
    BacklaneIpcSchemaHashV1 request_schema, response_schema, event_schema;
} BacklaneIpcEndpointSelectorV1;

typedef struct BacklaneIpcRequestContextV1 {
    uint32_t struct_size; uint32_t reserved;
    uint64_t request_id;
    BacklaneStringViewV1 caller_plugin_id;
} BacklaneIpcRequestContextV1;
```

The caller uses the selector to declare the expected `major_version`, `minimum_minor_version` and the three schema hashes; the host matches a provider endpoint against them and returns the corresponding error when the version or schema does not fit.

## Callback types

```c
typedef BacklaneStatusV1 (BACKLANE_CALL *BacklaneIpcRequestHandlerV1)(void* user,
    const BacklaneIpcRequestContextV1* context, BacklaneByteSpanV1 request,
    BacklaneMutableByteSpanV1 response, size_t* response_size);
typedef void (BACKLANE_CALL *BacklaneIpcCompletionCallbackV1)(void* user,
    BacklaneGenerationHandleV1 pending_call, BacklaneStatusV1 status, BacklaneByteSpanV1 response);
typedef void (BACKLANE_CALL *BacklaneIpcEventCallbackV1)(void* user,
    BacklaneStringViewV1 endpoint_id, BacklaneByteSpanV1 event);
```

## Service table

```c
typedef struct BacklaneIpcServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *register_endpoint)(void* user,
        const BacklaneIpcEndpointDescriptorV1* descriptor,
        BacklaneIpcRequestHandlerV1 request_handler, void* callback_user,
        BacklaneGenerationHandleV1* endpoint);
    BacklaneStatusV1 (BACKLANE_CALL *unregister_endpoint)(void* user, BacklaneGenerationHandleV1 endpoint);
    BacklaneStatusV1 (BACKLANE_CALL *invoke)(void* user,
        const BacklaneIpcEndpointSelectorV1* selector, BacklaneByteSpanV1 request,
        BacklaneMutableByteSpanV1 response, size_t* response_size);
    BacklaneStatusV1 (BACKLANE_CALL *invoke_async)(void* user,
        const BacklaneIpcEndpointSelectorV1* selector, BacklaneByteSpanV1 request,
        BacklaneIpcCompletionCallbackV1 completion, void* completion_user,
        BacklaneGenerationHandleV1* pending_call);
    BacklaneStatusV1 (BACKLANE_CALL *cancel)(void* user, BacklaneGenerationHandleV1 pending_call);
    BacklaneStatusV1 (BACKLANE_CALL *subscribe)(void* user,
        const BacklaneIpcEndpointSelectorV1* selector,
        BacklaneIpcEventCallbackV1 callback, void* callback_user,
        BacklaneGenerationHandleV1* subscription);
    BacklaneStatusV1 (BACKLANE_CALL *unsubscribe)(void* user, BacklaneGenerationHandleV1 subscription);
    BacklaneStatusV1 (BACKLANE_CALL *publish)(void* user,
        BacklaneGenerationHandleV1 endpoint, BacklaneByteSpanV1 event);
} BacklaneIpcServiceV1;
```

| Function | Description |
| --- | --- |
| `register_endpoint` | Registers a provider endpoint with its request handler; returns an endpoint handle |
| `unregister_endpoint` | Unregisters the endpoint |
| `invoke` | Synchronous request; `response` uses the two-phase buffer protocol |
| `invoke_async` | Asynchronous request; calls back `completion` when it completes; returns a pending call handle |
| `cancel` | Cancels a pending asynchronous call |
| `subscribe` / `unsubscribe` | Subscribes to / unsubscribes from endpoint events |
| `publish` | The provider endpoint publishes an event |

> [!NOTE]
> Dependencies: if the provider required by the selector belongs to a dependency you did not declare, the host may return `BACKLANE_IPC_ERROR_V1_DEPENDENCY_REQUIRED`. All endpoints, subscriptions and pending call resources are bound to the plugin ID and generation; for the ownership model see [Architecture overview · Ownership and lifecycle](../developer-guide/architecture.md#ownership-and-lifecycle).
