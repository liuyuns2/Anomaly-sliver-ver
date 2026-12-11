# 診斷 CLI

Runtime 在遊戲程序內開了一個本機具名管道，只允許目前 Windows 使用者存取
`backlane-cli.exe` 透過遊戲程序 PID 連接這個管道，把命令原樣發給 Runtime，再將回傳的 JSON 寫到標準輸出

## 基本用法

```powershell
.\backlane-cli.exe --help
.\backlane-cli.exe --pid <PID> status
.\backlane-cli.exe --pid <PID> modules
.\backlane-cli.exe --pid <PID> sections .
.\backlane-cli.exe --pid <PID> scan . .text "48 8B ?? ?? ?? ?? ?? 48 85 C0"
```

約定：

- `.` 表示**遊戲主模組**
- CLI 直接傳送文字命令，每次回傳一行 UTF-8 JSON；判據是 JSON 裡的 `ok` 欄位
- 參數以單個空格拼接後傳送，因此 `scan . .text 48 8B ?? 48 85 C0` 既可以整體引號傳入，也可以拆成多個參數
參數不得含換行，整個請求不超過 64 KiB
- `snapshot [filename]` 會把結果寫到 `Backlane` 目錄；檔名中的目錄部分會被丟棄
- PID 記錄在 `Backlane\logs\backlane-runtime.log`
- `backlane-cli.exe` 目前固定連接 `\\.\pipe\LOCAL\Backlane-<PID>`
如果你修改了 `[Analyzer] PipePrefix`，這個 CLI 將無法直接連接
- 一般權限終端機即可連接：Runtime 以中完整性標籤發布診斷管道，無需管理員權限

## 說明與退出碼

`--help`、`-h`、`/?` 與 `help` 都會把完整語法寫到標準輸出並以 `0` 退出；參數不合法時說明寫到標準錯誤，標準輸出保持為空

| 退出碼 | 含義 |
| --- | --- |
| `0` | Runtime 已應答；結果好壞由 JSON 的 `ok` 欄位決定 |
| `2` | 用戶端用法錯誤：`--pid` 缺失或非法、參數無法編碼、請求超過 64 KiB |
| `3` | 連接失敗：`2` 表示該 PID 沒有管道，`5` 表示拒絕存取，`231` 表示所有管道執行個體都在忙 |
| `4` | 管道讀取模式設定失敗，或請求寫入失敗 |
| `5` | 回應讀取失敗，或標準輸出寫入失敗 |

連接失敗時會額外列印管道名與針對性提示（PID 不對、權限或完整性級別不符）

## 命令參考

參數格式：

- `<address>`：`0x` 前綴十六進位或十進位，例如 `0x147e40ba0`；大小與偏移使用同一個解析器，`0x10` 與 `16` 等價
- `<section>`：PE 節區名，例如 `.text`
- `<pattern>`：十六進位位元組；`??` 為整位元組萬用字元，`4?` 固定高半位元組，`?F` 固定低半位元組
- `<hex bytes>`：空格分隔的十六進位位元組，例如 `90 90` 或 `E9 1B 00 00 00`，最多 4096 位元組
- `<protection>`：`r`、`rw`、`x`、`rx`、`rwx`，或數字形式的 `PAGE_*` 值

### 狀態與列舉（唯讀）

| 命令 | 結果 |
| --- | --- |
| `ping` | 服務 PID |
| `status` | PID、Runtime 根目錄、平台模式與 Runtime 診斷摘要 |
| `modules` | 已載入模組、路徑、基址、映像大小 |
| `sections <module\|.>` | PE 節區、基址、大小、RWX 屬性 |
| `regions <module\|.>` | 記憶體區域狀態、保護和類型 |
| `help` | 命令清單 |

### 掃描與交叉參照（唯讀）

| 命令 | 結果 |
| --- | --- |
| `scan <module\|.> <section> <pattern>` | 目前記憶體中的簽章命中位址，`pattern` 支援 `??`、`4?`、`?F` 萬用字元 |
| `xrefs <module\|.> <target>` | 指向 `target` 位址的交叉參照 |

### UE / Profile 狀態（唯讀）

| 命令 | 結果 |
| --- | --- |
| `ue` | 作用中 Profile、符號解析結果與 Feature Matrix |
| `ue actors <filter\|*> [limit] [cursor]` | 相關 UE5 Feature 可用時，唯讀分頁查詢 Actor 名稱、類別與 Outer |
| `ue objects <filter\|*> [limit] [cursor]` | 相關 UE5 Feature 可用時，唯讀分頁查詢物件名稱、類別與 Outer |
| `ue functions <filter\|*> [limit] [cursor]` | 相關 UE5 Feature 可用時，唯讀分頁查詢 UFunction 名稱、Owner 與參數中繼資料 |
| `ue fname <id>` | 把 FName 的 id 解析為文字 |
| `ue ftext <address>` | 讀取該位址上的 FText 顯示字串 |

`<filter>` 是名稱或類別的子字串，`*` 表示不篩選；`limit` 與 `cursor` 用於分頁，游標由上一步結果回傳

### 記憶體讀取

| 命令 | 結果 |
| --- | --- |
| `read <address> <size>` | 讀取最多 1048576 位元組，回傳原始位元組與解碼值 |
| `chain <base> [offset ...]` | 逐級解參照並套用偏移（最多 64 個偏移），回傳最終位址 |
| `ptr <address>` | 讀取一個指標值 |
| `f32 <address> [count]` | 讀取 32 位元浮點，`count` 預設 3 |
| `f64 <address> [count]` | 讀取 64 位元浮點，`count` 預設 3 |
| `rip <instruction> <disp_offset> <instruction_size>` | 計算 RIP 相對指令的目標位址，可讀時附帶該位址上的指標 |
| `snapshot [filename]` | 寫入一份 JSON 快照到 `Backlane` 目錄 |

### 記憶體修改（危險）

| 命令 | 結果 |
| --- | --- |
| `write <address> <hex bytes>` | 寫入已有可寫頁面並回傳原位元組 |
| `patch <address> <hex bytes>` | 暫時切換為 RWX、寫入、重新整理指令快取並恢復保護 |
| `protect <address> <size> <r\|rw\|x\|rx\|rwx>` | 修改頁面保護並回傳舊保護值 |
| `alloc <size> [protection]` | 在目標程序配置虛擬記憶體，最大 268435456 位元組，預設 `rw` |
| `free <address>` | 釋放由 `alloc` 回傳的區域 |

> [!TIP]
> `backlane-cli.exe --help` 輸出與本文一致的完整語法、參數格式和退出碼；命令清單以 Runtime 的 `help` 實際輸出為準，不同版本可能新增或調整命令

## 直接呼叫 JSON 協定

自己編寫管道用戶端時，可以傳送版本化的 JSON 請求
`backlane-cli.exe` 不使用這種格式，它走的是上面的單行文字命令介面

```json
{"protocol":"backlane.diagnostics","version":1,"type":"request","id":"status-1","command":"status"}
```

回應保留 `protocol`、`version`、`type`、`id` 和 `ok`；成功結果位於 `result`，錯誤使用帶穩定 `code` / `message` 的 `error`

`status` 回應中的 Runtime 欄位包含服務、外掛和資源診斷資訊
具體欄位以目前版本的 `status` 輸出為準

> [!NOTE]
> 該協定用於**診斷**，不是外掛間 IPC
> 外掛之間通訊使用 [`backlane.ipc`](../api-reference/ipc.md)

## 相關

- [UE5 Build Profile](ue5-profiles.md) — `ue` 命令相依於作用中 Profile
- [疑難排解](troubleshooting.md) — 連接不上管道、命令回傳錯誤
