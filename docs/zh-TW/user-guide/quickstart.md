# 快速上手

假設你已經按[安裝與更新](installation.md)用**注入模式**接入了遊戲，或者已經在遊戲目錄裡裝好了代理模式；本頁從第一次進入遊戲講起

## 1. 啟動遊戲

注入模式下，遊戲沒開就從 `BacklaneLauncher` 的 **啟動 → 注入模式** 點 **啟動並附加**；遊戲已經在跑就點 **注入到執行中的程序**，不用重啟遊戲；代理模式則像平時一樣啟動遊戲即可；Runtime 進入遊戲程序後會寫入兩份日誌：

- `Backlane\logs\backlane-runtime.log` — Runtime 狀態、PID、具名管道名稱
- `Backlane\backlane-platform.log` — 平台與外掛日誌

如果遊戲啟動後這些日誌出現且記錄了 PID，說明 Runtime 已成功注入

## 2. 呼出管理介面

按 **`Insert`** 鍵呼出 / 摺疊管理介面；它是一個可拖動、可縮放的 ImGui 浮動視窗，首次顯示時置中為 `1040×700`，位置與尺寸儲存在 `Backlane\backlane-imgui.ini`

主管理介面固定為三個主導覽：

| 頁面 | 內容 |
| --- | --- |
| **Plugins** | 管理已安裝外掛，瀏覽和更新第三方外掛，並維護外掛源 |
| **Diagnostics** | 查看 Runtime 狀態；**Developer** 區域中還有服務、Hook、記憶體和 UE5 相容性資訊 |
| **Settings** | 平台與外掛設定（語言、切換鍵等） |

> [!NOTE]
> 主管理視窗沒有關閉按鈕，以免你失去再次開啟平台的入口；`Insert` 會摺疊 / 展開未鎖定的選單，並兜底恢復異常關閉的主視窗；標題欄的鎖按鈕可讓單個視窗保持展開

> [!IMPORTANT]
> 第一次呼出介面時會顯示 **首次使用須知** 卡片；勾選 **我已閱讀並同意以上說明** 再點 **同意並繼續**，外掛功能才會解鎖；點 **暫不使用** 關閉介面，下次呼出繼續提示；同意結果寫進 `Backlane\config\platform-settings.json` 的 `interface.notice_accepted_version`
>
> 正文在 `Backlane\notices\first-run.zh-CN.md`（英文 `first-run.en-US.md`），支援 `#`/`##` 標題、`-` 列表、`**粗體**`、`[文字](链接)` 與 `---`，`{version}` 替換為須知版本號

## 3. 啟用內建外掛

在 **Plugins** 頁可以看到隨執行包安裝的內建外掛；選擇一個外掛即可啟用 / 停用、重新載入或查看其狀態原因

首次安裝時所有外掛均為關閉狀態，不會隨 Runtime 自動載入；請按需逐個啟用；啟用帶有必需相依的外掛時，Runtime 會同時啟用其相依項

- 外掛視窗透過管理介面的 **Open / Hide** 控制；點外掛視窗的 X 關閉後可從這裡重新開啟
- 每個外掛是獨立的目錄包；根級 DLL 與沒有 Manifest 的目錄不會被載入

各內建外掛的作用見[內建外掛](built-in-plugins.md)

> [!TIP]
> 名稱、物件與世界查詢等遊戲適配能力依賴 Profile；如果它們顯示為不可用或降級，請先查看 [UE5 Build Profile](ue5-profiles.md) 中的符號和 Feature 狀態

## 4. 安裝第三方外掛

開啟 **Plugins > 可用**，找到外掛後點擊 **安裝**；安裝完成後，它會出現在 **已安裝** 中，並保持關閉狀態；看過說明和狀態後再手動啟用

外掛有新版本時會出現在 **更新**；要新增或停用外掛源，開啟 **第三方外掛**；詳細步驟和安全提醒見[第三方外掛](third-party-plugins.md)

## 5. 切回遊戲

切回遊戲（隱藏或摺疊介面）後，所有 Backlane 視窗都不再接收滑鼠，選單摺疊也不影響外掛的前景繪製（例如 ESP 覆蓋層仍會渲染）

## 6. （可選）用 CLI 做診斷

Runtime 暴露一個具名管道診斷協定；控制端 `backlane-cli.exe` 可放在任意目錄，透過 PID 連接：

```powershell
.\backlane-cli.exe --pid <PID> status
.\backlane-cli.exe --pid <PID> modules
```

完整命令見[診斷 CLI](diagnostics-cli.md)

## 下一步

- [設定參考](configuration.md) — 修改切換鍵、語言、效能項
- [內建外掛](built-in-plugins.md) — 每個內建外掛做什麼
- [第三方外掛](third-party-plugins.md) — 下載、更新和管理外掛源
- [故障排查與 FAQ](troubleshooting.md) — 介面 / 外掛 / Feature 常見問題
