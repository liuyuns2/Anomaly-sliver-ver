# 從原始碼建置

## 環境需求

- **Windows 10 / 11 x64**
- **Visual Studio 2022** C++ 建置工具（MSVC）
- **Windows SDK**
- **CMake 3.22+**
- **PowerShell 7+（`pwsh`）** — `tools\*.ps1`、測試工具與發布流程需要

## 唯一受支援的建置路徑

> [!IMPORTANT]
> 本機建置統一使用 CMake Preset `windows-vs2022` 設定 + `windows-relwithdebinfo` 建置；CI 為支援 sccache，專門使用 Ninja Multi-Config，保持相同建置樹與產物佈局；**不要**為本機建置新建 `cmake -S/-B`、NMake、Ninja 或按階段命名的建置樹；本機設定以 [`CMakePresets.json`](../../../CMakePresets.json) 為準，CI 設定見 [windows.yml](../../../.github/workflows/windows.yml)

### 一條命令

`build.cmd` 是下面命令序列的薄包裝器，預設只建置 Runtime、Tools 與 SDK 所需的 target，並在建置完成後產生 GameRuntime 安裝樹：

```powershell
.\build.cmd
```

| 參數 | 作用 |
| --- | --- |
| （無參數） | 建置 Runtime、Tools、SDK target，並安裝可直接部署的執行套件 |
| `fixtures` | 額外建置開發夾具（例如 `backlane-platform-preview`） |
| `symbols` | 額外產生 linker PDB 並暫存 Symbols 元件，只用於本機除錯 |
| `testplugins` | 保留測試插件建置與安裝開關，當前未登記遊戲專用測試插件；開發夾具使用 `fixtures` |
| `package` | 額外把 Tools、SDK（開啟 `symbols` 時含 Symbols）安裝到 `.build\windows-vs2022\package`，與發布打包一致 |

參數可以組合，例如 `.\build.cmd fixtures package`；開發夾具與 PDB 都不屬於發布的
三個元件，預設不建置，只有顯式開啟時才會出現在建置樹中

### 手動執行（等價）

```powershell
cmake --preset windows-vs2022
cmake --build --preset windows-relwithdebinfo --parallel
cmake --install .build\windows-vs2022 --config RelWithDebInfo `
  --prefix .build\windows-vs2022\game-package --component GameRuntime
```

可選開關只在需要時於 configure 階段顯式開啟：
`-DBACKLANE_BUILD_TEST_FIXTURES=ON`、
`-DBACKLANE_BUILD_SYMBOLS=ON`、`-DBACKLANE_BUILD_TEST_PLUGINS=ON`（等價於 `build.cmd testplugins`，
且需要額外執行 `--component TestPlugins` 的安裝步驟）

### 產物位置

| 內容 | 路徑 |
| --- | --- |
| 建置出的工具（CLI、驗證工具） | `.build\windows-vs2022\bin\RelWithDebInfo` |
| 可直接部署的乾淨執行套件 | `.build\windows-vs2022\game-package` |
| 發布元件暫存目錄（`build.cmd package`） | `.build\windows-vs2022\package\{runtime,tools,sdk}` |

執行套件結構見[安裝與更新](../user-guide/installation.md)；CLI 與驗證工具保留在 `bin`，不會進入遊戲執行套件

## 預覽介面（無遊戲）

`backlane-platform-preview.exe` 屬於開發夾具，需要先開啟 `BACKLANE_BUILD_TEST_FIXTURES`
（`.\build.cmd fixtures`）；開啟後直接執行它，可以在獨立程序透過與遊戲內相同的 Platform 與
PluginManager 路徑預覽和除錯介面與插件
預覽視窗的原生選單列提供綠色（`#00FF00`）、白色預設與自訂取色，控制項不佔用預覽畫布
「視窗」選單提供「始終置頂」開關，預覽可從工作列和 Win+Tab 切換
預設綠色且不置頂，關閉視窗正常退出時將選擇儲存到 `backlane.ini` 的
`[Preview] BackgroundColor` 和 `AlwaysOnTop`

預覽目錄的插件直接同步 `GameRuntime` 安裝清單，包含插件 DLL、manifest、本地化與資源，
不包含 `NO_RELEASE` 範例或 `TestPlugins` 測試套件；建置預覽 target 時會重新整理這些檔案，並移除
已不在安裝清單中的預覽插件套件；已有的 `backlane.ini`、設定和執行狀態會保留
僅更新預覽時使用：

```powershell
cmake --preset windows-vs2022 -DBACKLANE_BUILD_TEST_FIXTURES=ON
cmake --build --preset windows-relwithdebinfo --target backlane-platform-preview --parallel
```

更新宿主本地化目錄後也要建置預覽，確保 EXE 中的訊息定義與目錄一致；只複製新目錄給舊 EXE
可能因未知 key 校驗失敗而整體回退英文

## 發布打包

正式元件套件由同一建置樹產生：

```powershell
pwsh -NoProfile -File .\tools\package_release.ps1 `
  -BuildDirectory .build\windows-vs2022 `
  -Version 1.0.0 `
  -OutputDirectory .build\release\1.0.0
```

輸出確定性組裝的三個 ZIP 與校驗檔案：

| 元件 ZIP | 內容 |
| --- | --- |
| **Runtime** | 代理、Core、設定、bundled Profile、預設內建插件套件；開發者測試插件套件不屬於發布內容（見 `build.cmd testplugins`） |
| **SDK** | 標頭檔、CMake 套件、五個範例（原始碼 + 獨立 CMake 工程） |
| **Tools** | 六個正式命令列工具 |

以及 `SHA256SUMS.txt`、`release-manifest.json` 與三份 SPDX 2.3 `sbom/*.spdx.json`
tag workflow 發布 Runtime、Tools、SDK 三個 ZIP，並為這三個歸檔產生 GitHub build provenance
attestation；PDB 不屬於發布內容：預設建置不產生 PDB，需要本機除錯時用 `build.cmd symbols`

## 命令列工具

`Tools` 元件包含六個正式工具：

| 工具 | 用途 |
| --- | --- |
| `backlane-cli.exe` | 診斷客戶端（命名管道） |
| `backlane-inspect.exe` | 離線檢查客戶端 |
| `backlane-plugin.exe` | 插件套件校驗與組裝（`validate` / `pack`） |
| `backlane-profile.exe` | Build / Profile 校驗與離線 `fingerprint` |
| `backlane-abi-snapshot.exe` | ABI 基線產生與校驗 |
| `backlane-test-host.exe` | 無遊戲的插件 fixture 宿主 |

`BacklaneLauncher.exe` 隨 Runtime 分發；`backlane-platform-preview.exe` 屬於開發夾具，只在 `build.cmd fixtures` 之後出現在建置目錄中

## 相關

- [架構概覽](architecture.md)
- [貢獻指南](contributing.md)
- [插件開發](plugin-development.md)
