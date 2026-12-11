# 安裝與更新

一般使用者不用編譯原始碼，下載 Runtime 壓縮檔、完整解壓縮後執行啟動器即可；接入方式推薦 **啟動 → 注入模式**（啟動器裡預設選中的那一項）：它把 Core 直接映射進 `SilverPalaceClient-Win64-Shipping.exe`，不往遊戲目錄寫任何檔案；**代理模式** 適合想讓遊戲目錄自帶 Backlane、以後從捷徑啟動就生效的場景

> [!CAUTION]
> Backlane 會進入遊戲程序並讀取或修改執行狀態，使用前請先閱讀根目錄 [README](../../../README.md) 中的免責聲明

## 下載哪一個壓縮檔

發行頁通常會同時提供幾個壓縮檔，日常使用只需要：

```text
Backlane-<版本号>-runtime.zip
```

`sdk.zip` 給外掛開發者使用，`tools.zip` 是命令列工具，都不能取代 Runtime

把 Runtime ZIP **完整解壓縮**到一個普通資料夾，不要直接在壓縮檔裡執行，也不要只拿出 `BacklaneLauncher.exe`；啟動器安裝時還要讀取同層的 `dwmapi.dll` 和 `Backlane\` 目錄

解壓縮後的主要檔案如下：

```text
BacklaneLauncher.exe          安装、注入与更新
dwmapi.dll                   游戏启动时使用的代理入口
Backlane\
  Backlane.Core.dll           Runtime 主程序
  backlane.ini
  repository.json
  plugin-repositories.json
  assets\
  locales\
  profiles\
  plugins\                   随包提供的内建插件包
```

從原始碼建置時，等價的目錄位於 `.build\windows-vs2022\game-package`，詳細步驟見[從原始碼建置](../developer-guide/building.md)

## 推薦：注入模式接入

注入模式把 Core 直接映射進 `SilverPalaceClient-Win64-Shipping.exe`，不往遊戲目錄寫 `dwmapi.dll` 或 `Backlane\`，因此也不會和遊戲目錄裡已有的檔案混在一起

1. 關閉仍在執行的 `BacklaneLauncher.exe`（更新舊版本時尤其要關）
2. 執行剛解壓縮出來的 `BacklaneLauncher.exe`，彈出 UAC 提示時允許即可
3. 開啟頂部的 **啟動** 頁面，確認 **啟動器目錄** 指向官方 `Launcher.exe`；自動找不到時按右側的按鈕重選
4. 確認 **遊戲目錄** 指向**直接包含 `SilverPalaceClient-Win64-Shipping.exe` 的資料夾**，不要選遊戲安裝根目錄；路徑不對同樣按右側的按鈕重選
5. 頁面下方保持預設的 **注入模式**，依遊戲目前狀態選一個按鈕：
   - 遊戲還沒啟動：按 **啟動並附加**，啟動器會拉起官方啟動器，等待這次新起的 `SilverPalaceClient-Win64-Shipping.exe` 並映射 Core
   - 遊戲已經在執行：按 **注入到執行中的程序**，只映射 Core，不重新啟動遊戲
6. 按平時的方式啟動遊戲，進入後按 `Insert` 呼出 Backlane 介面

兩個按鈕互補：頁面裡已經列出了正在執行的 `SilverPalaceClient-Win64-Shipping.exe` 時「啟動並附加」不可用（它會另起一個程序），此時用「注入到執行中的程序」；反過來，沒有正在執行的遊戲時「注入到執行中的程序」不可用

遊戲目錄通常是：

```text
Silver Palace\SilverPalace\Binaries\Win64\
```

`BacklaneLauncher.exe` 不需要複製到遊戲目錄，遊戲啟動也不相依於解壓縮出來的原始資料夾；可以保留它以後更新，也可以在需要時重新解壓縮新版 Runtime

## 代理模式安裝（可選）

想讓遊戲目錄自帶 Backlane、以後從捷徑啟動遊戲就自動生效時，用代理模式；代價是遊戲目錄裡會多出 `dwmapi.dll` 與 `Backlane\`，也不能和別的同名代理（例如 RE-UE4SS）共存

1. 先退出遊戲和啟動器
2. 開啟 **啟動** 頁面，在分段控制項裡切到 **代理模式**
3. 狀態顯示「未安裝」後按一下 **安裝**，等狀態變成「已啟用」再關閉啟動器
4. 像平時一樣啟動遊戲，進入後按 `Insert` 呼出介面

安裝完成後，遊戲目錄裡至少會有：

```text
Win64\
  SilverPalaceClient-Win64-Shipping.exe
  dwmapi.dll
  Backlane\
    Backlane.Core.dll
```

成功啟動後會產生兩份日誌：

- `Backlane\logs\backlane-runtime.log`：Core 是否啟動、遊戲 PID 和診斷管道資訊
- `Backlane\backlane-platform.log`：介面、外掛和平台服務日誌

`Backlane\logs\` 下的結構化日誌會依體積滾動，舊的日誌檔案也會被自動刪除（最後寫入超過 3 天，
或讓目錄超出 48 MiB），所以不需要手動清理；順帶一提：需要保留的日誌請及時複製走

如果按 `Insert` 沒反應，先看這兩個檔案有沒有產生，再依[故障排查](troubleshooting.md)繼續檢查

## 自動檢查更新

啟動器會自己去 GitHub 看有沒有新版，不需要手動找 ZIP：

1. 開啟 `BacklaneLauncher.exe`，它會讀取本倉庫在 GitHub 上的最新 release，並與目前建置的版本比較；第一次成功後，啟動器會記住是哪個加速入口回應的（記在 `BacklaneLauncher.json` 的 `update.endpoint`），下次啟動直接問它，不會先卡在連不上的位址上
2. 有新版本時，啟動器會彈出一個視窗：上面是目前版本，中間是這個版本的**更新說明**，下面左邊是 **跳過此版本**、右邊是 **更新到 x.y.z**
3. 只有按了 **更新到 x.y.z** 才會開始：下載該版本的 `Backlane-<版本号>-runtime.zip`（視窗裡有進度列：已下載/總量、百分比、耗時，旁邊還有 **取消**），解壓縮後覆蓋這個解壓縮目錄，然後自動重新啟動到新版本；按 **跳過此版本** 就不再為這**一個**版本彈出視窗（記在 `BacklaneLauncher.json` 裡，重新啟動後也不再問），需要時仍然可以在 **設定 → 更新** 裡更新；取消下載不算失敗，版本還在，可以再來一次

已經跳過或關掉彈出視窗後，模式列（啟動 / 模組 / 設定 那一行）會顯示「發現新版本 x.y.z」，按它重新開啟同一個視窗

**設定 → 更新** 裡隨時可以手動按 **檢查更新**；如果 GitHub 回傳限流（HTTP 403），頁面會直接說明，並給出前往發行頁的入口

### 鏡像與驗證

**檢查更新**（讀取 release 資訊）先直連 GitHub，失敗或限流時依序換 gh-proxy 鏡像重試：

```text
https://v4.gh-proxy.org/<原始地址>
https://gh-proxy.org/<原始地址>
https://v6.gh-proxy.org/<原始地址>
https://cdn.gh-proxy.org/<原始地址>
https://axisnow.gh-proxy.org/<原始地址>
```

**安裝包本身不走鏡像**：只從 release 自己公布的 `github.com` 位址下載，下載完先驗證檔案大小和 **SHA-256**（GitHub 的 asset digest），通過才解壓縮；驗證值會寫進 `Backlane\logs\launcher-update.log`

自動更新只接受本倉庫對應版本的 Runtime 套件；缺少檔案大小或有效 SHA-256 的套件不能自動安裝，可從發行頁手動下載

中國網路硬碟下載網址暫未設定；後續設定發行來源後，可下載 Runtime ZIP 並依[更新版本](#更新版本)的步驟手動解壓縮

更新只取代新版套件裡的檔案，你寫的東西會保留：

- `BacklaneLauncher.json`（啟動器自己的設定）；
- `Backlane\backlane.ini`、`repository.json`、`plugin-repositories.json`；
- `Backlane\config\`、`state\`、`logs\`、`crashes\`

舊版本會先被改名成 `BacklaneLauncher.exe.old-<编号>`；新程序等待舊程序儲存設定並退出後，再讀取設定和清理舊檔案

不想讓它自己連網，就把 **自動檢查更新** 關掉

> [!NOTE]
> 更新只作用於目前這個解壓縮目錄，已經裝到遊戲目錄裡的 `dwmapi.dll` 和 `Backlane\` 不會跟著換，需要在 **啟動 → 代理模式** 再按一次 **更新**

## 更新版本

更新時不要把新 ZIP 直接覆蓋到舊的解壓縮目錄裡；把新版 Runtime 完整解壓縮到一個新資料夾，然後：

1. 退出遊戲
2. 執行新版 `BacklaneLauncher.exe`，確認它選中了正確的 `SilverPalaceClient-Win64-Shipping.exe` 所在目錄
3. 狀態顯示「可更新」後，按一下 **更新**

啟動器會比較新舊 `Backlane.Core.dll` 的 SHA-256，Core 不同時才會顯示「可更新」；更新過程中會保留：

- `backlane.ini`、倉庫設定和 `config\` 下的使用者設定；
- `state\`、`logs\`、`crashes\` 中的執行資料；
- 自己新增的外掛和其他不屬於新版執行套件的檔案；
- 代理的啟用或停用狀態

新版自帶的 Core、Profile 和內建外掛會換成新套件裡的版本；也就是說，自己修改過的內建檔案可能會被更新覆蓋，需要長期保留的變動應放在自訂外掛或本機設定中

> [!NOTE]
> 安裝和更新使用暫存目錄與備份目錄完成切換，操作失敗時，啟動器會盡量復原原本的安裝，不需要先手動刪除舊版

## 暫時停用代理

在 **啟動 → 代理模式** 頁面按一下 **停用**，啟動器會把：

```text
dwmapi.dll
```

改名為：

```text
dwmapi.dll.disabled
```

需要復原時按一下 **啟用**，這個操作只影響**下一次**啟動，不會把已經進入目前遊戲程序的 Runtime 卸除；建議先退出遊戲再切換

## 解除安裝

退出遊戲，在 **啟動 → 代理模式** 按一下 **解除安裝**，核對彈出視窗中的目錄與刪除範圍後確認；這會刪除遊戲目錄中的 `dwmapi.dll`（或 `dwmapi.dll.disabled`）和整個 `Backlane\` 目錄，包括設定、外掛與執行資料；只想暫時停用時使用 **停用**

## 不用啟動器，手動複製

乾淨安裝也可以手動完成：退出遊戲，把 Runtime 套件裡的 `dwmapi.dll` 和整個 `Backlane\` 目錄複製到 `SilverPalaceClient-Win64-Shipping.exe` 旁邊即可

如果目標目錄已經有 `dwmapi.dll`，先確認它屬於誰；Backlane 不會和另一個同名代理共用這個位置，也不應該直接覆蓋來歷不明的檔案；已有安裝的更新建議交給啟動器處理，這樣使用者設定和自訂外掛不會被普通檔案覆蓋誤傷

## 注入模式細節

注入模式不會把 `dwmapi.dll` 或 `Backlane\` 複製到遊戲目錄，它把目前 Runtime 套件中的 Core 手動映射進 `SilverPalaceClient-Win64-Shipping.exe`，兩種時機都可以：

- **啟動並附加**：由啟動器啟動官方 `Launcher.exe`，等待這次新建的 `SilverPalaceClient-Win64-Shipping.exe`，然後映射 Core
- **注入到執行中的程序**：遊戲已經在跑（自己從捷徑啟動的、或者啟動器上次沒接管的）也可以補掛；啟動器只映射 Core，不重新啟動遊戲，失敗時遊戲保持原樣繼續執行

注意兩點：

- 保持整個 Runtime 套件結構不變，注入時讀的就是這個解壓縮目錄裡的 Core 與 Profile
- 注入和代理互斥，代理已啟用時兩個注入按鈕都會停用，需要先在 **啟動 → 代理模式** 按 **停用**

補掛一個已經執行的遊戲時，進入程序的方式由啟動器自己依序嘗試：先重新導向停在系統呼叫裡的執行緒（不改遊戲程式碼、也不新建執行緒），再退回到新建執行緒；兩條路都不建立設定檔、也不改遊戲目錄，因此遊戲下次正常啟動不受影響

如果遊戲從建立開始就限制程序控制代碼，注入會失敗，這種情況請改用 **代理模式** 安裝

## 衝突與解除安裝

Backlane 與 RE-UE4SS 都使用遊戲目錄下的 `dwmapi.dll`，兩者不能同時放在這裡；啟動器遇到不認識的 `dwmapi.dll` 時會顯示「存在衝突」，並且不會覆蓋它；如果 `dwmapi.dll` 和 `dwmapi.dll.disabled` 同時存在，也會按衝突處理

推薦使用 **啟動 → 代理模式 → 解除安裝**，在確認彈出視窗中確認後即可刪除遊戲目錄中的代理與整個 `Backlane\`；發生衝突或需要手動移除時：

1. 退出遊戲和啟動器
2. 刪除遊戲目錄中的 Backlane 代理：`dwmapi.dll` 或 `dwmapi.dll.disabled`；只刪除確認由 Backlane 安裝的那一個，不要誤刪其他工具的同名檔案
3. 刪除遊戲目錄中的 `Backlane\`；需要保留設定或自訂外掛時，先備份對應檔案
4. 如需一併清除啟動器記住的路徑，刪除解壓縮目錄裡的 `BacklaneLauncher.json`

## 下一步

- [快速上手](quickstart.md)：第一次啟動與呼出介面
- [第三方外掛](third-party-plugins.md)：在遊戲內下載、更新和解除安裝外掛
- [設定參考](configuration.md)：調整切換鍵、語言和 Profile 目錄
- [UE5 Build Profile](ue5-profiles.md)：了解相依於遊戲結構的功能為什麼可能不可用
