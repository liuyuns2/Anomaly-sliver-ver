# 外掛開發

本頁帶你用 Backlane SDK 從零寫一個外掛；**完整的介面簽名在 [API 參考](../api-reference/README.md)**；本頁講流程與要點；倉庫 [`examples/`](../../../examples/README.md) 內有三個可直接建置的範例

要新建獨立外掛倉庫，可從 [`examples/`](../../../examples/README.md) 中的 SDK 範例開始，替換外掛 ID、名稱、作者與 capability，並依本文設定 Manifest、本地化資源與建置

## 核心概念

一個外掛是一個**目錄包**：

```text
Backlane\plugins\MyPlugin\
  manifest.json     声明 ID、版本、API 范围、依赖、所需服务与 capability
  plugin.dll        导出 BacklanePluginEntryV1
  assets\           （可选）资源
  locales\          （可选）本地化目录
  profile\          （可选）签名、布局与兼容配置
  dependency.dll    （可选）native 依赖
```

- 載入時整個包會被複製到**不可變的影子世代**，資源與 native 相依項與 DLL 使用同一份快照
- 根層級 DLL 與沒有 Manifest 的目錄**不會被載入**
- 外掛透過匯出 `BacklanePluginEntryV1` 並填寫 `BacklanePluginDescriptorV1` 接入；ABI v1 入口只承擔**生命週期**與 **`query_service`**

## 1. 安裝 SDK

外掛倉庫只需要安裝後的 SDK，不需要 Runtime 原始碼或 import library：

```powershell
cmake --install C:\path\to\backlane-build --prefix C:\BacklaneSDK --component SDK
```

## 2. 最小外掛工程

```cmake
cmake_minimum_required(VERSION 3.22)
project(MyPlugin LANGUAGES CXX)
find_package(BacklaneSDK CONFIG REQUIRED)
backlane_add_plugin(my_plugin
  SOURCES plugin.cpp
  MANIFEST manifest.json
  PACKAGE_NAME MyPlugin)
```

`backlane_add_plugin` 固定輸出 `plugin.dll`，把 Manifest 與同層級的 `locales/`、`assets/`、`profile/`
目錄放進包目錄，
並負責這個包的安裝：預設裝到 `<prefix>/Backlane/plugins/<PACKAGE_NAME>`（`GameRuntime` 元件）；
兩個可選關鍵字會改變安裝行為：`NO_RELEASE` 只建置、不產生安裝規則；`TEST_PLUGIN` 裝進獨立的
`TestPlugins` 元件，並只在 `BACKLANE_BUILD_TEST_PLUGINS=ON` 時建置與安裝；外掛自己的額外資源
（例如 `data\`）仍需在工程裡顯式列出

`profile/compatibility.profile.json` 是所有外掛統一的相容設定路徑，由 CMake 自動複製與安裝；相關功能放在同一個 JSON 檔案，
透過 `symbols` 與 `candidates` 區分符號與相容候選；格式必須符合
[`plugin-profile.schema.json`](../../../schemas/plugin-profile.schema.json)；簽名、入口位元組、呼叫位置、
偏移種子與版本差異寫在 profile 中，不能硬編碼到 C++；程式碼保留呼叫協定、語意合約與必要的佈局校驗

在 manifest 中宣告 `backlane.profile`、`backlane.json` v1 與 `json` capability，啟動時呼叫
`backlane::sdk::LoadProfile(host, "compatibility.profile.json")`；宿主會從當前 DLL generation 的包快照
載入 `profile/` 下的檔案，統一檢查目錄邊界與 schema；外掛不再自行開啟檔案或解析 JSON；
回傳的 C++ `Profile` 是外掛自有的快照，暫時的 JSON 控制代碼已釋放；僅在 Lifecycle/Worker 載入，後續回呼
只讀快照；路徑參數不帶 `profile/` 前綴

```cpp
#include <backlane/sdk/profile.hpp>

const auto loaded = backlane::sdk::LoadProfile(host, "compatibility.profile.json",
    {"my-game", "Game.exe", ".text", "my-plugin-v1"});
if (!loaded) { /* 记录 loaded.error()，停用依赖功能 */ return; }
const auto& profile = loaded.value();
// 检查所需 layout/values 与自身实现匹配，再解析地址和安装 Hook。
const auto symbol = backlane::sdk::ResolveProfileSymbol(signature, core, profile, "query");
if (!symbol) { /* 记录 symbol.error，停用依赖功能 */ return; }
```

公共 resolver 會驗證唯一候選、可選的 E8 相對呼叫與精確入口位元組；多重匹配或入口改變會拒絕結果
`contract` 是語意合約，不是 Build identity

需要快取解析結果時，使用同一個公開標頭檔中的 `ProfileSnapshot`，不需要下載 Backlane 原始碼或參照
`plugins/` 下的檔案；它是外掛 DLL 內的 C++ 輔助類別，仍只透過純 C 服務 ABI 存取宿主：

```cpp
backlane::sdk::ProfileSnapshot compatibility; // 插件 Context 的成员
if (!compatibility.Load(api, "compatibility.profile.json",
        {"my-game", "Game.exe", ".text", "my-plugin-v1"},
        {"owned-entry"}, true, "layout-selector")) return;
const auto offset = compatibility.Value("actor.component", 65536, alignof(void*));
const auto address = compatibility.Address("query");
if (!address) return; // 普通符号可以独立失败，调用方决定依赖功能的降级。
```

`known_entries` 指定從受控物件或虛表取得位址的符號，只會跳過全域掃描；使用前仍需呼叫
`MatchesEntry(core, name, address)`；`batch_signatures=true` 會優先使用 V3 批次掃描，服務不可用或
批次請求失敗時回退 V1；單一簽名衝突仍會被拒絕；最後的 `layout_symbol` 可省略，指定時必須宣告且
唯一解析成功，它的候選 `values` 會覆寫公共 `layout`；SDK 不預設遊戲名、模組或佈局符號名稱

`Load` 成功後才會替換快照；失敗時保留舊快照，但呼叫方必須處理失敗，不能當作新設定成功載入
`Selected`、`Pattern`、`Document` 回傳的是借用資料，其有效期到快照下一次成功載入、賦值或銷毀為止
`Pattern` 在單一候選未解析時仍可回傳學習種子，這不表示位址或佈局可用；初始化完成後回呼只讀快照，
不能與 `Load` 並行；需要分階段校驗的外掛可使用 `ProfileScanCache` 掃描指定符號，之後逐一
`Resolve`；合約校驗、欄位範圍檢查與入口校驗分別共用 `LoadProfile(..., ProfileContract)`、
`Profile::Value` 與 `MatchesProfileEntry`

新增目錄後重新 configure 並建置；設定更新會隨新的包 generation 生效，不寫回 profile
完整欄位與 C ABI 見 [profile 服務](../api-reference/platform-services.md#backlaneprofile)，
單一檔案範例見 [`schemas/plugin-profile.schema.json`](../../../schemas/plugin-profile.schema.json)

原始碼入口：`<backlane/sdk/backlane_sdk.h>`（C）或 `<backlane/sdk/cpp.hpp>`（C++，提供 `Host`、`ServiceRef`、`UiWindow` 等輕量 wrapper）

## 3. 生命週期與入口

一個最小的、只顯示文字的外掛（改編自 [`examples/tick_counter`](../../../examples/tick_counter/plugin.cpp)）：

```cpp
#include "backlane/sdk/cpp.hpp"

namespace {
const BacklaneUiServiceV1* g_ui{};

BacklaneStatusV1 BACKLANE_CALL Load(const BacklaneHostApiV1* host, void** context) {
    const auto ui = backlane::sdk::Host(host).Query<BacklaneUiServiceV1>(
        BACKLANE_UI_SERVICE_V1_ID, BACKLANE_UI_SERVICE_V1_VERSION);
    if (!ui) return {BACKLANE_STATUS_V1_UNAVAILABLE, 0, {}};
    g_ui = ui.get();
    *context = &g_ui;
    return backlane::sdk::Ok();
}
BacklaneStatusV1 BACKLANE_CALL Start(void*) { return backlane::sdk::Ok(); }
BacklaneStatusV1 BACKLANE_CALL Stop(void*, std::uint32_t) { return backlane::sdk::Ok(); }
void BACKLANE_CALL Unload(void*) { g_ui = nullptr; }
void BACKLANE_CALL Draw(void*, const BacklaneUiServiceV1* ui) {
    if (ui == nullptr) ui = g_ui;
    backlane::sdk::UiWindow window(ui, "My Plugin");
    if (!window) return;
    ui->text(ui->user, backlane::sdk::StringView("Hello from a plugin"));
}
}  // namespace

BACKLANE_SDK_EXPORT BacklaneStatusV1 BACKLANE_CALL BacklanePluginEntryV1(
    BacklanePluginDescriptorV1* descriptor) {
    if (descriptor == nullptr || descriptor->struct_size < sizeof(*descriptor))
        return {BACKLANE_STATUS_V1_INVALID_ARGUMENT, 0, {}};
    *descriptor = {
        sizeof(*descriptor), BACKLANE_PLUGIN_API_V1_MAJOR, BACKLANE_PLUGIN_API_V1_MINOR,
        backlane::sdk::StringView("example.my-plugin"),
        backlane::sdk::StringView("My Plugin"),
        backlane::sdk::StringView("Me"), backlane::sdk::StringView("1.0.0"),
        Load, Start, Stop, Unload, /*on_update*/ nullptr, Draw,
        /*on_overlay*/ nullptr};
    return backlane::sdk::Ok();
}
```

生命週期回呼及其執行緒親和性：

| 回呼 | 何時 | 執行緒域 |
| --- | --- | --- |
| `on_load` | 載入後，查詢服務、註冊資源 | Lifecycle |
| `on_start` | 啟用 | Lifecycle |
| `on_update(delta)` | 每 tick 的邏輯更新 | Game |
| `on_draw(ui)` | 每影格繪製 | Render |
| `on_overlay(ui)` | 每個渲染影格繪製持久的覆蓋層，視窗關閉時仍會呼叫 | Render |
| `on_stop(deadline)` | 停止，提交狀態 | Lifecycle |
| `on_unload` | 卸載前清理 | Lifecycle |

Render 回呼必須保持為純繪製路徑；遊戲語意服務查詢、cursor 推進、分頁、名稱解析與統計應在 Game 域 `on_update` 完成，並轉換為外掛自有的不可變展示快照；`on_draw` 與 `on_overlay` 僅在短鎖內複製快照，鎖外呼叫 UI；持續存在的世界標記應使用 `on_overlay`，一般的外掛視窗內容則使用 `on_draw`

完整入口 / 描述符定義見 [生命週期與 Core 服務](../api-reference/lifecycle-and-core.md)

## 4. 查詢服務並優雅降級

服務透過 `query_service` 取得，目前統一使用版本 1；C++ wrapper `Host::Query` 會自動校驗 `struct_size`、`api_major` 與 `service_version`，失敗時回傳空的 `ServiceRef`：

```cpp
const auto config = backlane::sdk::Host(host).Query<BacklaneConfigServiceV1>(
    BACKLANE_CONFIG_SERVICE_V1_ID, BACKLANE_CONFIG_SERVICE_V1_VERSION);
if (!config) { /* 该服务不可用，降级处理 */ }
```

> [!IMPORTANT]
> 外掛必須能處理服務不可用的情況；UI 服務可能還沒就緒；UE5 配接服務也會因為沒有活動中的 Profile，或相關 Feature 校驗失敗而回傳 `UNAVAILABLE`；呼叫前要檢查 `struct_size`，呼叫後要檢查 status

未授權的服務會回傳 `BACKLANE_STATUS_V1_PERMISSION_DENIED`，與尚未發佈時的 `BACKLANE_STATUS_V1_UNAVAILABLE` 區分

## 5. Manifest v2

每個外掛必須有 `manifest.json`；範例：

```json
{
  "schemaVersion": 2,
  "id": "example.my-plugin",
  "name": "My Plugin",
  "description": "Shows current player and session diagnostics.",
  "author": "Me",
  "license": "MIT",
  "version": "1.0.0",
  "entry": "plugin.dll",
  "api": {"major": 1, "minMinor": 0, "maxMinor": 0},
  "games": ["sp"],
  "builds": ["sp-*"],
  "loadPhase": "game-ready",
  "services": [
    {"id": "backlane.ui", "minVersion": 1},
    {"id": "backlane.config", "minVersion": 1}
  ],
  "capabilities": ["ui", "configuration"]
}
```

欄位完整定義見 [Manifest 與 capability](../api-reference/manifest-and-capabilities.md) 與 [`schemas/plugin-manifest.schema.json`](../../../schemas/plugin-manifest.schema.json)

- `id` 是外掛 ID：`<作者>.<外掛名>`，固定兩段小寫的 kebab 標籤；第一段是作者命名空間（寫法隨作者署名，如 `CCYellowStar` 寫作 `ccyellowstar`），第二段是外掛名；不再有第三段，`local` / `builtin` / `plugin` 前綴與反向網域形式會被 manifest 校驗拒絕
- `description` 是管理介面「關於」區域使用的外掛簡介；外掛可透過本地化目錄中的 `plugin.description` 提供翻譯
- `builds` 是 build 相容性宣告，可以寫 `sp-*` 或精確的 fingerprint；目前的正式環境 Runtime 不計算 fingerprint，載入時也不用該欄位攔截外掛，因此不能把它當作執行時的安全檢查
- `license` 是單一 SPDX identifier（公開分發時必填）

### 文字本地化

外掛的使用者可見文案走 [`backlane.localization`](../api-reference/lifecycle-and-core.md#backlanelocalization)（共用 `ui` capability），SDK 提供 C++ 封裝 `backlane::sdk::Localizer`：

```cpp
#include "backlane/sdk/localization.hpp"

backlane::sdk::Localizer localizer;  // 未查询到服务时一律返回英文回退

// on_load 里查询一次：
localizer = backlane::sdk::Localizer(host);

const std::string title = localizer.Text("window.title", "My Plugin");
const std::array arguments{std::string_view(std::to_string(count))};
const std::string status =
    localizer.Format("status.cached", "Cached {0} entries", arguments);
```

文案來源是與 `manifest.json` 同層級的包目錄裡的 `locales/<locale>.json`：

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

- `key` 只允許 `[a-z0-9._-]`、長度 ≤255，訊息不得為空
- 中文訊息裡的 `{0}`..`{7}` 佔位符必須與英文回退**完全一致**，否則宿主會靜默回退英文；字面的大括號寫 `{{` 與 `}}`
- 宿主會用 `window.title` 作為管理介面的顯示名稱、`plugin.description` 作為簡介，缺少時才回退到 manifest 的 `name`/`description`；所以這兩個 manifest 欄位寫英文回退值，中文放進目錄
- `manifest.services` 裡要宣告 `{"id": "backlane.localization", "minVersion": 1}`
- 目前的語言在程序生命週期內固定，切換語言需重新啟動遊戲；因此文案可以在產生它的位置直接取用，不必延後到繪製階段
- 倉庫自帶的校驗指令碼會一次性檢查 key 覆蓋、佔位符遮罩、殘留的中文字面量與 manifest 回退語言：
  `pwsh -NoProfile -File tools/check_plugin_i18n.ps1 -Plugin <插件名>`（省略 `-Plugin` 則檢查全部外掛）

## 6. Capability 與授權

**每個非可選的 required service 都必須宣告對應的 capability**，否則包會在 DLL 映射前被拒絕；宣告未知的 capability，或某個 required service 沒有映射 / 沒有對應的 capability，都會導致包無法載入；`backlane.core` 本身不需要 capability

capability ↔ service 的對應關係見 [Manifest 與 capability · capability 映射](../api-reference/manifest-and-capabilities.md#capability-映射)

原始記憶體存取是**獨立的 grant**：

- `read_memory` 需要 `memory-read`
- `write_memory` 需要 `memory-write`

缺少時對應的呼叫會回傳 `PERMISSION_DENIED`

> [!NOTE]
> capability 機制約束服務可見性與資源歸屬，**不是**同程序 native 程式碼的安全沙箱；新外掛應優先使用已發佈的 UE5 服務，而不是自行讀取遊戲物件的記憶體

## 7. 資源與所有權

`backlane.interop.signature` v1 在允許同步狀態 I/O 的呼叫域中，會自動學習成功命中的指令，並在原簽名
零匹配時嘗試恢復；知識存放在外掛 state 目錄的 `signature-knowledge/signatures.json`，
外掛原有的簽名定義、原始碼、manifest 與 C ABI 都不需要改動；Game/Render 回呼會跳過這條學習與恢復路徑；
外掛應在啟動階段解析簽名
原簽名多重匹配仍會回傳 `CONFLICT`，證據不足或無法唯一恢復仍會回傳 `NOT_FOUND`

原始簽名介面只提供位址，沒有佈局 validator 或欄位更新合約，因此只會對 RIP 相對位址與
相對分支運算元做萬用字元比對，保留物件成員與堆疊位移位元組；原 pattern 已有的萬用字元仍遵循原宣告
學習窗口零匹配時，框架還會嘗試從原 pattern 的完整指令重新推導，不需要手寫備用 pattern
已有 DLL 的編譯期欄位偏移常數不能由簽名恢復取代；窗口外或原簽名未約束的佈局變化也無法
由位址解析介面驗證；直接繞過該服務自行掃描的外掛不會經過這條恢復路徑

需要自動學習欄位偏移的外掛可以選擇 signature v2，並包含 `backlane/sdk/signature.hpp`
manifest 中把該服務的 `minVersion` 設為 `2`；簽名與偏移種子從上述公共 profile 載入；
啟動階段呼叫一次框架 API，後續回呼只讀取本地快照；例如已驗證 `profile` 包含單一候選的 `pause` / `resume`：

```cpp
const BacklaneSignatureFieldV2 fields[]{
    backlane::sdk::FieldSeed("PlayingID", profile.layout.at("PlayingID"), 4),
    backlane::sdk::FieldSeed("Paused", profile.layout.at("Paused")),
};
inline constexpr BacklaneSignatureMemberV2 members[]{
    backlane::sdk::MemberUse(0, 4, BACKLANE_SIGNATURE_MEMBER_READ_V2),
    backlane::sdk::MemberUse(1, 1, BACKLANE_SIGNATURE_MEMBER_WRITE_V2),
};
const BacklaneSignatureWitnessV2 witnesses[]{
    backlane::sdk::Witness("pause", profile.symbol("pause").candidates.front().pattern, members),
    backlane::sdk::Witness("resume", profile.symbol("resume").candidates.front().pattern, members),
};
const backlane::sdk::LayoutSchema schema{
    profile.module, profile.section, fields, witnesses};

// Lifecycle / Worker；signature 是已查询的 BacklaneSignatureServiceV2。
auto resolved = backlane::sdk::ResolveLayout(signature, schema);
if (resolved) {
    const auto& layout = resolved.value();
    const auto pause_address = layout.address("pause");
    const auto paused_offset = layout.offset("Paused");
    // 将地址和偏移保存到插件 Context，后续字段访问使用 paused_offset。
}
// 失败时使用 resolved.error() 报告原因，并停用依赖该组布局的功能。
```

框架會驗證物件來源、存取寬度、對齊、唯一匹配以及多個擷取點的一致性，整組欄位成功後才會發佈與學習
當一個函式被遊戲改寫、原簽名與學習記錄都找不到時，它在結果裡會是位址 0，其餘欄位與位址照常發佈：
給同一個欄位宣告第二個獨立函式（如 `pause` 之外的讀取點），即可讓該欄位在單一函式失效時仍然成立，
需要該位址的 Hook 自己用 `resolve` 再找一次，仍失敗就只跳過那一個 Hook
種子不是失敗時的保底值；完整限制、C ABI 輸出所有權與錯誤碼見
[Interop 與記憶體](../api-reference/interop-and-memory.md#版本-2同時解析位址與欄位布局)
所有由 Platform / Interop / IPC 建立的 handle 都**綁定 plugin generation**：

- Scheduler / IPC 尚未開始的工作會在 stop / reload 時取消
- tracked Patch 會在 release / stop / reload 時恢復原始位元組；可恢復的 Patch 必須使用 `backlane.interop.patch`
- function Hook 的 detour 必須以 `begin_callback` / `end_callback` 包圍；目前的 Hook 只支援 function kind
- 外掛 callback 首次故障後會停止後續呼叫；失敗的 stop 世代會保持隔離

宿主配置的記憶體由宿主 allocator 釋放；公開邊界不會傳遞 C++ STL、例外、`ImGuiContext*`、裸 `UObject*` 或宿主內部物件

## 8. 本地開發循環

```powershell
cmake -S . -B build -DBacklaneSDK_DIR=C:\BacklaneSDK\lib\cmake\BacklaneSDK
cmake --build build --config Debug
backlane-plugin validate build\package\MyPlugin
backlane-plugin pack build\package\MyPlugin --output .\dist
backlane-test-host --plugin .\dist\example.my-plugin --reload 10 --ticks 60
```

`backlane-test-host` 是**沒有遊戲**的離線 fixture：它會載入你的包、跑若干 tick 與 reload，用來驗證生命週期與降級行為；該環境沒有真實的遊戲配接器，UE5 配接服務會保持 `UNAVAILABLE`，但外掛包本身仍應能正常載入與卸載

## 9. 部署與熱重新載入

把通過 TestHost 的包複製到 `Backlane\plugins\<包目录>`；檔案監控（debounce）會：

1. 先校驗新的世代；
2. 停止舊的 Scope；
3. 只重新載入**變更的包及其相依閉包中的下游包**

管理介面的 **Reload all** 可顯式觸發全量重新載入；啟用前會預檢 static / 受支援的 delay-load import、private CRT / system DLL 與同名的已載入模組；動態 `LoadLibrary` 的模組不在預檢範圍，外掛必須自行避免程序級的 DLL 名稱衝突

## 10. 分發

- Manifest 的 `license` 填單一 SPDX identifier；資產或 native dependency 的獨立授權條款隨包提供
- Debug / Release 都必須符合同一份 ABI 契約
- 優先使用語意 snapshot 服務；確實需要原始記憶體時再顯式宣告 `memory-read` / `memory-write`

要讓使用者直接在 **Plugins > 可用** 中安裝，需要把目錄包壓成根目錄結構正確的 ZIP，再發佈 `pluginmaster.json`；欄位、發佈順序與本地 `file://` 測試見[發佈第三方外掛](plugin-distribution.md)

## 範例一覽

| 範例 | 示範 |
| --- | --- |
| [`hello_ui`](../../../examples/hello_ui/plugin.c) | 純 C 的 scoped Window / Font / Texture / Input / Hotkey 與 host-owned UI；資源未就緒時降級繪製 |
| [`tick_counter`](../../../examples/tick_counter/plugin.cpp) | C++ RAII + Game Thread Tick |
| [`reliable_config`](../../../examples/reliable_config/plugin.cpp) | 透過 Config ABI 註冊 JSON Schema、讀取設定，`on_stop` 原子提交 |

## 相關

- [API 參考](../api-reference/README.md) — 完整介面
- [發佈第三方外掛](plugin-distribution.md) — ZIP、外掛列表與發佈流程
- [架構概覽 · ABI 邊界](architecture.md#abi-邊界)
- [貢獻指南](contributing.md)
