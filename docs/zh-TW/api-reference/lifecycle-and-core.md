# 生命週期與 Core 服務

對應標頭檔：`plugin.h`、`services/core.h`、`services/plugin_state.h`、`services/localization.h`
通用約定見 [API 參考總覽](README.md)

## 外掛進入點

外掛 DLL 匯出一個名為 `BacklanePluginEntryV1`（= `BACKLANE_PLUGIN_V1_ENTRY_NAME`）的函式，宿主呼叫它來填寫描述元：

```c
typedef BacklaneStatusV1 (BACKLANE_CALL *BacklanePluginEntryV1Fn)(
    BacklanePluginDescriptorV1* descriptor);
```

進入點應先檢驗 `descriptor->struct_size` 至少涵蓋基礎欄位與 `on_draw`，再填入這些欄位
V1 尾端新增欄位只能在宿主提供的 `struct_size` 涵蓋對應位置時寫入，以保持舊宿主相容

### `BacklanePluginDescriptorV1`

```c
typedef struct BacklanePluginDescriptorV1 {
    uint32_t struct_size; uint16_t api_major; uint16_t api_minor;
    BacklaneStringViewV1 id; BacklaneStringViewV1 name;
    BacklaneStringViewV1 author; BacklaneStringViewV1 version;
    BacklaneStatusV1 (BACKLANE_CALL *on_load)(const BacklaneHostApiV1* host, void** plugin_context);
    BacklaneStatusV1 (BACKLANE_CALL *on_start)(void* plugin_context);
    BacklaneStatusV1 (BACKLANE_CALL *on_stop)(void* plugin_context, uint32_t deadline_milliseconds);
    void (BACKLANE_CALL *on_unload)(void* plugin_context);
    void (BACKLANE_CALL *on_update)(void* plugin_context, double delta_seconds);
    void (BACKLANE_CALL *on_draw)(void* plugin_context, const BacklaneUiServiceV1* ui);
    void (BACKLANE_CALL *on_overlay)(void* plugin_context, const BacklaneUiServiceV1* ui);
} BacklanePluginDescriptorV1;
```

| 欄位 | 說明 |
| --- | --- |
| `api_major` / `api_minor` | 填 `BACKLANE_PLUGIN_API_V1_MAJOR` / `_MINOR` |
| `id` / `name` / `author` / `version` | 外掛中繼資料（與 Manifest 一致） |
| `on_load` | 查詢服務、註冊資源；透過 `plugin_context` 回傳自有上下文指標 |
| `on_start` | 啟用 |
| `on_stop` | 在 `deadline_milliseconds` 內停止並提交狀態 |
| `on_unload` | 卸載前清理 |
| `on_update` | 每個 tick 的邏輯更新（Game 域）；可為 `NULL` |
| `on_draw` | 每影格繪製（Render 域）；可為 `NULL` |
| `on_overlay` | 每個渲染影格都會呼叫（Render 域），不受外掛視窗是否開啟影響；只用於 `draw_screen_primitives` 等持久世界覆蓋層，可為 `NULL` |

停用或熱重新載入時，宿主先凍結一般回呼來源並等待已在執行的回呼結束，再呼叫 `on_stop`
外掛在 `on_stop` 中仍可釋放自己註冊的 hook 與其他 scoped 資源；宿主隨後回收剩餘資源作為保底
若保底回收仍無法安全 drain，外掛 generation 會進入 quarantine，而不會直接卸載其 DLL

`on_overlay` 是 V1 描述元尾端的選用欄位
宿主只有在 `struct_size` 涵蓋該欄位且回呼非空時才會呼叫；外掛需要相容舊宿主時可保留 `on_draw` 中的降級繪製路徑

回呼的執行緒域見[外掛開發 · 生命週期](../developer-guide/plugin-development.md#3-生命週期與入口)

### `BacklaneHostApiV1`

`on_load` 收到宿主 API：

```c
typedef struct BacklaneHostApiV1 {
    uint32_t struct_size; uint16_t api_major; uint16_t api_minor; void* host_context;
    BacklaneAllocatorV1 allocator;
    BacklaneStatusV1 (BACKLANE_CALL *query_service)(void* host_context,
        BacklaneStringViewV1 service_id, uint32_t minimum_version, const void** service);
} BacklaneHostApiV1;
```

`query_service` 是取得一切服務表的唯一入口
用 C++ wrapper `backlane::sdk::Host(host).Query<T>(id, version)` 更安全

---

## `backlane.core`

- **ID**：`BACKLANE_CORE_SERVICE_V1_ID` = `"backlane.core"`
- **版本**：`BACKLANE_CORE_SERVICE_V1_VERSION` = 1
- **capability**：無需（但 `read_memory` / `write_memory` 分別需要 `memory-read` / `memory-write` grant）

```c
typedef struct BacklaneCoreServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    void (BACKLANE_CALL *log)(void* user, uint32_t level, BacklaneStringViewV1 message);
    BacklaneStatusV1 (BACKLANE_CALL *read_memory)(void* user, uintptr_t address, BacklaneMutableByteSpanV1 destination);
    BacklaneStatusV1 (BACKLANE_CALL *write_memory)(void* user, uintptr_t address, BacklaneByteSpanV1 source);
    BacklaneStatusV1 (BACKLANE_CALL *plugin_directory)(void* user, char* destination, size_t* inout_size);
} BacklaneCoreServiceV1;
```

| 函式 | 說明 |
| --- | --- |
| `log(level, message)` | 寫日誌，`level` 見下表 |
| `read_memory(address, destination)` | 讀取程序記憶體到 `destination`；需要 `memory-read`，否則 `PERMISSION_DENIED` |
| `write_memory(address, source)` | 寫入程序記憶體；需要 `memory-write`，否則 `PERMISSION_DENIED` |
| `plugin_directory(destination, inout_size)` | 取得本外掛套件目錄（兩段式緩衝協定） |

日誌層級 `BacklaneCoreLogLevelV1`：`TRACE=0`、`INFO=1`、`WARNING=2`、`ERROR=3`

> [!NOTE]

---

## `backlane.plugin-state`

- **ID**：`"backlane.plugin-state"` · **版本** 1 · **capability** `configuration`

```c
typedef struct BacklanePluginStateServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *directory)(void* user, char* destination, size_t* inout_size);
} BacklanePluginStateServiceV1;
```

`directory` 回傳外掛私有狀態目錄（兩段式緩衝協定）
持久化的結構化設定建議用 [`backlane.config`](platform-services.md#backlaneconfig)

---

## `backlane.localization`

- **ID**：`"backlane.localization"` · **版本** 1 · **capability** `ui`

```c
typedef struct BacklaneLocalizationServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *locale)(void* user, char* destination, size_t* inout_size);
    BacklaneStatusV1 (BACKLANE_CALL *translate)(void* user,
        BacklaneStringViewV1 key, BacklaneStringViewV1 english_fallback,
        const BacklaneStringViewV1* arguments, size_t argument_count,
        char* destination, size_t* inout_size);
} BacklaneLocalizationServiceV1;
```

| 函式 | 說明 |
| --- | --- |
| `locale(destination, inout_size)` | 目前 locale（如 `zh-CN`），兩段式緩衝協定 |
| `translate(key, english_fallback, arguments, argument_count, destination, inout_size)` | 依 `key` 翻譯，缺少時用 `english_fallback`；`arguments` 是位置參數陣列（≤8），`destination = NULL` 時依兩段式緩衝協定只回報所需位元組數（含結尾 NUL），status 為 `OK` 或 `BUFFER_TOO_SMALL` |

> [!NOTE]
> `backlane.localization` 與 `backlane.ui` 共用 `ui` capability

### 文案目錄

外掛用它自己的套件目錄裡的 `locales/<locale>.json` 提供翻譯（與 `manifest.json` 同層，檔名即 locale 名）：

```json
{
  "schemaVersion": 1,
  "locale": "zh-CN",
  "messages": {
    "window.title": "我的插件",
    "plugin.description": "展示当前玩家与会话诊断。",
    "status.cached": "已缓存 {0} 条"
  }
}
```

| 約束 | 說明 |
| --- | --- |
| `schemaVersion` | 必須是 `1` |
| `locale` | 必須與請求的 locale 名一致 |
| key | 只允許 `[a-z0-9._-]`，長度 ≤255 |
| 訊息 | 非空字串 |
| 佔位符 | 只允許 `{0}`..`{7}`，字面花括號寫 `{{` / `}}`；**中文條目的佔位符集合必須與英文回退完全一致**，否則該條靜默回退英文 |
| 體積 | 檔案 ≤1 MiB，條目 ≤4096 |

**目錄是整體生效的**：只要有一條不合規（key 非法、訊息為空、花括號未跳脫、佔位符寫法錯誤等），整個目錄會被判為無效，該外掛的每一次 `translate` 都退回英文，日誌裡只留一條 `plugin localization fallback`
新增條目後要整體校驗，不要指望單條容錯

宿主另外從同一個目錄讀兩個固定 key 用於管理介面：`window.title` 作顯示名、`plugin.description` 作簡介，缺少時才回退到 manifest 的 `name` / `description`
因此這兩個 manifest 欄位應寫英文回退值，中文放進目錄

目前語言在程序生命週期內固定，切換語言需重新啟動遊戲程序，所以文案可以在產生它的位置直接解析，不必延後到繪製

C++ 側直接用 SDK 的 `backlane::sdk::Localizer`（`include/backlane/sdk/localization.hpp`），它封裝 `Text` / `Format` / `Label` 與超長訊息的兩段式重試；`Locale()` 從同一個已儲存的服務表讀取目前語言，可用於網頁的 `lang` 和日期／數字格式
用法見 [外掛開發 · 文本本地化](../developer-guide/plugin-development.md#文字本地化)


## `backlane.mods`（v1）

標頭檔：`backlane/sdk/services/mods.h`，capability：`mods`
由目前程序的 Pak Runtime 發布
所有服務表與列結構都帶 `struct_size`，呼叫前檢查所需尾欄位
服務受外掛 generation lease 約束

| 方法 | 執行緒 | 語義 |
| --- | --- | --- |
| `compatibility_mode` | 任意 | 程序實際啟動模式，0 熱載入、1 相容；檔案中的模式修改不改變此值 |
| `enumerate` | Lifecycle / Worker | 同步遍歷目錄索引分析結果及共享開關，回呼回傳 0 停止遍歷 |
| `set_enabled` | Lifecycle / Worker | 儲存開關；啟用時關閉資源重疊或相同車型模型替換項，成功僅表示選擇已儲存 |
| `assets` | Lifecycle / Worker | 遍歷完整索引中的 `/game/...` 套件路徑，去掉副檔名；任一容器不可讀時回傳不可用 |
| `synchronize` | Worker | 套用儲存的選擇並核對掛載集合；不執行 UObject 清理，仍保留原版指令碼或選擇暫存時回傳 CONFLICT，不能回報為完整套用 |
| `prepare_world_reload` | Worker | V1 尾端擴展；凍結一次完整選擇，固定來源檔案，並同步遍歷 Mod 套件及遊戲/補丁的反向相依閉包，回傳交易 handle；visitor 回傳 0 則取消 |
| `commit_world_reload` | Game | 只能在指定舊世界結束 Actor、退役舊套件名後呼叫；卸載舊容器及原版回退套件，依準備好的讀取順序掛載原始 Mod，不執行文案/設定/目錄 I/O |
| `finish_world_reload` | 任意 | 釋放未使用或已提交的交易；宿主同樣在外掛 Scope 撤銷時釋放，不能跨外掛或 generation 使用 handle |

讀取這三個尾欄位前檢查 `struct_size >= offsetof(BacklaneModsServiceV1, finish_world_reload) + sizeof(service.finish_world_reload)`
準備階段不會把 Mod 的藍圖、結構體或列舉替換成遊戲版本；掛載成功也不證明舊 UObject 已回收
呼叫方必須在新世界就緒後核對舊套件與匯出物件的 serial handle，並單獨回報仍駐留的資源
提交後，本程序後續開關、目錄或檔案變化只暫存，下一次完整世界重新載入才生效，避免恢復原版回退套件或在活動世界混用指令碼佈局
準備階段在 Worker 儲存完整啟動選擇及已驗證的預設值轉換，供下一個遊戲程序的啟動引導在熱載入模式套用，不修改載入模式
涉及 GameInstance/程序級系統或舊資源仍被持有時最多要求重新啟動遊戲，不得回退到相容模式，也不得回報為完整套用
純 pak 的套件路徑由目錄索引提供，再查找對應的遊戲 IoStore 套件與反向相依；相依解析失敗時保留原掛載，並儲存下次啟動的完整選擇

`BacklaneModEntryV1` 包含 `enabled`、`disabled_files`、`index_complete`、相對選擇 key、名稱、
以逗號和空格分隔的車型資源識別字以及原始分析錯誤
字串視圖僅在回呼內有效；宿主不保留回呼，呼叫者不得跨 C ABI 拋出例外
非 OK 時丟棄本次部分列舉
已標記 `.disabled` 的檔案須先在 Launcher 恢復
相對選擇 key 是容器相對 `~mods` 的路徑：目錄型模組以 `/` 結尾，鬆散容器使用 `.pak` 檔名
目錄型 key 可以是多層（`角色A/ModB/`），因為只聚集模組的資料夾是分類而不是模組本身；
寫在分類資料夾上的 key（`角色A/`）按前綴覆蓋它下面的全部模組，因此分類整理移動目錄後必須同時遷移 key
尾欄位 `resource_groups` 是從資源目錄辨識出的分組識別字，以逗號和空格分隔；讀取前檢查
`struct_size >= offsetof(BacklaneModEntryV1, resource_groups) + sizeof(entry.resource_groups)`，舊宿主沒有該欄位時可使用 `vehicles` 顯示
每個識別字是兩層：`Player_051/female` 表示 `Player_051` 分組內的 `female` 皮膚，`Vehicle_037`、`Pendant_07`
以及以 `/` 開頭的內容目錄（如 `/game/wwiseaudio`）表示整個分組、沒有皮膚
只有內容目錄以 `/` 開頭，因此第一個字元之後出現的 `/` 一定是分組與皮膚的分界；宿主不解析不合規識別字時按整組處理

尾欄位 `parent_folder` 是模組所在資料夾相對 `~mods` 的路徑，使用 `/` 分隔並保留目錄名大小寫
根目錄項回傳空字串
讀取前檢查 `struct_size >= offsetof(BacklaneModEntryV1, parent_folder) + sizeof(entry.parent_folder)`
舊宿主可從選擇 key 取父路徑，路徑大小寫以 key 為準
該欄位只用於分類，不改變資源衝突判斷；覆蓋多個皮膚的 mod 列出全部皮膚，而不是列出皮膚組合；
非載具分組不能用於車輛清理
相容模式拒絕 `set_enabled` 與 `synchronize`
完整資源索引僅描述覆蓋路徑，不代表已載入物件或所有相依關係

## `backlane.game-lifecycle`

版本 1 提供 Scope 擁有的 `register_stop_cleanup` 與 `unregister_stop_cleanup`，在 Stop/Unload 前恢復遊戲狀態
應在 Load/Start 註冊；回呼 user 必須存活到註銷成功或 Unload，遊戲狀態只能在 Game 域存取

宿主先凍結並排空一般回呼，再持有生命週期 lease，依註冊反序在 Game Dispatcher 執行清理
清理不得執行檔案或網路 I/O；失敗或逾時會隔離該 generation，保留其上下文與 DLL 直到程序結束
Dispatcher 逾時後，已進入的回呼仍可能繼續收尾
