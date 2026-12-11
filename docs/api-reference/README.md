# API 参考

> 🌐 [English](../en/api-reference/README.md) · 简体中文

这是 Backlane 插件 **纯 C ABI v1** 的完整参考。权威定义始终以 `include/backlane/sdk/` 下的头文件为准；本参考与之对应并补充语义说明。

面向流程的讲解见[插件开发](../developer-guide/plugin-development.md)。

## 页面

| 页面 | 内容 |
| --- | --- |
| [生命周期与 Core 服务](lifecycle-and-core.md) | 插件入口、Host API、描述符、`backlane.core`、`plugin-state`、`localization` |
| [平台作用域服务](platform-services.md) | `config`、`storage`、`runtime-info`、`diagnostics`、`scheduler`、`commands`、`notifications` |
| [Interop 与内存](interop-and-memory.md) | `interop.signature`、`interop.hook`、`interop.patch`、内存 grant |
| [插件间 IPC](ipc.md) | `backlane.ipc` |
| [WebSocket 广播](websocket.md) | `backlane.websocket` |
| [本机网页](web.md) | `backlane.web` |
| [UI 服务](ui-services.md) | `backlane.ui`、`window`、`font`、`texture`、`input` |
| [UE5 服务](ue5-services.md) | `ue5.build`、`ahud`、`framework`、`process-event`、`names`、`objects`、`world` |
| [Manifest 与 capability](manifest-and-capabilities.md) | Manifest v2 schema、capability 映射、状态码 |

## ABI 约定

- 头文件为纯 C（`extern "C"`），可同时被 C 与 C++ 编译。C++ 可额外包含 `<backlane/sdk/cpp.hpp>`。
- 调用约定宏 `BACKLANE_CALL` 在 Win32 上是 `__cdecl`。
- 插件导出宏 `BACKLANE_SDK_EXPORT`（`__declspec(dllexport)`）。
- 不跨越 DLL 边界传递 STL、异常、RTTI 对象、裸 UE 对象或 `ImGuiContext*`。

### 版本常量（`version.h`）

| 常量 | 值 |
| --- | --- |
| `BACKLANE_SDK_VERSION_STRING` | 配置的发行版本（正式 tag 构建与 tag 一致，例如 `"1.0.1"`） |
| `BACKLANE_PLUGIN_API_V1_MAJOR` | `1` |
| `BACKLANE_PLUGIN_API_V1_MINOR` | `0` |
| `BACKLANE_PLUGIN_V1_ENTRY_NAME` | `"BacklanePluginEntryV1"` |

## 基础类型（`base.h`）

```c
typedef struct BacklaneStringViewV1 { const char* data; size_t size; } BacklaneStringViewV1;
typedef struct BacklaneByteSpanV1 { const uint8_t* data; size_t size; } BacklaneByteSpanV1;
typedef struct BacklaneMutableByteSpanV1 { uint8_t* data; size_t size; } BacklaneMutableByteSpanV1;
typedef struct BacklaneGenerationHandleV1 { uint64_t id; uint64_t generation; } BacklaneGenerationHandleV1;
```

### 状态码 `BacklaneStatusCodeV1`

```c
typedef struct BacklaneStatusV1 { uint32_t code; uint32_t reserved; BacklaneStringViewV1 message; } BacklaneStatusV1;
```

| 值 | 名称 | 含义 |
| --- | --- | --- |
| 0 | `BACKLANE_STATUS_V1_OK` | 成功 |
| 1 | `BACKLANE_STATUS_V1_INVALID_ARGUMENT` | 参数非法 |
| 2 | `BACKLANE_STATUS_V1_UNAVAILABLE` | 服务 / Feature 尚未发布或已降级 |
| 3 | `BACKLANE_STATUS_V1_NOT_FOUND` | 目标不存在（如无保存文档、stale cursor） |
| 4 | `BACKLANE_STATUS_V1_BUFFER_TOO_SMALL` | 缓冲区不足（配合两段式缓冲协议） |
| 5 | `BACKLANE_STATUS_V1_FAILED` | 一般失败 |
| 6 | `BACKLANE_STATUS_V1_TIMEOUT` | 超时 |
| 7 | `BACKLANE_STATUS_V1_PERMISSION_DENIED` | 未授权（capability / grant 缺失） |
| 8 | `BACKLANE_STATUS_V1_CONFLICT` | 冲突 |
| 9 | `BACKLANE_STATUS_V1_CANCELLED` | 已取消 |

C++ 辅助：`backlane::sdk::Ok()`、`Succeeded(status)`。

### Feature 状态 `BacklaneFeatureStateV1`

`BACKLANE_FEATURE_V1_UNAVAILABLE = 0`，`BACKLANE_FEATURE_V1_AVAILABLE = 1`。用于 `feature_state(feature_id)` 查询。

### 分配器 `BacklaneAllocatorV1`

宿主通过 `BacklaneHostApiV1::allocator` 暴露 `allocate` / `reallocate` / `release`。**宿主分配的内存由宿主 allocator 释放。**

## 服务查询模型

宿主 `BacklaneHostApiV1::query_service(host_context, service_id, minimum_version, &table)` 返回一个 opaque 服务表指针。每张服务表都以相同的三字段前缀开头：

```c
uint32_t struct_size;      // 本表实际大小
uint32_t service_version;  // 本表版本
void*    user;             // 调用每个函数时作为第一个参数回传
```

**消费者调用字段前必须**确认 `struct_size` 覆盖该字段，且 `service_version` 不低于请求的 minimum_version。C++ wrapper `backlane::sdk::Host::Query<Service>(id, 1)` 校验 Host API、服务表公共前缀和最低版本，失败返回空 `ServiceRef<Service>`；它不保证追加字段存在，使用 `invoke` 等扩展字段时仍须单独检查 `struct_size`。当前 ABI 不提供旧版服务表或版本别名。

> [!IMPORTANT]
> 服务表属于**一个 Host 生命周期 generation**。来自已停止 / 已替换 generation 的缓存表只能返回 `UNAVAILABLE`（标量查询返回 0），不会在后续 Start generation 上恢复。每次生命周期后重新查询。

## 两段式缓冲协议

许多返回可变长度数据的函数使用形如 `(..., char* destination, size_t* inout_size)` 或 `MutableByteSpan + size_t*` 的签名：

1. 先以 `destination = NULL`、`*inout_size = 0` 调用 → 返回所需字节数（写入 `*inout_size`），status 通常为 `OK` 或 `BUFFER_TOO_SMALL`。
2. 分配缓冲后再次调用 → 写入数据，`*inout_size` 更新为实际写入长度。

## Generation Handle

`BacklaneGenerationHandleV1 { id, generation }` 标识一个宿主资源或对象快照。所有由 Platform / Interop / IPC 创建的 handle 都绑定 plugin generation；stale handle 会被拒绝，而不是解析到后来的对象身份。资源生命周期见[架构概览 · 所有权与生命周期](../developer-guide/architecture.md#所有权与生命周期)。

## 服务索引

| 服务 ID | 当前版本 | 所需 capability | 参考 |
| --- | --- | --- | --- |
| `backlane.core` | 1 | （内存操作另需 `memory-read` / `memory-write`） | [Core](lifecycle-and-core.md#backlanecore) |
| `backlane.plugin-state` | 1 | `configuration` | [plugin-state](lifecycle-and-core.md#backlaneplugin-state) |
| `backlane.localization` | 1 | `ui` | [localization](lifecycle-and-core.md#backlanelocalization) |
| `backlane.config` | 1 | `configuration` | [config](platform-services.md#backlaneconfig) |
| `backlane.storage` | 1 | `storage` | [storage](platform-services.md#backlanestorage) |
| `backlane.json` | 1 | `json` | [json](platform-services.md#backlanejson) |
| `backlane.profile` | 1 | `json` | [profile](platform-services.md#backlaneprofile) |
| `backlane.runtime-info` | 1 | `runtime-info` | [runtime-info](platform-services.md#backlaneruntime-info) |
| `backlane.diagnostics` | 1 | `diagnostics` | [diagnostics](platform-services.md#backlanediagnostics) |
| `backlane.scheduler` | 1 | `scheduler` | [scheduler](platform-services.md#backlanescheduler) |
| `backlane.commands` | 1 | `commands` | [commands](platform-services.md#backlanecommands) |
| `backlane.notifications` | 1 | `notifications` | [notifications](platform-services.md#backlanenotifications) |
| `backlane.interop.signature` | 1 / 2 / 3 | `interop-signature` | [signature](interop-and-memory.md#backlaneinteropsignature) |
| `backlane.interop.hook` | 1 | `interop-hook` | [hook](interop-and-memory.md#backlaneinterophook) |
| `backlane.interop.patch` | 1 | `interop-patch` | [patch](interop-and-memory.md#backlaneinteroppatch) |
| `backlane.mcp` | 1 | `mcp` | [mcp](../../include/backlane/sdk/services/mcp.h) |
| `backlane.game-lifecycle` | 1 | `game-events` | [game-lifecycle](../../include/backlane/sdk/services/game_lifecycle.h) |
| `backlane.mods` | 1 | `mods` | [mods](../../include/backlane/sdk/services/mods.h) |
| `backlane.ipc` | 1 | `ipc` | [ipc](ipc.md) |
| `backlane.websocket` | 1 | `websocket` | [websocket](websocket.md) |
| `backlane.web` | 1 | `web` | [web](web.md) |
| `backlane.ui` | 1 | `ui` | [ui](ui-services.md#backlaneui) |
| `backlane.window` | 1 | `ui-window` | [window](ui-services.md#backlanewindow) |
| `backlane.font` | 1 | `ui-font` | [font](ui-services.md#backlanefont) |
| `backlane.texture` | 1 | `ui-texture` | [texture](ui-services.md#backlanetexture) |
| `backlane.texture.gpu` | 1 | `ui-texture` | [texture.gpu](ui-services.md#backlanetexturegpu) |
| `backlane.input` | 1 | `input` | [input](ui-services.md#backlaneinput) |
| `backlane.ue5.build` | 1 | `ue5-build` | [ue5.build](ue5-services.md#backlaneue5build) |
| `backlane.ue5.ahud` | 1 | `ue5-ahud` | [ue5.ahud](ue5-services.md#backlaneue5ahud) |
| `backlane.ue5.framework` | 1 | `game-events` | [ue5.framework](ue5-services.md#backlaneue5framework) |
| `backlane.ue5.process-event` | 1 | `game-events` | [ue5.process-event](ue5-services.md#backlaneue5process-event) |
| `backlane.ue5.names` | 2 | `ue5-names` | [ue5.names](ue5-services.md#backlaneue5names) |
| `backlane.ue5.objects` | 1 | `ue5-objects` | [ue5.objects](ue5-services.md#backlaneue5objects) |
| `backlane.ue5.world` | 1 | `ue5-world` | [ue5.world](ue5-services.md#backlaneue5world) |
| `backlane.ue5.streaming-source` | 1 | `ue5-streaming-source` | [ue5.streaming-source](ue5-services.md#backlaneue5streaming-source) |
| `backlane.ue5.assets` | 1 | `ue5-assets` | [ue5.assets](ue5-services.md#backlaneue5assets) |

服务独立版本化；`backlane.ue5.names` 当前为版本 2，`backlane.interop.signature` 支持版本 1 / 2 / 3，其余列出的服务当前为版本 1。可选服务仍可能因 capability、活动 Profile 或 Feature gate 而不可用，插件必须按服务粒度降级。
