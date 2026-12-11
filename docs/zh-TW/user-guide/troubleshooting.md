# 故障排查與 FAQ

按現象查找；日誌是最重要的排查入口：

- `Backlane\logs\backlane-runtime.log` — Runtime 與管道服務日誌（PID、狀態、管道名）
- `Backlane\logs\backlane-runtime.jsonl` — 結構化日誌，按體積滾動，`backlane-runtime.jsonl.1`…`.3` 是歷史檔案
- `Backlane\backlane-platform.log` — 平台與插件日誌

日誌不需要手動清理：最後寫入超過 3 天的日誌、以及讓所在目錄超出 48 MiB 的最舊日誌會被自動
刪除（Runtime 啟動時執行一次，執行期間每小時再執行一次）；遇到問題要留證據時請盡早把日誌複製
出來，不要指望它們一直留在原處

## 安裝 / 啟動器

### 選擇目錄後仍然不能安裝

- 選擇的是**直接包含 `SilverPalaceClient-Win64-Shipping.exe` 的資料夾**，不是 `Silver Palace` 安裝根目錄
- `BacklaneLauncher.exe`、`dwmapi.dll` 和 `Backlane\Backlane.Core.dll` 必須來自同一個完整解壓縮的 Runtime 套件；只移動啟動器會讓安裝來源不可用
- 更新前先退出遊戲，避免舊檔案仍被程序佔用

### 啟動器顯示「存在衝突」

遊戲目錄裡可能已經有其他工具的 `dwmapi.dll`，或者 `dwmapi.dll` 與 `dwmapi.dll.disabled` 同時存在；啟動器不會替你覆蓋或刪除這些檔案；先確認檔案屬於哪個工具，再決定保留哪一個；Backlane 與 RE-UE4SS 不能共用同名代理

### 「啟動並附加」是灰色的

「啟動 → 注入模式」中的「啟動並附加」只處理啟動器這次新建的遊戲程序：頁面裡已經列出正在執行的 `SilverPalaceClient-Win64-Shipping.exe` 時它不會啟用；這種情況改用 **注入到執行中的程序**；想重新走一次啟動流程，就先退出遊戲

### 「注入到執行中的程序」是灰色的

它需要頁面上確實列出了一個可附加的 `SilverPalaceClient-Win64-Shipping.exe`，並且能解析到 Runtime；先按狀態行旁的重新整理按鈕重新掃描；如果列出來的程序標記為不可附加，通常是權限不同（用系統管理員啟動的遊戲）或不是 x64 程序

### 注入到執行中的程序失敗

失敗資訊裡會帶上 Win32 錯誤碼和具體階段；遊戲不會被重新啟動或結束，可以再試一次，也可以換成 **啟動並附加** 走新建程序的路徑；常見原因是遊戲以更高權限執行（用系統管理員身分執行啟動器），或者遊戲側一直不讓新執行緒/已有執行緒進入可插入狀態

## 介面 / 注入

### 按 `Insert` 沒反應，介面不出現

1. 確認 Runtime 已注入：上述日誌檔案是否產生並記錄了 PID？
2. 確認切換鍵：優先查看 **Backlane Launcher > 啟動設定**；手動設定為 `backlane.ini` 的 `[Platform] ToggleKey`（Win32 虛擬按鍵碼，預設 `45` = `Insert`）
3. 確認平台已啟用：`[Platform]` 中應為 `Enabled=1` 和 `Embedded=1`；`Visible=0` 是正常預設值，只表示啟動時先隱藏介面
4. 確認 `dwmapi.dll` 放在**遊戲主 EXE 所在目錄**，且沒有被重新命名為 `dwmapi.dll.disabled`
5. 檢查是否與 RE-UE4SS 衝突（見下）

### 開啟 DLSS / 影格生成後出現 D3D12 Present 錯誤

內嵌後端將 Streamline 代理裝置、命令佇列轉換為原生 D3D12 介面後再提交自己的命令，
並保留交換鏈自身的緩衝區存取；交換鏈建立時可觀察到的提交佇列優先於全域佇列捕捉，
即時附加到已建立的交換鏈時，優先使用目前 Present 執行緒觀察到的直接佇列，避免後台影格生成
執行緒覆蓋它；巢狀的 `Present` / `Present1` 只繪製一次平台介面

這些處理不代表所有 DLSS / 驅動程式組合都已實測；排查時分別驗證 DLSS 超解析度、影格生成，
以及執行期間切換功能、解析度後的行為；`E_ABORT` 僅表示呈現鏈回傳操作中止，不能單憑它
確定具體失敗元件，請結合 `Backlane\\logs`、`Backlane\\crashes` 和遊戲當機報告

需要暫時繞過內嵌呈現鏈時，可將 `Backlane\\backlane.ini` 的 `[Platform] Embedded` 設為 `0`，
保留 `AttachToProcessWindow=1`，退出遊戲後重新啟動；這會使用獨立視窗疊加後端，
它與交換鏈內嵌模式的輸入、全螢幕覆蓋行為不同

### 日誌沒有產生 / Runtime 沒注入

- 確認使用的是 Backlane 的 `dwmapi.dll`（不是系統的）
- 代理模式下，遊戲必須實際載入 `dwmapi.dll`
- 即時附加：**若遊戲從建立起即限制程序控制代碼，請改用代理安裝**

### 和 RE-UE4SS 衝突

Backlane 的代理與 RE-UE4SS 的引導 DLL **同名**（都是 `dwmapi.dll`），不能共用同一目錄，二者只能存在一個；Backlane 不載入 `UE4SS.dll`

## 第三方插件下載與更新

### 「可用」頁面是空的

- 開啟 **Plugins > 第三方插件**，確認總開關和至少一個插件來源已啟用，並且位址使用 HTTPS
- 按一下「套用」後回到 **可用**，再按右上角重新整理
- 插件來源離線時可能只剩上一次快取的列表；第一次使用且沒有快取時，頁面會保持不可用
- 某個插件沒有出現，也可能是它在 `pluginmaster.json` 中缺少必填欄位，或 ID / SemVer 格式錯誤

### 安裝或更新失敗

- 先看插件列下方的失敗原因，再看 `Backlane\backlane-platform.log`
- `plugin package URL must use HTTPS`：下載位址不是 HTTPS，或插件來源給了無效位址
- `manifest id/version does not match`：插件列表與 ZIP 內的 Manifest 沒有一起更新
- `package has no manifest.json at its root`：ZIP 多套了一層目錄
- `manifest plugin API does not match` / `not published for this game`：插件不支援目前 Runtime 或遊戲
- 提示缺少相依項目時，到 **可用** 中單獨安裝相依插件；安裝器不會自動下載相依項目

完整使用方法見[第三方插件](third-party-plugins.md)

## 插件

### 插件不載入

- 插件必須是**含 `manifest.json` 的目錄包**；根層級 DLL 與沒有 Manifest 的目錄不會被載入
- 查看 Manifest 是否通過 schema 驗證，並確認所需服務和 capability 宣告完整
- 查看 **Plugins** 頁對應插件的**狀態原因**，常見拒絕原因：
  - **unknown capability** — Manifest 宣告了未知 capability
  - **required service missing mapping / capability** — 某個非可選 required service 沒有對應 capability 宣告
  - **DLL 預檢衝突** — 與已載入模組同名，或存在無法隔離的 native 相依衝突

capability 與 service 的對應關係見[插件開發](../developer-guide/plugin-development.md)與 [Manifest 與 capability](../api-reference/manifest-and-capabilities.md)

### 插件載入了，但某些功能不可用 / 灰掉

多半是 [Feature 降級](ue5-profiles.md#feature-降級)：使用中的 Profile 缺少所需宣告，或符號、版面配置、ABI 驗證沒有通過；這時插件仍能載入，只是相關功能保持 `unavailable`

用 CLI 的 `ue` 命令或 **Diagnostics > Developer > UE5 Compatibility** 查看 Feature Matrix

### 重新載入插件後行為異常

- 一個包變化時只會重新載入該包**及相依它的下游包**；如需全量重新載入，用 **Reload all**
- 若某世代 drain 超時被 quarantine，其 DLL 會保持映射到程序退出；這是有意的安全設計（執行已被 unmap 的程式碼更危險）

## CLI / 診斷

### `backlane-cli` 連不上

- 確認 `--pid` 是**遊戲程序**的 PID（見 `backlane-runtime.log`）
- 管道受目前使用者 ACL 限制：CLI 必須以**同一 Windows 使用者**執行
- 一般權限終端機即可連接；遊戲以系統管理員權限執行時，Runtime 會把診斷管道以中完整性標籤發布，不再需要系統管理員終端機
- 報 `pipe connection failed: 5` 且 PID 正確時：先確認 CLI 與管道同屬一個 Windows 使用者，再檢查可執行檔的完整性標籤——帶低完整性標籤的 exe 會以低完整性執行，被中完整性的管道拒絕；可用 `icacls <路径>\backlane-cli.exe /setintegritylevel Medium` 正規化後重試
- 確認 `[Analyzer] PipePrefix` 與預期一致

### 命令回傳 error

回應中的 `error.code` / `error.message` 是穩定的錯誤識別碼；記憶體寫入類命令要求目標位址頁面可寫 / 存在

## 設定

### 改了 `Language` 沒變化

`Language` 修改後需要**重新啟動對應程序**才生效；取值只能是 `auto`、`en-US`、`zh-CN`

### 找不到插件的持久化設定

插件透過 `backlane.config` 儲存的 JSON 設定位於 `Backlane\config\plugins\`；全域啟用狀態位於 `Backlane\config\plugin-enablement.json`

## 當機

- 當機報告器可用時，未處理例外會產生 `MiniDumpNormal` 與旁路 metadata
- 系統傾印函式庫 `DbgHelp` / `DbgCore` 不可用時，只停用當機傾印，Runtime 繼續啟動；
  日誌中的 `crash_reporter.disabled` 會記錄載入錯誤碼

> [!CAUTION]
> 診斷包、當機傾印與 Profile 資料可能含敏感資訊，分享前請審查並去識別化

## 還沒解決？

- 複查[安裝與更新](installation.md)、[第三方插件](third-party-plugins.md)與[設定參考](configuration.md)
- 開發 / 建置相關問題見[開發者文件](../developer-guide/README.md)
