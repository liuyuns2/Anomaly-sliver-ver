# 平台作用域服務

對應標頭檔：`services/platform.h`
這些服務是彼此獨立版本化的作用域服務表，各自需要對應 capability
通用約定見 [API 參考總覽](README.md)

## 通用類型

```c
typedef enum BacklaneNotificationSeverityV1 {
    BACKLANE_NOTIFICATION_V1_INFO = 0, BACKLANE_NOTIFICATION_V1_WARNING = 1,
    BACKLANE_NOTIFICATION_V1_ERROR = 2
} BacklaneNotificationSeverityV1;

typedef struct BacklaneRuntimeInfoV1 {
    uint32_t struct_size;
    uint32_t runtime_version_major, runtime_version_minor, runtime_version_patch;
    uint32_t process_id, thread_id;
    uint64_t uptime_milliseconds, plugin_generation;
} BacklaneRuntimeInfoV1;
```

回呼 typedef：

```c
typedef BacklaneStatusV1 (BACKLANE_CALL *BacklaneConfigMigrationV1)(void* user,
    uint32_t source_schema_version, BacklaneByteSpanV1 source,
    BacklaneMutableByteSpanV1 destination, size_t* inout_size);
typedef BacklaneStatusV1 (BACKLANE_CALL *BacklaneDiagnosticSelfTestV1)(void* user,
    BacklaneMutableByteSpanV1 destination, size_t* inout_size);
typedef void (BACKLANE_CALL *BacklaneTaskCallbackV1)(void* user, BacklaneGenerationHandleV1 task);
typedef BacklaneStatusV1 (BACKLANE_CALL *BacklaneCommandCallbackV1)(void* user,
    BacklaneStringViewV1 arguments, BacklaneMutableByteSpanV1 destination, size_t* inout_size);
```

---

## `backlane.config`

- **ID**：`"backlane.config"` · **版本** 1 · **capability** `configuration`

管理**插件本地**的 JSON 文件：註冊 schema，然後讀 / 原子寫 / 遷移
宿主擁有持久化位置（`Backlane\config\plugins\`）

```c
typedef struct BacklaneConfigServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *register_schema)(void* user,
        BacklaneStringViewV1 schema_id, uint32_t schema_version,
        BacklaneByteSpanV1 schema_json, BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *unregister_schema)(void* user, BacklaneGenerationHandleV1 handle);
    BacklaneStatusV1 (BACKLANE_CALL *read)(void* user, BacklaneStringViewV1 schema_id,
        uint32_t* schema_version, BacklaneMutableByteSpanV1 destination, size_t* inout_size);
    BacklaneStatusV1 (BACKLANE_CALL *write_atomic)(void* user, BacklaneStringViewV1 schema_id,
        uint32_t schema_version, BacklaneByteSpanV1 document);
    BacklaneStatusV1 (BACKLANE_CALL *migrate)(void* user, BacklaneStringViewV1 schema_id,
        BacklaneConfigMigrationV1 migration, void* migration_user);
} BacklaneConfigServiceV1;
```

| 函式 | 說明 |
| --- | --- |
| `register_schema` | 在**每個已載入 generation** 中註冊穩定的 `schema_id`，之後才能 read / write / migrate；回傳的 handle 由 Scope 擁有 |
| `unregister_schema` | 註銷 schema handle |
| `read` | 兩段式緩衝讀取持久文件；`NOT_FOUND` 表示尚無儲存；`schema_version` 回傳儲存版本 |
| `write_atomic` | 對註冊 schema 校驗後**原子替換**文件 |
| `migrate` | 用回呼把舊版本文件遷移到目前 schema |

用法見 [`examples/reliable_config`](../../../examples/reliable_config/plugin.cpp)

### C++ 設定儲存佇列

`backlane/sdk/config_save_queue.hpp` 提供僅在插件 DLL 內使用的
`backlane::sdk::ConfigSaveQueue`，不改變 C ABI，隨 SDK 一起安裝
manifest 宣告 `backlane.config` / `backlane.scheduler` v1 以及
`configuration` / `scheduler` capability

在 Lifecycle 註冊 schema 後呼叫 `Bind(host, config, schema_id, schema_version)`
`Queue(document)` 複製最新的 JSON 文件，不執行檔案 I/O；連續修改合併為最後一份快照，
停止修改 500 ms 後由 Worker 呼叫 `write_atomic`
回傳 `true` 只表示已入佇列，尚不代表落盤
寫入失敗會保留待儲存內容供後續重試；排程服務不可用時，需要主動呼叫 `Flush()`

`Flush()` 同步儲存待寫內容，只能在 Worker/Lifecycle 呼叫；沒有待寫內容或儲存成功回傳
`true`，失敗回傳 `false`
插件應在 `on_stop` 中呼叫並處理結果，在 `on_unload` 才銷毀佇列
佇列必須存活到所屬 generation 的非同步回呼全部結束
`Reset()` 丟棄待寫內容，不取消已排程任務；它與重新 `Bind()` 都只能在回呼排空後於 Lifecycle 執行

---

## `backlane.storage`

- **ID**：`"backlane.storage"` · **版本** 1 · **capability** `storage`

插件私有的原始檔案讀 / 原子寫 / 刪除（相對路徑）

```c
typedef struct BacklaneStorageServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *read)(void* user, BacklaneStringViewV1 relative_path,
        BacklaneMutableByteSpanV1 destination, size_t* inout_size);
    BacklaneStatusV1 (BACKLANE_CALL *write_atomic)(void* user,
        BacklaneStringViewV1 relative_path, BacklaneByteSpanV1 source);
    BacklaneStatusV1 (BACKLANE_CALL *remove)(void* user, BacklaneStringViewV1 relative_path);
} BacklaneStorageServiceV1;
```

結構化設定優先用 `backlane.config`；`storage` 適合二進位或非 schema 資料

---

## `backlane.json`

- **ID**：`"backlane.json"` · **版本** 1 · **capability** `json`

為插件提供作用域內的輕量 JSON DOM 解析 / 遍歷 / 序列化
所有回傳的 handle 都繫結 plugin generation，插件停止時由 Scope 統一失效；插件也可以在不再使用時主動 `release`

```c
typedef enum BacklaneJsonKindV1 {
    BACKLANE_JSON_V1_NULL = 0, BACKLANE_JSON_V1_BOOLEAN = 1,
    BACKLANE_JSON_V1_NUMBER = 2, BACKLANE_JSON_V1_STRING = 3,
    BACKLANE_JSON_V1_ARRAY = 4, BACKLANE_JSON_V1_OBJECT = 5
} BacklaneJsonKindV1;

typedef struct BacklaneJsonServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *parse)(void* user, BacklaneStringViewV1 document,
        BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *release)(void* user, BacklaneGenerationHandleV1 handle);
    BacklaneStatusV1 (BACKLANE_CALL *kind)(void* user, BacklaneGenerationHandleV1 handle,
        uint32_t* kind);
    BacklaneStatusV1 (BACKLANE_CALL *boolean_value)(void* user,
        BacklaneGenerationHandleV1 handle, int32_t* value);
    BacklaneStatusV1 (BACKLANE_CALL *number_value)(void* user,
        BacklaneGenerationHandleV1 handle, double* value);
    BacklaneStatusV1 (BACKLANE_CALL *string_value)(void* user,
        BacklaneGenerationHandleV1 handle, char* destination, size_t* inout_size);
    BacklaneStatusV1 (BACKLANE_CALL *array_size)(void* user,
        BacklaneGenerationHandleV1 handle, size_t* size);
    BacklaneStatusV1 (BACKLANE_CALL *array_item)(void* user,
        BacklaneGenerationHandleV1 handle, size_t index, BacklaneGenerationHandleV1* child);
    BacklaneStatusV1 (BACKLANE_CALL *object_size)(void* user,
        BacklaneGenerationHandleV1 handle, size_t* size);
    BacklaneStatusV1 (BACKLANE_CALL *object_key_at)(void* user,
        BacklaneGenerationHandleV1 handle, size_t index, char* destination,
        size_t* inout_size);
    BacklaneStatusV1 (BACKLANE_CALL *object_find)(void* user,
        BacklaneGenerationHandleV1 handle, BacklaneStringViewV1 key,
        BacklaneGenerationHandleV1* child);
    BacklaneStatusV1 (BACKLANE_CALL *serialize)(void* user,
        BacklaneGenerationHandleV1 handle, char* destination, size_t* inout_size);
} BacklaneJsonServiceV1;
```

`parse` 接受完整 UTF-8 JSON 文件；`string_value` / `serialize` / `object_key_at` 遵循
兩段式緩衝協定
`array_item` 和 `object_find` 回傳的 child handle 也必須釋放，或隨
plugin generation 一起失效

---

## `backlane.profile`

- **ID**：`"backlane.profile"` · **版本** 1 · **capability** `json`
- 標頭檔：`backlane/sdk/services/profile.h`；C++ 輔助：`backlane/sdk/profile.hpp`
- manifest 同時宣告 `backlane.profile` 和 `backlane.json` v1

```c
typedef struct BacklaneProfileServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *load)(void* user,
        BacklaneStringViewV1 relative_path, BacklaneGenerationHandleV1* document);
} BacklaneProfileServiceV1;
```

`load("compatibility.profile.json")` 從插件目前 DLL generation 的套件快照中讀取
`profile/compatibility.profile.json`，不存取使用者 state/config 目錄
僅 Lifecycle/Worker 可呼叫；Game/Render 回傳 `UNAVAILABLE`
輸入必須是 UTF-8 相對 `.json` 路徑，最多 512 位元組；拒絕絕對路徑、
父目錄遍歷、reparse 和超過 1 MiB 的檔案
缺少的檔案回傳 `NOT_FOUND`，路徑、格式或 schema
錯誤回傳 `INVALID_ARGUMENT`，I/O 故障回傳 `FAILED`；失敗時輸出 handle 為零

回傳值是唯讀 `backlane.json` 文件 handle，使用該服務查詢並 `release`
每個 child handle 獨立持有文件，釋放 root 不影響尚存的 child；所有 handle 均受 generation 和 PluginScope 管理
C++ `LoadProfile` 回傳包含字串、佈局和候選的自有 `Profile` 快照，回傳前釋放暫時宿主 handle，
無需插件相依第三方 JSON 函式庫
`Profile::symbol(name)` 對未宣告名稱拋出 `std::out_of_range`，插件應在安裝 Hook 前檢查自身需要的欄位

同一個公開標頭檔還提供插件側 C++ 輔助介面，隨獨立 SDK 安裝，不改變 C ABI：

- `ProfileContract{game, module, section, contract}` 與 `LoadProfile(host, filename, expected)`：
  校驗呼叫方宣告的語義合約；`Profile::Matches` 可校驗既有快照
- `Profile::Value(key, maximum, alignment=1)`：檢查必需欄位、上界及對齊，失敗拋出例外，不能跨 DLL 回呼邊界傳播
- `MatchesProfileEntry(core, profile, symbol, address, observer_detour=false)`：在受控位址校驗入口
  最後一個參數僅用於宿主五位元組 E9 observer detour，啟用後仍必須匹配剩餘入口位元組
- `ProfileScanCache::Prepare(host, profile, symbols, prefer_batch=true)` / `Resolve(core, profile, name)`：
  同一 Profile 的指定符號共用去重複掃描結果；`Resolve` 仍校驗唯一候選、呼叫目標及入口
  僅在本次初始化內使用快取
- `ProfileSnapshot::Load(api, filename, expected, known_entries={}, batch_signatures=false, layout_symbol={})`：
  載入與解析後發布插件自有快照，提供 `Address`、`Selected`、`Pattern`、`Value`、`MatchesEntry`、`Document`
  指定的佈局符號必須唯一解析成功；其他未解析符號位址為零，由插件停用相依功能
  失敗不替換舊快照，呼叫方必須檢查回傳值；成功載入、賦值或銷毀會使舊的借用參照失效
  初始化和讀取不得並行

這些介面沒有遊戲專用預設條件，佈局候選符號由插件顯式指定
原有 `LoadProfile` 和
`ResolveProfileSymbol` 保持可用
詳見[插件開發中的 Profile 範例](../developer-guide/plugin-development.md)

所有插件共用倉庫 `schemas/plugin-profile.schema.json`（SDK 安裝到 `share/backlane/schemas/`）
`schemaVersion` 固定為 1，不接受未知根欄位、重複鍵或重複符號名：

| 欄位 | 內容 |
| --- | --- |
| `game` / `module` / `section` | 遊戲識別字、模組名與 PE 節名 |
| `contract` | 插件實作的語義合約；不包含或匹配 Build identity |
| `layout` | 名稱到 uint32 的共享偏移、尺寸與種子 |
| `symbols` | 0–128 個 `{name, candidates}`，每個符號 1–16 個候選 |
| 候選 `pattern` / `entry` | 空格分隔的十六進位位元組；僅 pattern 允許 `??`，entry 必須精確 |
| 候選 `callOffset` | 選用 E8 rel32 指令位置，必須落在 pattern 範圍內 |
| 候選 `values` | 該候選特有的 uint32 佈局資料 |

C++ `ResolveProfileSymbol(signature, core, profile, name)` 使用現有 signature/memory 服務，
檢查唯一候選、選用 E8 rel32 目標與精確入口位元組；失敗回傳空結果和 `error`，不安裝 Hook
成功結果的 `candidate` 借用輸入 profile，使用期間須保持該快照存活
該 helper 還需
`interop-signature` 和 `memory-read` capability
Schema 校驗不等於佈局已適配，插件仍須
校驗語義合約、所需欄位和呼叫協定；不能用編譯期簽章或偏移作為失敗保底

---

## `backlane.runtime-info`

- **ID**：`"backlane.runtime-info"` · **版本** 1 · **capability** `runtime-info`

```c
typedef struct BacklaneRuntimeInfoServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *snapshot)(void* user, BacklaneRuntimeInfoV1* snapshot);
    BacklaneStatusV1 (BACKLANE_CALL *runtime_version_utf8)(void* user, char* destination, size_t* inout_size);
} BacklaneRuntimeInfoServiceV1;
```

`snapshot` 填 `BacklaneRuntimeInfoV1`（版本、PID、TID、uptime、plugin generation）；`runtime_version_utf8` 回傳版本字串（兩段式緩衝）

---

## `backlane.diagnostics`

- **ID**：`"backlane.diagnostics"` · **版本** 1 · **capability** `diagnostics`

註冊自檢、執行自檢、匯出診斷快照

```c
typedef struct BacklaneDiagnosticsServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *register_self_test)(void* user, BacklaneStringViewV1 id,
        BacklaneDiagnosticSelfTestV1 callback, void* callback_user, BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *unregister_self_test)(void* user, BacklaneGenerationHandleV1 handle);
    BacklaneStatusV1 (BACKLANE_CALL *run_self_test)(void* user, BacklaneStringViewV1 id,
        BacklaneMutableByteSpanV1 destination, size_t* inout_size);
    BacklaneStatusV1 (BACKLANE_CALL *snapshot_json)(void* user,
        BacklaneMutableByteSpanV1 destination, size_t* inout_size);
} BacklaneDiagnosticsServiceV1;
```

> [!NOTE]
> 這與[診斷命名管道協定](../user-guide/diagnostics-cli.md)是不同層：此處是插件向宿主註冊自檢，管道協定是外部客戶端向 Runtime 發命令

---

## `backlane.scheduler`

- **ID**：`"backlane.scheduler"` · **版本** 1 · **capability** `scheduler`

```c
typedef struct BacklaneSchedulerServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *schedule)(void* user, uint32_t delay_milliseconds,
        BacklaneTaskCallbackV1 callback, void* callback_user, BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *cancel)(void* user, BacklaneGenerationHandleV1 handle);
} BacklaneSchedulerServiceV1;
```

`schedule` 在 `delay_milliseconds` 後回呼；回傳的 handle 繫結 generation，未開始的任務在 stop / reload 時自動取消，也可用 `cancel` 主動取消

---

## `backlane.commands`

- **ID**：`"backlane.commands"` · **版本** 1 · **capability** `commands`

```c
typedef struct BacklaneCommandsServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *register_command)(void* user, BacklaneStringViewV1 name,
        BacklaneStringViewV1 description, BacklaneCommandCallbackV1 callback,
        void* callback_user, BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *unregister_command)(void* user, BacklaneGenerationHandleV1 handle);
    BacklaneStatusV1 (BACKLANE_CALL *invoke)(void* user, BacklaneStringViewV1 name,
        BacklaneStringViewV1 arguments, BacklaneMutableByteSpanV1 destination, size_t* inout_size);
} BacklaneCommandsServiceV1;
```

註冊具名命令，命令回呼接收 `arguments` 並寫入 `destination`（兩段式緩衝）；`invoke` 呼叫已註冊命令

---

## `backlane.notifications`

- **ID**：`"backlane.notifications"` · **版本** 1 · **capability** `notifications`

```c
typedef struct BacklaneNotificationsServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *post)(void* user, BacklaneNotificationSeverityV1 severity,
        BacklaneStringViewV1 title, BacklaneStringViewV1 body,
        uint32_t timeout_milliseconds, BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *dismiss)(void* user, BacklaneGenerationHandleV1 handle);
} BacklaneNotificationsServiceV1;
```

`post` 發布通知（severity + 標題 + 正文 + 逾時），回傳 handle 可用 `dismiss` 主動關閉
