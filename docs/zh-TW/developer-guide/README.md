# 開發者文件

> 🌐 [English](../../en/developer-guide/README.md) · [简体中文](../../developer-guide/README.md) · 繁體中文

本文件集面向**貢獻者與插件作者**；如果你只是想使用 Backlane，請看[使用者文件](../user-guide/README.md)

## 閱讀順序

1. [從原始碼建置](building.md) — 環境需求、唯一受支援的建置路徑、驗證與發布打包
2. [架構概覽](architecture.md) — 設計原則、元件模型、執行緒域、所有權與 ABI 邊界
3. [插件開發](plugin-development.md) — 用 SDK 從零寫一個插件：Manifest、capability、生命週期、熱重新載入、打包
4. [發布第三方插件](plugin-distribution.md) — 製作下載 ZIP、設定線上插件來源 JSON、發布與驗證
5. [貢獻指南](contributing.md) — 工作流程、提交規範、不可突破的程式碼邊界與驗證門禁

寫插件時的介面細節見 [API 參考](../api-reference/README.md)

## 權威來源

文件描述穩定的介面與流程；以下易變事實以倉庫內的來源為準：

| 主題 | 權威來源 |
| --- | --- |
| 模組邊界與相依方向 | [架構概覽](architecture.md) · `.agents/architecture.md` |
| 協作約定、交付流程、程式碼邊界 | [`AGENTS.md`](../../../AGENTS.md) |
| 建置設定 | [`CMakePresets.json`](../../../CMakePresets.json) |
| 命令與權限規則 | `.agents/tooling.md` |
| 公開 ABI | `include/backlane/sdk/` |
| Schema | `schemas/` |

## 快速導航

| 你要做… | 首先閱讀 |
| --- | --- |
| 建置並部署 | [從原始碼建置](building.md) |
| 理解模組邊界 | [架構概覽](architecture.md) |
| 寫一個插件 | [插件開發](plugin-development.md)、[`examples/`](../../../examples/README.md) |
| 把插件放進「可用」頁面 | [發布第三方插件](plugin-distribution.md) |
| 查介面簽章 | [API 參考](../api-reference/README.md)、`include/backlane/sdk/` |
| 提交改動 | [貢獻指南](contributing.md)、[`AGENTS.md`](../../../AGENTS.md) |
