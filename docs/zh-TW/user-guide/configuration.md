# 設定參考

Backlane 的平台設定位於 `Backlane\backlane.ini`
簽章與結構偏移**不在** INI 中——它們屬於 [UE5 Build Profile](ue5-profiles.md)；`backlane.ini` 只選擇遊戲、Profile 目錄與平台行為

## backlane.ini 全部欄位

```ini
[Analyzer]
PipePrefix=Backlane
MaxScanResults=1024

[Platform]
Enabled=1
Visible=0
Embedded=1
AttachToProcessWindow=1
ToggleKey=45
HideAllKey=46
Language=auto
PluginDirectory=plugins

[Performance]
UpdateSlowMilliseconds=2
DrawSlowMilliseconds=4
PlayerSnapshotTickInterval=1
EntitySnapshotTickInterval=1
ActorSnapshotTickInterval=60

[Profiles]
Game=sp
Directory=profiles
LocalDirectory=profiles-local
ManagedDirectory=state/profiles/managed
```

### [Analyzer]

| 欄位 | 說明 |
| --- | --- |
| `PipePrefix` | 具名管道名稱前綴，供診斷協定使用 |
| `MaxScanResults` | 單次簽章掃描回傳的最大命中數量 |

### [Platform]

| 欄位 | 說明 |
| --- | --- |
| `Enabled` | 是否啟用平台（UI 與外掛宿主） |
| `Visible` | 啟動時介面是否可見，預設 `0`；按 `Insert` 手動呼出 |
| `Embedded` | `1` 啟用 D3D12 交換鏈內嵌模式（遊戲內介面） |
| `AttachToProcessWindow` | 僅在關閉內嵌模式、使用 Win32 回退後端時生效；獨立示範程式一律使用普通視窗 |
| `ToggleKey` | 呼出 / 摺疊介面的 Win32 虛擬鍵碼，預設 `45` 即 `VK_INSERT`；建議直接在 **Backlane Launcher > 啟動設定** 中按鍵修改 |
| `HideAllKey` | 隱藏 / 恢復全部 Backlane 視窗和疊加內容，包含鎖定視窗與 ESP，預設 `46` 即 `Delete`；可在啟動器設定中修改，不能與 `ToggleKey` 相同 |
| `Language` | UI 語言，見下文 |
| `PluginDirectory` | 外掛目錄（相對於 `Backlane\`），預設 `plugins` |

### [Performance]

| 欄位 | 說明 |
| --- | --- |
| `UpdateSlowMilliseconds` | 判定外掛 `on_update` 回呼為「慢」的閾值（毫秒） |
| `DrawSlowMilliseconds` | 判定外掛 `on_draw` 回呼為「慢」的閾值（毫秒） |
| `PlayerSnapshotTickInterval` | 玩家快照的取樣間隔（tick） |
| `EntitySnapshotTickInterval` | 實體快照的取樣間隔（tick） |
| `ActorSnapshotTickInterval` | 全關卡 actor 快照的重掃間隔（tick，預設 60），調大減少掃描開銷，調小讓銷毀/新生成的 actor 更快反映到快照 |

### [Profiles]

| 欄位 | 說明 |
| --- | --- |
| `Game` | 目前遊戲識別碼（如 `sp`） |
| `Directory` | 執行包自帶的 Profile 目錄 |
| `LocalDirectory` | 最高優先級的本機 Profile 覆蓋目錄 |
| `ManagedDirectory` | 更新來源下發的 Profile 目錄 |

Runtime 的選擇順序是：本機覆蓋 > 更新來源下發 > 執行包自帶
詳見 [UE5 Build Profile](ue5-profiles.md)

## 語言

`Language` 允許三種取值：

- `auto` — 程序啟動時按 Windows 使用者語言選擇
- `en-US` — 英文
- `zh-CN` — 簡體中文

> [!NOTE]
> 修改 `Language` 後需要**重新啟動對應程序**才能生效

## 切換鍵

`ToggleKey` 使用 Win32 虛擬鍵碼，常見值：

啟動器會顯示目前快速鍵並捕獲下一次按鍵，儲存到執行時設定；手動編輯 `backlane.ini` 仍然相容，重新啟動 Runtime 後生效

| 鍵 | 十進位碼 |
| --- | --- |
| `Insert`（預設） | `45` |
| `Home` | `36` |
| `End` | `35` |
| `F1` | `112` |

完整鍵碼見微軟的 [Virtual-Key Codes](https://learn.microsoft.com/windows/win32/inputdev/virtual-key-codes) 文件

## 介面佈局

遊戲內主介面是可拖曳、可縮放的 ImGui 浮動視窗，位置與尺寸儲存在 `Backlane\backlane-imgui.ini`：

- 首次顯示時置中為 `1040×700`
- 主管理視窗不提供關閉按鈕，舊版本留下的關閉狀態會在啟動時自動修復
- `Insert` 摺疊 / 展開未鎖定選單；標題列鎖按鈕可讓單個視窗保持展開
- `Delete` 獨立隱藏 / 恢復全部介面，不改變選單展開狀態；全隱藏時按 `Insert` 只改變選單狀態，按 `Delete` 恢復後顯示最新狀態，兩鍵同時按下時分別切換各自的狀態，手動設定成相同按鍵時，優先執行選單切換

### 主題與背景圖

介面配色在 **設定 > 介面 > 配色** 裡選（內建包括奶蛙 / Naiwa，**預設就是奶蛙**），背景圖片和貼紙則寫在 `Backlane\config\themes\`（`layout.json` 通用，`<配色名>.json` 專屬）；該目錄出廠只帶 Naiwa 預設（`naiwa.json` 及其貼紙），其餘佈局在你首次修改背景或貼紙時才生成，兩者同時作用於遊戲內主介面和啟動器

完整欄位、三種背景填充方式和網頁貼紙編輯器的用法見[主題與背景](theme.md)

## 第三方外掛（plugin-repositories.json）

日常新增、下載、更新和解除安裝外掛的步驟見[第三方外掛](third-party-plugins.md)
這裡僅說明設定檔格式

`Backlane\plugin-repositories.json` 儲存 **Plugins > 第三方外掛** 中的外掛來源位址
執行包預設不預置外掛來源；新增的位址以 JSON 為準
外掛來源和下載位址預設必須使用 HTTPS
`file://` 只供本機測試，需要明確設定 `"allowInsecureSources": true`

```json
{
  "schemaVersion": 1,
  "enabled": true,
  "allowInsecureSources": false,
  "repositories": [
    {
      "url": "https://example.com/pluginmaster.json",
      "enabled": true
    }
  ]
}
```

在介面中套用外掛來源後會立即重新整理，不需要重新啟動 Runtime
如果網路重新整理失敗，介面仍會顯示上一次成功取得的清單
安裝時會重新下載外掛包，並檢查 ZIP 路徑、Manifest ID、版本、遊戲、Plugin API 和入口 DLL

從外掛來源安裝的外掛可以在操作選單中解除安裝
解除安裝只刪除外掛包，`Backlane\config\plugins\` 中的設定會保留

## 簽章更新來源（repository.json）

`Backlane\repository.json` 是 Runtime 使用的 Profile 簽章更新來源
目前執行包預設關閉該功能（`"enabled": false`），也沒有預置更新位址和信任密鑰：

```json
{
  "schemaVersion": 1,
  "enabled": false,
  "allowFileSources": false,
  "withdrawalPolicy": "block-new",
  "freshness": {
    "maximumClockSkewSeconds": 300,
    "maximumIndexAgeSeconds": 86400,
    "maximumOfflineAgeSeconds": 604800,
    "downgradePolicy": "reject"
  },
  "sources": [],
  "trustKeys": []
}
```

要啟用它，必須同時設定 `sources` 和 `trustKeys`
一般使用者不需要修改這個檔案

## 外部宿主 DLL（`config\hosts.json`）

有些宿主必須在遊戲建立圖形裝置之前裝好 hook，因此 Runtime 在 Core 初始化最前面留了一個載入點，
與外掛系統無關
只有一個設定檔：

`Backlane\config\hosts.json`

```json
{
  "schemaVersion": 1,
  "hosts": [
    "D:\\Hosts\\example-host.dll",
    "%LOCALAPPDATA%\\ExampleHost\\host.dll",
    { "path": "..\\Example\\plugin-host.dll", "enabled": false }
  ]
}
```

- `schemaVersion`：只接受 `1`，省略時按 1 處理
- `hosts`：按陣列順序載入
每項是路徑字串，或 `{ "path": ..., "enabled": false }`（停用但保留路徑）
- 路徑：`%ENV%` 展開；相對路徑按 `Backlane\` 解析；同一路徑（不分大小寫）只載入一次
- 檔案不存在、`hosts` 為空、或全部停用：一次屬性查詢後回傳，不解析 JSON、不寫日誌

**生效範圍**：只對程序啟動引導生效（經 `dwmapi.dll` 代理啟動）
執行中注入（`backlane-inject --pid`）
一律跳過——那時裝置與交換鏈已建好，裝 hook 已經沒有意義

**載入方式**：`LoadLibraryExW(..., LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS)`，
宿主自己的目錄優先參與相依解析；載入成功後立即 PIN（`GET_MODULE_HANDLE_EX_FLAG_PIN`），程序內不再解除安裝
單個宿主失敗不影響其它條目，也不影響 Runtime 啟動

**日誌**（`Backlane\logs\backlane-runtime.log`，或 `backlane-runtime.jsonl` 的 `event_id`）：

| 事件 | 含義 |
|---|---|
| `hosts.payload.loaded` | 載入成功（`pinned=true`） |
| `hosts.payload.skipped` | 非程序啟動引導，跳過載入 |
| `hosts.payload.missing` / `hosts.payload.failed` | 檔案不存在 / `LoadLibrary` 失敗 |
| `hosts.config.invalid` | JSON 不合法或結構不符 |
| `hosts.config.legacy_ignored` | 舊的 `hosts.txt` 存在但已不再讀取 |

宿主保留自己的檔名，不要填代理名（`dxgi.dll`、`dwmapi.dll` 之類）——那是別的工具的入口，會互相衝突

## 相關

- [UE5 Build Profile](ue5-profiles.md) — 簽章與結構偏移
- [外掛的持久化設定](../developer-guide/plugin-development.md) — 外掛自身的 JSON 設定存放在 `Backlane\config\plugins\`
