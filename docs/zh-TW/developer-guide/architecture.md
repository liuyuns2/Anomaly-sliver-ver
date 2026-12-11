# 架構概覽

本頁給出 Backlane 的架構全景，幫助你在動手前建立心智模型；實作層面的模組歸屬、相依與執行緒邊界速查見 `.agents/architecture.md`

## 設計原則

1. Bootstrap、Runtime、渲染、UE5 整合與插件宿主是彼此獨立的**所有權域**
2. Runtime 核心**與遊戲無關**；建置專用的簽章、偏移與 validator 屬於配接器 Profile
3. 每個長生命週期資源只有**一個所有者**，並參與確定性的、相依反序的關停
4. 公開插件介面是**純 C ABI**；C++ 實作型別不跨越 DLL 邊界
5. 遊戲回呼與渲染回呼有不同的**執行緒親和性**，絕不經由同一條回呼路徑驅動
6. 一次推進一個可測試模組；倉庫只暴露**一個**當前契約，不保留舊 ABI / Manifest / 協定配接層

## 元件模型

```mermaid
flowchart TD
    Game["Silver Palace / SilverPalaceClient-Win64-Shipping.exe"] --> Bootstrap["Bootstrap: dwmapi proxy"]
    Bootstrap --> Runtime["Runtime entry / RuntimeSession"]
    Runtime --> Graph["ServiceGraph"]
    Graph --> Platform["Windows 平台服务"]
    Graph --> Dispatch["Lifecycle / Game / Render / Worker Dispatcher"]
    Graph --> Hook["HookManager"]
    Graph --> Render["D3D12 渲染 / 输入 / UI"]
    Graph --> PluginHost["插件 Catalog 与 Runtime"]
    Graph --> Diagnostics["日志 / 指标 / 管道 / 恢复"]
    Graph --> Repository["Repository index / 网络 worker / 更新事务"]
    Graph --> UE5["UE5 适配器"]
    UE5 --> Profiles["Build Profile 与 validator"]
    PluginHost --> Scope["PluginScope 与资源 ledger"]
    Scope --> SDK["版本化 C 服务表"]
```

## 分層與相依方向

相依沿宣告介面**向下**；Runtime 核心向配接器發布介面，但絕不 include 遊戲配接器標頭檔；跨層回呼經由 Dispatcher 投遞，而非伸手進入另一層的內部所有者

| 層 | 擁有 | 不得相依 |
| --- | --- | --- |
| Bootstrap | 系統 DLL 轉發、runtime 探索、啟動請求 | 設定、掃描、Hook、插件、UI |
| Runtime 核心 | `RuntimeSession`、生命週期狀態、service graph、停止傳播 | UE5 符號、D3D12 細節、插件實作 |
| 平台服務 | 模組、記憶體、檔案、日誌、worker 原語 | 遊戲專用語意、插件策略 |
| 插件宿主 | Catalog、相容性、狀態機、Scope、熱重新載入 | D3D12 後端、固定遊戲位址 |
| Repository / 更新 | 簽章 index、有界 bundle、staging、rollback | 遊戲物件、渲染提交、插件回呼 |
| 渲染 / 輸入 / UI | 交換鏈生命週期、輸入路由、UI 服務 | 插件探索、套件 I/O、遊戲更新排程 |
| UE5 配接器 | 引擎通用查詢、遊戲執行緒錨點、Profile 選擇與 Feature Gate | 遊戲專用欄位、插件管理 |
| 插件 | 插件自有狀態與回呼 | 內部標頭檔、service graph 變更、runtime 單例 |

## 執行緒域

所有公開回呼都標註**唯一親和性**；Dispatch 任務攜帶 owner、generation、取消狀態與 in-flight lease；Runtime 程式碼在持有 service graph、插件 catalog 或 hook manager 鎖時，**不得**呼叫插件程式碼

| 域 | 主要工作 | 禁止工作 |
| --- | --- | --- |
| Bootstrap | 在 loader lock 之外解析並啟動 runtime | 長迴圈與插件回呼 |
| Lifecycle | 服務 / 插件狀態轉換、reload 提交、停止 | 直接存取遊戲物件或渲染提交 |
| Game | UE5 tick 與 world 事件 | 套件掃描與同步檔案 I/O |
| Render | D3D12 提交、UI 繪製、紋理上傳 | DLL 載入、插件探索、遊戲更新 |
| Worker | 雜湊、掃描、解析、壓縮、背景運算 | 僅在 game/render 執行緒有效的指標 |
| Diagnostics | 解析請求與擷取快照 | 直接 game/render 變更（應改用 dispatch） |

## 所有權與生命週期

`RuntimeSession` 是程序級所有者，擁有 service graph 與 stop source；服務按相依順序啟動、按相依反序停止；即使後續服務啟動失敗，已成功啟動的服務也必須被停止

Core 在 `BacklaneStart` 內、啟動任何服務或 Hook 前取得按 PID 命名的核心物件佔有權，阻止不同映像各自建立 Runtime
同一 Core 的 session 可以停止後再啟動；佔有權跨 session 保留，因為程序級簽章與快取 Hook 仍由該映像持有
另一個 Core 回傳 `ERROR_ALREADY_INITIALIZED`，啟動器按「已附加」處理且不結束遊戲；啟動日誌記錄 Core 映像位址和引導類型，便於區分重複入口

外部映射入口另外持有按目標 PID 命名的短期佔有權，涵蓋「檢查已有映像 → 映射 → 啟動」的整個呼叫，
避免兩個啟動器或注入器同時通過檢查；啟動逾時後保留映像時，也保留附加標記，防止再次映射仍可能執行的 Core
`backlane-runtime.log` 的 `attach` 記錄包含呼叫者路徑、PID/TID、目標 PID、映像位址和結果；
它用於區分同一啟動器的重複呼叫、多個啟動器以及其他外部附加入口，不能僅憑兩個 Runtime 日誌認定使用者重複點擊

啟動器關閉時，Controller 的停止請求必須傳到遊戲捕獲與 loader 等待；捕獲在該工作執行緒上執行，
不能另建一個立即 join、卻沒有連接呼叫者停止請求的執行緒，否則視窗消失後舊任務仍會捕獲下一次啟動的遊戲
取消在開始映射前生效；已經執行的遠端引導必須完成並回傳結果，不能因視窗關閉而釋放其仍在使用的映像

每個插件 generation 取得一個宿主建立的 `PluginScope`，它記錄該插件的每一項宿主資源（訂閱、任務、Hook、命令、UI 回呼、紋理、Patch、IPC 端點）；解除安裝流程：

1. 停止新回呼並取消排隊任務；
2. 以相依安全的順序回收資源；
3. 等待仍持有當前 generation lease 的回呼；
4. 呼叫插件 `stop` / `unload`；
5. 僅當 ledger 與 in-flight 計數均為空時才解除安裝 DLL

若 drain 逾時，該 generation 被 **quarantine**，其 DLL 保持映射——執行已被 unmap 的插件程式碼，比保留一個被隔離的模組更危險

## ABI 邊界

已安裝 SDK 使用定寬整數欄位、C 相容結構、函式表、string view 與 opaque handle；它**排除** STL 容器、C++ 例外、RTTI 物件、內部類別與所有權模糊的記憶體

插件 ABI 保留一個很小的生命週期核心，並透過 `query_service` 取得彼此獨立版本化的服務表；消費者在讀取一張表前先校驗 `struct_size` 與 `service_version`；跨插件呼叫使用 `backlane.ipc`，其資源繫結到插件 ID 與 generation；細節見 [API 參考](../api-reference/README.md)

## 原始碼佈局

```text
src/bootstrap/dwmapi/   极薄代理入口、导出转发与 Runtime 引导
src/runtime/            RuntimeSession、ServiceGraph 与线程域 Dispatcher
src/services/           结构化日志、可靠存储等 game-agnostic 服务
src/platform/windows/   模块、内存、Pattern 与配置实现
src/diagnostics/        管道、命令分析、CrashReporter 与恢复
src/hook/               Owner-scoped HookManager 与 MinHook backend
src/render/dx12/        Discovery、Bridge、Renderer 与 Input 生命周期
src/ui/                 宿主 UI 服务、管理界面与 Win32 平台宿主
src/plugin/             Catalog、依赖、Scope、Runtime、Shadow 与热重载
src/repository/         Index、签名、bundle、网络 worker 与原子更新事务
src/game/ue5/           Build Profile、Symbol Resolver 与 UE5 Adapter
```

## 執行時目錄邊界

```text
Game\Binaries\Win64\
  dwmapi.dll                     入口与系统导出跳板
  Backlane\
    Backlane.Core.dll             分析、内存 API、D3D12 ImGui、插件宿主
    backlane.ini                  平台、Profile 目录与开发覆盖配置
    plugin-repositories.json     第三方插件频道与逐频道启用状态
    repository.json              Profile 更新源与 trust root
    profiles\                    UE5 Profile
    profiles-local\              最高优先级本地 Profile 覆盖
    state\profiles\managed\      Repository 发布的签名 Profile
    state\repository\            插件频道列表与签名 Index cache
    .backlane-plugin-transactions\ 插件安装的 staging / rollback 临时状态
    state\update-rollback\       插件与 Profile 的上一可用 generation
    config\plugin-enablement.json    全局插件启用默认值与逐插件 override
    config\plugins\              backlane.config 管理的插件 JSON 设置
    plugins\                     独立插件包、资源与进程隔离缓存
    logs\backlane-runtime.log     Runtime 与管道服务日志
    backlane-platform.log         平台与插件日志
    backlane-imgui.ini            浮动窗口布局
```

日誌目錄不會無限增長：`logs\backlane-runtime.jsonl` 按體積滾動（8 MiB 一輪，保留 3 個歷史
檔案），`StructuredLogger` 在啟動時以及每小時的維護週期裡還會按 `PruneLogFiles` 的策略刪除
舊日誌——先刪最後寫入時間超過 3 天的檔案，再從最舊的開始刪到目錄內 `.log` / `.jsonl` 總量
不超過 48 MiB；當前正在寫入的 jsonl 永遠不參與刪除；新增的日誌檔案只要用這兩個副檔名，就會被
自動納入清理範圍；其他檔案不會被觸碰

## 架構檢查

- 一次乾淨的 `configure → build → install` 是整合門禁
- ABI Snapshot 凍結 Windows x64 佈局與回呼類型
- 新服務顯式宣告相依與執行緒親和性
- 新的遊戲位址需要 Build Profile 與 validator
- 新的插件可見資源需要 Scope-ledger 登記與拆除
- Present / Draw 路徑不得掃描套件、載入 DLL 或驅動遊戲更新

## 設計決策

上文的[設計原則](#設計原則)與各層邊界即是本專案的核心架構決策：單一所有權、遊戲無關的 Runtime 核心、純 C ABI、執行緒域分離、單一當前契約；新增服務、遊戲位址或插件可見資源時，須遵守對應的[架構檢查](#架構檢查)
