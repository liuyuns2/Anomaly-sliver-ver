# 貢獻指南

歡迎貢獻；本頁概括工作流程與不可突破的邊界；**協作約定的權威來源是倉庫根目錄的 [`AGENTS.md`](../../../AGENTS.md)**；提交改動前請通讀它

## 交付流程

1. 開始前執行 `git status --short --branch`，保留與當前任務無關的已修改和未追蹤檔案
2. 編輯前確定功能所屬**模組與公開邊界**；以最小改動完成需求，不夾帶無關重構或格式化
3. 行為變化必須在**所屬層**補充或更新驗證；先執行最窄的相關驗證，再按影響擴大範圍
4. 完成前執行 `git diff --check`，檢查暫存差異，並說明實際執行的驗證或未執行原因
5. 每一項原始碼 / 建置 / CI / Profile / Schema / 執行時行為 / 工具指令碼變更，都要有對應的**原子 Git commit**；純文件改動也應提交，除非明確要求不提交

## 提交規範

採用 **Conventional Commit** 風格：

```text
fix(plugin): drain callbacks before unload
build(cmake): unify the local preset entry point
docs(sdk): document the config schema migration flow
```

- 只暫存明確檔案，**禁止 `git add -A`**
- 不改寫他人的提交，不用 `reset --hard` 或強制 checkout 隱藏工作
- 一個提交只能包含當前任務的檔案；無法建立預期提交時，必須明確說明阻塞原因

## 不可突破的程式碼邊界

以下規則來自 [`AGENTS.md`](../../../AGENTS.md)，是架構完整性的底線：

- `src/bootstrap/dwmapi/` 必須在 **Loader Lock 外**工作：僅轉發系統匯出並非同步啟動 Core，不放入設定、Hook、UI、掃描或插件載入
- `src/runtime/` 負責 Session 狀態、停止傳播、服務生命週期與 Dispatcher 所有權；部分啟動失敗時，已啟動服務也必須按相依**反序**停止
- `src/platform/`、`src/services/`、`src/diagnostics/` 保持**遊戲無關**，不相依遊戲專用佈局
- `src/game/ue5/` 負責已驗證的通用 UE 符號、作用中 Profile 選擇與 Feature Gate；新偏移 / 簽章必須有 **Profile、validator 與降級行為**，不能硬編碼在插件或 UI 中
- `src/plugin/` 負責 Catalog、套件、generation、Scope、熱重新載入與故障隔離；每個插件可見資源都要記錄在 `PluginScope`，回呼不越出 generation lease
- `src/render/dx12/` 與 `src/ui/` 的 Render 回呼**不得**掃描套件、載入 DLL、等待生命週期任務或做同步 I/O
- `include/backlane/sdk/` 是公開 DLL 邊界：僅純 C ABI、定寬型別、opaque handle、清晰所有權與 version / `struct_size` 檢查；不得暴露 STL、例外、RTTI、裸 UE 物件、`ImGuiContext*` 或內部標頭檔

完整的模組、執行緒與變更影響圖見[架構概覽](architecture.md)與 `.agents/architecture.md`

## 建置與驗證

主倉庫統一使用 `windows-vs2022` 設定預設與 `windows-relwithdebinfo` 建置預設；`build.cmd` 只是 CI 同一命令序列的便捷包裝；**禁止**新建臨時 NMake / Ninja / `build/` 或按階段命名的主建置樹；命令見[從原始碼建置](building.md)

## 即時目標與資料安全

> [!CAUTION]
> 即時程序工具只用於明確的診斷任務，不能作為日常驗證；`backlane-cli` 的 `write` / `patch` / `protect` / `alloc` / `free` 會修改其他程序，必須得到明確授權，且目標**只能是自有測試程序**；Profile 重掃和實體掃描即使以讀取為主，也需要明確請求與作用中 Profile 上下文

日誌、dump、Profile 資料與診斷套件都可能含敏感資訊，分享前必須審查並去識別化

## 文件

- 使用者可見的行為變化應同步更新[使用者文件](../user-guide/README.md)
- 公開介面變化應同步更新 [API 參考](../api-reference/README.md)
- 文件描述穩定介面與流程；易變數字（fingerprint、發布清單）留在程式碼與建置輸出中，不寫進文件以免漂移
