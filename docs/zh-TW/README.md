# Backlane 文件

> 🌐 [English](../en/README.md) · [简体中文](../README.md) · 繁體中文

Backlane 的文件分為三個文件集，依你的角色選擇入口

## 📘 [使用者文件](user-guide/README.md)

面向**使用者**：把 Backlane 部署到遊戲、設定平台、使用內建插件、透過 CLI 做診斷

- [安裝與部署](user-guide/installation.md)
- [快速上手](user-guide/quickstart.md)
- [設定參考](user-guide/configuration.md)
- [內建插件](user-guide/built-in-plugins.md)
- [診斷 CLI](user-guide/diagnostics-cli.md)
- [UE5 Build Profile](user-guide/ue5-profiles.md)
- [故障排查與 FAQ](user-guide/troubleshooting.md)

## 🛠️ [開發者文件](developer-guide/README.md)

面向**貢獻者與插件作者**：從原始碼建置、理解架構、開發插件、參與貢獻

- [從原始碼建置](developer-guide/building.md)
- [架構概覽](developer-guide/architecture.md)
- [插件開發](developer-guide/plugin-development.md)
- [貢獻指南](developer-guide/contributing.md)

## 📑 [API 參考](api-reference/README.md)

面向**插件作者**：完整的純 C ABI v1 契約

- [約定與總覽](api-reference/README.md)
- [生命週期與 Core 服務](api-reference/lifecycle-and-core.md)
- [平台作用域服務](api-reference/platform-services.md)
- [Interop 與記憶體](api-reference/interop-and-memory.md)
- [插件間 IPC](api-reference/ipc.md)
- [UI 服務](api-reference/ui-services.md)
- [UE5 服務](api-reference/ue5-services.md)
- [Manifest 與 capability](api-reference/manifest-and-capabilities.md)

---

> 發布清單這類會經常變化的資訊，以當前程式碼和建置輸出為準；公開 ABI 和資料格式則以 `include/backlane/sdk/` 和 `schemas/` 為準
>
> 英文文件位於 [`docs/en/`](../en/README.md)，與中文文件逐頁對應；改動頁面時請同時更新兩種語言
