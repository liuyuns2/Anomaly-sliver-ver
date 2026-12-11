# 使用者文件

> 🌐 [English](../../en/user-guide/README.md) · [简体中文](../../user-guide/README.md) · 繁體中文

這裡寫的是 Backlane 的日常用法：怎麼安裝、去哪找外掛、怎樣更新，以及出問題時先看什麼；若要從原始碼建置或自己寫外掛，請轉到[開發者文件](../developer-guide/README.md)

## 閱讀順序

1. [安裝與更新](installation.md) — 下載正確的執行包，用啟動器完成首次接入（注入或代理模式）、更新或停用代理
2. [快速上手](quickstart.md) — 第一次啟動、開啟介面並啟用外掛
3. [內建外掛](built-in-plugins.md) — 隨執行包安裝的外掛分別做什麼
4. [第三方外掛](third-party-plugins.md) — 在遊戲內下載、更新、解除安裝外掛，以及管理外掛源
5. [故障排查與 FAQ](troubleshooting.md) — 介面不出現、下載失敗、外掛不載入等常見問題
6. [設定參考](configuration.md) — 修改切換鍵、語言、Profile 目錄和外掛源
7. [主題與背景](theme.md) — 換配色（含奶蛙主題）、貼背景圖和貼紙，以及用網頁編輯器做版面配置
8. [診斷 CLI](diagnostics-cli.md) — 用 `backlane-cli` 查看 Runtime、Profile 和記憶體狀態
9. [UE5 Build Profile](ue5-profiles.md) — 了解依賴遊戲結構的功能為什麼可能暫時不可用
10. [模組](mods.md) — 保留的模組功能參考；當前發布包暫未開放

## 術語速查

| 術語 | 含義 |
| --- | --- |
| **Runtime / Core** | 注入到遊戲程序內的 `Backlane.Core.dll`，承載全部平台能力 |
| **代理** | 根目錄的 `dwmapi.dll`，轉發系統匯出並引導啟動 Core |
| **平台 / Platform** | Runtime 內的宿主 UI 與外掛管理層 |
| **Profile** | 遊戲符號、結構偏移和 Feature 相依的集合 |
| **Feature** | 依賴已驗證符號的能力（如物件查詢、世界快照）；不滿足時按 Feature 降級為不可用 |
| **外掛（plugin）** | 一個目錄包，含 `manifest.json` 與 `plugin.dll`，由 Runtime 載入並可熱重新載入 |
| **外掛源** | 一個 `pluginmaster.json` 位址，提供可下載的第三方外掛列表 |

> 使用前請閱讀根目錄 [README](../../../README.md) 中的免責聲明
