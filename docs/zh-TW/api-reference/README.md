# API 參考

> 🌐 [English](../../en/api-reference/README.md) · [简体中文](../../api-reference/README.md) · 繁體中文

這是 Backlane 插件 **純 C ABI v1** 的完整參考，權威定義始終以 `include/backlane/sdk/` 下的標頭檔為準，本參考與之對應並補充語意說明

面向流程的講解見[插件開發](../developer-guide/plugin-development.md)

## 頁面

| 頁面 | 內容 |
| --- | --- |
| [生命週期與 Core 服務](lifecycle-and-core.md) | 插件入口、Host API、描述符、`backlane.core`、`plugin-state`、`localization` |
| [平台作用域服務](platform-services.md) | `config`、`storage`、`runtime-info`、`diagnostics`、`scheduler`、`commands`、`notifications` |
| [Interop 與記憶體](interop-and-memory.md) | `interop.signature`、`interop.hook`、`interop.patch`、記憶體 grant |
| [插件間 IPC](ipc.md) | `backlane.ipc` |
| [WebSocket 廣播](websocket.md) | `backlane.websocket` |
| [本機網頁](web.md) | `backlane.web` |
| [UI 服務](ui-services.md) | `backlane.ui`、`window`、`font`、`texture`、`input` |
| [UE5 服務](ue5-services.md) | `ue5.build`、`ahud`、`framework`、`process-event`、`names`、`objects`、`world` |
| [Manifest 與 capability](manifest-and-capabilities.md) | Manifest v2 schema、capability 映射、狀態碼 |

## ABI 約定

- 標頭檔為純 C（`extern "C"`），可同時被 C 與 C++ 編譯，C++ 可額外包含 `<backlane/sdk/cpp.hpp>`
- 呼叫約定巨集 `BACKLANE_CALL` 在 Win32 上是 `__cdecl`
- 插件匯出巨集 `BACKLANE_SDK_EXPORT`（`__declspec(dllexport)`）
- 不跨越 DLL 邊界傳遞 STL、例外、RTTI 物件、裸 UE 物件或 `ImGuiContext*`

### 版本常量（`version.h`）

| 常量 | 值 |
| --- | --- |
| `BACKLANE_SDK_VERSION_STRING` | 設定的發行版本（正式 tag 建置與 tag 一致，例如 `"1.0.1"`） |
| `BACKLANE_PLUGIN_API_V1_MAJOR` | `1` |
| `BACKLANE_PLUGIN_API_V1_MINOR` | `0` |
| `BACKLANE_PLUGIN_V1_ENTRY_NAME` | `"BacklanePluginEntryV1"` |

## 基礎型別（`base.h`）

```c
typedef struct BacklaneStringViewV1 { const char* data; size_t size; } BacklaneStringViewV1;
typedef struct BacklaneByteSpanV1 { const uint8_t* data; size_t size; } BacklaneByteSpanV1;
typedef struct BacklaneMutableByteSpanV1 { uint8_t* data; size_t size; } BacklaneMutableByteSpanV1;
typedef struct BacklaneGenerationHandleV1 { uint64_t id; uint64_t generation; } BacklaneGenerationHandleV1;
```

### 狀態碼 `BacklaneStatusCodeV1`

```c
typedef struct BacklaneStatusV1 { uint32_t code; uint32_t reserved; BacklaneStringViewV1 message; } BacklaneStatusV1;
```

| 值 | 名稱 | 含義 |
| --- | --- | --- |
| 0 | `BACKLANE_STATUS_V1_OK` | 成功 |
| 1 | `BACKLANE_STATUS_V1_INVALID_ARGUMENT` | 參數非法 |
| 2 | `BACKLANE_STATUS_V1_UNAVAILABLE` | 服務 / Feature 尚未發布或已降級 |
| 3 | `BACKLANE_STATUS_V1_NOT_FOUND` | 目標不存在（如無已儲存的文件、stale cursor） |
| 4 | `BACKLANE_STATUS_V1_BUFFER_TOO_SMALL` | 緩衝區不足（配合兩段式緩衝協定） |
| 5 | `BACKLANE_STATUS_V1_FAILED` | 一般失敗 |
| 6 | `BACKLANE_STATUS_V1_TIMEOUT` | 逾時 |
| 7 | `BACKLANE_STATUS_V1_PERMISSION_DENIED` | 未授權（capability / grant 缺失） |
| 8 | `BACKLANE_STATUS_V1_CONFLICT` | 衝突 |
| 9 | `BACKLANE_STATUS_V1_CANCELLED` | 已取消 |

C++ 輔助：`backlane::sdk::Ok()`、`Succeeded(status)`

### Feature 狀態 `BacklaneFeatureStateV1`

`BACKLANE_FEATURE_V1_UNAVAILABLE = 0`，`BACKLANE_FEATURE_V1_AVAILABLE = 1`，用於 `feature_state(feature_id)` 查詢

### 配置器 `BacklaneAllocatorV1`

宿主透過 `BacklaneHostApiV1::allocator` 暴露 `allocate` / `reallocate` / `release`，**宿主配置的記憶體由宿主 allocator 釋放**

## 服務查詢模型

宿主 `BacklaneHostApiV1::query_service(host_context, service_id, minimum_version, &table)` 回傳一個 opaque 服務表指標，每張服務表都以相同的三欄位前綴開頭：

```c
uint32_t struct_size;      // 本表实际大小
uint32_t service_version;  // 本表版本
void*    user;             // 调用每个函数时作为第一个参数回传
```

**消費者呼叫欄位前必須**確認 `struct_size` 涵蓋該欄位，且 `service_version` 不低於請求的 minimum_version，C++ wrapper `backlane::sdk::Host::Query<Service>(id, 1)` 校驗 Host API、服務表公共前綴和最低版本，失敗回傳空的 `ServiceRef<Service>`，它不保證追加欄位存在，使用 `invoke` 等擴充欄位時仍須單獨檢查 `struct_size`，當前 ABI 不提供舊版服務表或版本別名

> [!IMPORTANT]
> 服務表屬於**一個 Host 生命週期 generation**，來自已停止 / 已替換 generation 的快取表只能回傳 `UNAVAILABLE`（純量查詢回傳 0），不會在後續 Start generation 上恢復，每次生命週期後重新查詢

## 兩段式緩衝協定

許多回傳可變長度資料的函式使用形如 `(..., char* destination, size_t* inout_size)` 或 `MutableByteSpan + size_t*` 的簽章：

1. 先以 `destination = NULL`、`*inout_size = 0` 呼叫 → 回傳所需位元組數（寫入 `*inout_size`），status 通常為 `OK` 或 `BUFFER_TOO_SMALL`
2. 配置緩衝後再次呼叫 → 寫入資料，`*inout_size` 更新為實際寫入長度

## Generation Handle

`BacklaneGenerationHandleV1 { id, generation }` 標識一個宿主資源或物件快照，所有由 Platform / Interop / IPC 建立的 handle 都繫結 plugin generation，stale handle 會被拒絕，而不是解析到後來的物件身分，資源生命週期見[架構概覽 · 所有權與生命週期](../developer-guide/architecture.md#所有權與生命週期)

## 服務索引

| 服務 ID | 目前版本 | 所需 capability | 參考 |
| --- | --- | --- | --- |
| `backlane.core` | 1 | （記憶體操作另需 `memory-read` / `memory-write`） | [Core](lifecycle-and-core.md#backlanecore) |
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
| `backlane.mcp` | 1 | `mcp` | [mcp](../../../include/backlane/sdk/services/mcp.h) |
| `backlane.game-lifecycle` | 1 | `game-events` | [game-lifecycle](../../../include/backlane/sdk/services/game_lifecycle.h) |
| `backlane.mods` | 1 | `mods` | [mods](../../../include/backlane/sdk/services/mods.h) |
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

服務獨立版本化，`backlane.ue5.names` 目前為版本 2，`backlane.interop.signature` 支援版本 1 / 2 / 3，其餘列出的服務目前為版本 1，可選服務仍可能因 capability、活動 Profile 或 Feature gate 而不可用，插件必須按服務粒度降級
