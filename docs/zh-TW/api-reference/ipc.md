# 插件間 IPC

對應標頭檔：`services/ipc.h`，這是插件之間通訊的**唯一**機制，它不是[診斷管道協定](../user-guide/diagnostics-cli.md)，所有端點、訂閱與 pending call 資源繫結到插件 ID 與 generation，載荷是有界、呼叫方所有的位元組，通用約定見 [API 參考總覽](README.md)

- **ID**：`"backlane.ipc"` · **版本** 1 · **capability** `ipc`
- **schema hash 大小**：`BACKLANE_IPC_SCHEMA_HASH_V1_SIZE` = 32 位元組

## 列舉

```c
typedef enum BacklaneIpcModeV1 {                  // 位标志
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

## 描述與選擇結構

```c
typedef struct BacklaneIpcSchemaHashV1 { uint8_t bytes[BACKLANE_IPC_SCHEMA_HASH_V1_SIZE]; } BacklaneIpcSchemaHashV1;

typedef struct BacklaneIpcEndpointDescriptorV1 {
    uint32_t struct_size;
    BacklaneStringViewV1 endpoint_id;
    uint32_t major_version, minor_version;
    BacklaneIpcSchemaHashV1 request_schema, response_schema, event_schema;
    uint32_t modes;         // BacklaneIpcModeV1 位组合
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

呼叫方用 selector 宣告期望的 `major_version` 與 `minimum_minor_version` 以及三個 schema hash，宿主據此匹配 provider 端點，並在 version / schema 不符時回傳相應錯誤

## 回呼型別

```c
typedef BacklaneStatusV1 (BACKLANE_CALL *BacklaneIpcRequestHandlerV1)(void* user,
    const BacklaneIpcRequestContextV1* context, BacklaneByteSpanV1 request,
    BacklaneMutableByteSpanV1 response, size_t* response_size);
typedef void (BACKLANE_CALL *BacklaneIpcCompletionCallbackV1)(void* user,
    BacklaneGenerationHandleV1 pending_call, BacklaneStatusV1 status, BacklaneByteSpanV1 response);
typedef void (BACKLANE_CALL *BacklaneIpcEventCallbackV1)(void* user,
    BacklaneStringViewV1 endpoint_id, BacklaneByteSpanV1 event);
```

## 服務表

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

| 函式 | 說明 |
| --- | --- |
| `register_endpoint` | 註冊 provider 端點，帶 request handler，回傳 endpoint handle |
| `unregister_endpoint` | 註銷端點 |
| `invoke` | 同步請求，`response` 為兩段式緩衝 |
| `invoke_async` | 非同步請求，完成時回呼 `completion`，回傳 pending call handle |
| `cancel` | 取消 pending 非同步呼叫 |
| `subscribe` / `unsubscribe` | 訂閱 / 取消訂閱端點事件 |
| `publish` | provider 端點發布事件 |

> [!NOTE]
> 相依關係：若 selector 要求的 provider 屬於未宣告的相依，宿主可能回傳 `BACKLANE_IPC_ERROR_V1_DEPENDENCY_REQUIRED`，所有端點、訂閱與 pending call 資源都繫結插件 ID 與 generation，其所有權模型見[架構概覽 · 所有權與生命週期](../developer-guide/architecture.md#所有權與生命週期)
