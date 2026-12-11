<div align="center">

<img src="./logo.png" alt="Backlane" width="256" height="256" />

# Backlane 暗巷

**穩定、靈活、開放的《白銀之城》外掛平台**

<a href="https://discord.gg/tfeh8QQ9Vy"><img src="https://img.shields.io/badge/Discord-Join%20the%20community-5865F2?style=for-the-badge&logo=discord&logoColor=white" alt="Join the Backlane Discord" /></a>

<p align="center">
  <strong>繁體中文</strong> · <a href="README.zh-CN.md">简体中文</a> · <a href="README.en.md">English</a>
</p>

<p align="center">
  <a href="docs/user-guide/README.md">使用者文件</a> ·
  <a href="docs/user-guide/third-party-plugins.md">第三方外掛</a> ·
  <a href="docs/developer-guide/README.md">開發者文件</a> ·
  <a href="docs/api-reference/README.md">API 參考</a> ·
  <a href="docs/user-guide/quickstart.md">快速上手</a>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/platform-Windows%20x64-0078D6?logo=windows" alt="Platform" />
  <img src="https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus" alt="C++20" />
  <img src="https://img.shields.io/badge/plugin%20ABI-v1-success" alt="Plugin ABI v1" />
  <a href="LICENSE"><img src="https://img.shields.io/badge/License-AGPL--3.0--only-blue" alt="License" /></a>
</p>

</div>

---

## ⚠️ 免責聲明與風險提示

> [!NOTE]
> Backlane 是**面向研究、診斷與外掛開發**的工具，不得用於作弊行為。
> 記憶體讀寫、hook、patch、實體掃描會修改或讀取其他程序的執行狀態，可能導致遊戲崩潰、資料損毀或帳號封鎖。
> 日誌、崩潰傾印、Profile 資料與診斷包**可能包含敏感資訊**，分享前請審查並去識別化。

> [!CAUTION]
>
> 根據[《白銀之城》公平營運聲明](https://silverpalace.leyuansu.com/zh-cn/newsDetail?id=25)：
>
> 1. 禁止使用第三方輔助工具，或自動掛機、模擬操作、修改資料等軟體。
>
> 2. 禁止利用遊戲漏洞、BUG 取得虛擬物品、貨幣或數值成長收益，發現漏洞請透過官方管道回報。
>
> 3. 禁止製作、散布、販售外掛、作弊軟體，或協助他人實施。
>
> **您應充分了解並自願承擔使用本工具可能帶來的所有風險。**

## 🧾 開源授權

本專案以 [**GNU Affero General Public License v3.0（AGPL-3.0-only）**](LICENSE) 散布，第三方元件及其各自的授權條款見 [`NOTICE`](NOTICE) 與 `third_party/licenses/`。

## ✨ 功能介紹

- 🚀 **安裝與更新**：解壓縮 Runtime，開啟啟動器用注入模式直接附加到遊戲，不往遊戲目錄寫入任何檔案；也保留代理模式，後續版本能在啟動器裡直接更新。
- 🪟 **遊戲內管理介面**：按 `Insert` 開啟中文或英文介面，統一管理外掛的啟用、停用、重新載入與設定。
- 🌐 **第三方外掛下載**：在 **Plugins > 可用** 中瀏覽和安裝社群外掛，在 **更新** 中升級，也可以自行加入可信外掛來源。
- 🔌 **實用內建外掛**：隨包提供 4 個內建外掛，涵蓋系統與影格效能狀態列、DLL 載入、模組傾印與資源金鑰診斷，全部預設關閉、按需啟用。
- 🧩 **開放外掛框架**：提供純 C ABI v1 SDK 和統一 V1 服務，外掛工程無需依賴 Runtime 原始碼或 C++ ABI。
- 🔍 **記憶體分析與開發工具**：支援檢視程序模組、PE 節區和記憶體區域，並提供位元組簽章掃描、離線 TestHost 等開發工具。

### 🔌 內建外掛

執行包內提供 **4 個**內建外掛，全部預設關閉、按需啟用。每個外掛的完整說明見[內建外掛](docs/zh-TW/user-guide/built-in-plugins.md)。

**介面與資訊顯示**

| 外掛 | 作用 |
| --- | --- |
| **狀態列** | 液態玻璃狀態列：影格率、1% Low、時間、CPU/記憶體/GPU 佔用、頻率、溫度與功耗 |

**開發者工具**

| 外掛 | 作用 |
| --- | --- |
| **DLL Loader** | 載入設定的原生 DLL，並隨外掛生命週期釋放載入參照 |
| **Memory Dump** | 匯出遊戲模組的記憶體映像與中繼資料 |
| **AES Keys** | 採集和匯出資源加密金鑰，檢查本地容器的金鑰缺少情況 |

### 🌐 第三方外掛

按 `Insert` 開啟 **Plugins**，就能完成第三方外掛的日常管理：

| 頁面 | 用來做什麼 |
| --- | --- |
| **可用** | 搜尋外掛並下載安裝 |
| **更新** | 檢視已安裝外掛的新版本 |
| **已安裝** | 啟用、停用、重新載入或解除安裝外掛 |
| **第三方外掛** | 加入、停用或移除外掛來源 |

執行包預設不預置外掛來源，設定檔為 `Backlane\plugin-repositories.json`。可以在介面中加入自己信任且支援 `sp` 的 HTTPS 外掛來源。完整步驟見[第三方外掛](docs/zh-TW/user-guide/third-party-plugins.md)。

> [!WARNING]
> 第三方外掛是會在遊戲程序中執行的原生 DLL，不是受限腳本。外掛列表和外掛包目前沒有發布者簽章；Backlane 會檢查下載網址、ZIP 路徑、Manifest、版本、遊戲與 API 是否相符，但這些檢查不能證明外掛本身安全。只安裝你信任的來源和作者提供的外掛。

## 🚀 快速上手

> [!NOTE]
> 一般使用者無需建置原始碼。下載 `Backlane-<版本號>-runtime.zip` 並完整解壓縮，執行其中的 `BacklaneLauncher.exe`，在 **啟動** 頁確認路徑後用 **注入模式** 附加到遊戲即可：這是預設推薦的方式，不會往遊戲目錄寫入任何檔案。

1. 下載並**完整解壓縮** Runtime（不要在壓縮檔裡執行，也不要只拿出 `BacklaneLauncher.exe`），步驟見[安裝與更新](docs/zh-TW/user-guide/installation.md)。
2. 開啟啟動器的 **啟動** 頁，確認上方兩處路徑：**啟動器目錄** 指向官方 `Launcher.exe`，**遊戲目錄** 指向直接包含 `SilverPalaceClient-Win64-Shipping.exe` 的資料夾。路徑不對就點右側按鈕重選。
3. 頁面下方保持預設的 **注入模式**，按遊戲當前狀態選一個按鈕：
   - 遊戲還沒開：點 **啟動並附加**，啟動器會拉起官方啟動器，等待這次新起的 `SilverPalaceClient-Win64-Shipping.exe`，再把 Core 映射進去。
   - 遊戲已經在跑：點 **注入到執行中的程序**，只掛載 Core，不重啟遊戲。
   - 想裝進遊戲目錄、以後從捷徑直接帶上 Backlane：切到 **代理模式** 點 **安裝**。兩種模式互斥，代理已啟用時注入按鈕不可用，需先在代理模式點 **停用**。
4. 按平時的方式進入遊戲，按 `Insert` 開啟管理介面。
5. 用外掛：在 **Plugins > 已安裝** 裡選中內建外掛並啟用；社群外掛在 **Plugins > 可用** 點 **安裝**，回 **已安裝** 啟用；有新版本在 **Plugins > 更新** 升級。


從原始碼建置（開發者）：

```powershell
.\build.cmd
```

`build.cmd` 是唯一受支援建置路徑（CMake Preset `windows-vs2022` + `windows-relwithdebinfo`）的薄包裝器，設定 → 建置後產生可直接部署的執行包。預設只建置 Runtime、Tools 與 SDK，開發夾具和 PDB 用 `build.cmd fixtures|symbols` 按需開啟。詳見[從原始碼建置](docs/zh-TW/developer-guide/building.md)。

## 📚 文件

| 文件集 | 面向 | 內容 |
| --- | --- | --- |
| [📘 使用者文件](docs/zh-TW/user-guide/README.md) | 使用者 | 安裝、內建與第三方外掛、更新、設定和故障排除 |
| [🛠️ 開發者文件](docs/zh-TW/developer-guide/README.md) | 外掛作者與框架貢獻者 | 外掛開發與發布、從原始碼建置、架構和貢獻流程 |
| [📑 API 參考](docs/zh-TW/api-reference/README.md) | 外掛作者 | 完整的純 C ABI v1：生命週期、全部服務表、Manifest 與 capability |

專案級參考：[架構概覽](docs/zh-TW/developer-guide/architecture.md)（模組邊界與依賴方向）與 [`AGENTS.md`](AGENTS.md)（協作約定）。

## ❓ 常見問題

> [!TIP]
> 更多問題見[故障排除與 FAQ](docs/zh-TW/user-guide/troubleshooting.md)。

- **按 `Insert` 沒反應？** 在啟動器 **設定 → 啟動設定** 中按鍵修改主視窗快捷鍵；也可編輯 `backlane.ini` 的 `[Platform] ToggleKey`（Win32 虛擬鍵碼，預設 `45` = `VK_INSERT`）。
- **注入模式點不動？** 代理已啟用時注入按鈕會停用，先到 **啟動 → 代理模式** 點 **停用** 並退出遊戲；**啟動並附加** 只在沒有正在執行的 `SilverPalaceClient-Win64-Shipping.exe` 時可用，遊戲已經在跑就用 **注入到執行中的程序**。
- **「可用」裡沒有外掛？** 到 **Plugins > 第三方外掛** 加入支援 `sp` 的外掛來源，並確認總開關和外掛來源都已啟用，再回到 **可用** 點擊重新整理。詳見[第三方外掛](docs/zh-TW/user-guide/third-party-plugins.md)。
- **第三方外掛安裝失敗？** 常見原因是下載網址不可用、ZIP 結構不對，或外掛 ID、版本、遊戲和 API 與列表不一致。介面會顯示失敗原因，詳細記錄在 `Backlane\backlane-platform.log`。
- **外掛載入失敗？** 確認它是含 `manifest.json` 的目錄包；根層級 DLL 與無 Manifest 的目錄不會被載入。
- **依賴遊戲的功能顯示不可用？** 通常是活動 Profile 中缺少所需簽章，或符號、布局校驗未通過。見 [UE5 Profile](docs/zh-TW/user-guide/ue5-profiles.md)。

## 💻 開發指南

- [從原始碼建置](docs/zh-TW/developer-guide/building.md) — 環境、`build.cmd`、驗證與發布打包
- [架構概覽](docs/zh-TW/developer-guide/architecture.md) — 執行緒域、ServiceGraph、所有權與 ABI 邊界
- [外掛開發](docs/zh-TW/developer-guide/plugin-development.md) — SDK、Manifest、capability、生命週期與熱重載
- [發布第三方外掛](docs/zh-TW/developer-guide/plugin-distribution.md) — 打包 ZIP、設定線上外掛來源 JSON、發布與驗證
- [貢獻指南](docs/zh-TW/developer-guide/contributing.md) — 工作流、提交規範、程式碼邊界與驗證門禁

新建獨立外掛倉庫可從倉庫 [`examples/`](examples/README.md) 中的三個獨立 SDK 範例開始。

## ❤️ 致謝

Backlane 在執行時或分發包中使用了以下開源元件（授權條款全文見 [`NOTICE`](NOTICE) 與 `third_party/licenses/`）：

**Runtime 與介面**

- [Dear ImGui](https://github.com/ocornut/imgui) — 內嵌圖形介面
- [MinHook](https://github.com/TsudaKageyu/minhook)（含 Hacker Disassembler Engine 32/64）— 函式 hook 與指令長度解碼
- [nlohmann/json](https://github.com/nlohmann/json) 與 [JSON schema validator](https://github.com/pboettch/json-schema-validator) — JSON 解析與 Profile / Manifest Schema 校驗
- [BLAKE3](https://github.com/BLAKE3-team/BLAKE3) — Mod 相容容器與 Mod 指紋的內容雜湊
- [miniz](https://github.com/richgel999/miniz) — 外掛包 ZIP 解析
- [Noto Sans CJK](https://github.com/notofonts/noto-cjk) — 中英文 UI 字型

**啟動器**

- [libarchive](https://github.com/libarchive/libarchive)、[XZ Utils liblzma](https://github.com/tukaani-project/xz) 與 [zlib](https://zlib.net/) — Mod 與外掛壓縮檔解壓縮
