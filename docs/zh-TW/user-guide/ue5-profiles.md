# UE5 Build Profile

目前隨包提供 `profiles/sp/sp-current.json`，涵蓋開始遊戲介面的基礎引擎適配
名稱、物件、選單 Actor、函數中繼資料、Tick、通用 ProcessEvent Hook 和 Game 執行緒已在選單程序核對；新增原生能力與正式世界行為仍需載入新版 Core 後驗證，玩家與遊戲業務能力保持關閉

玩家座標、實體快照和傳送都需要遊戲內部的簽章和結構偏移
這些資料放在 **Build Profile** 中，不寫進 `backlane.ini`

## Profile 是什麼

一個 Profile 記錄簽章、節區、結構偏移，以及每個 Feature 相依哪些符號
Runtime 用它定位 `GWorld`、`GObjects`、`FNamePool` 和 Game Tick，然後按已驗證的 Feature 向插件提供 UE5 服務

Profile 目錄（相對於 `Backlane\`，見 [`[Profiles]` 設定](configuration.md#profiles)）：

| 目錄 | 優先級 | 來源 |
| --- | --- | --- |
| `profiles-local\` | 最高 | 本機覆蓋（你手動放置） |
| `state\profiles\managed\` | 中 | 倉庫發布、簽章的 Profile |
| `profiles\` | 最低 | 隨執行包 bundled 的 Profile |

Runtime 按 `local override > repository > bundled` 的優先級選擇**一個**作用中 Profile
它只根據遊戲 ID 和來源優先級選擇，不會先計算目前 EXE 的 fingerprint 再做版本匹配

## Runtime 如何使用 Profile

> [!IMPORTANT]
> Runtime 啟動時不計算遊戲 PE fingerprint，也不用 Build identity 選擇 Profile
> 但在需要掃描簽章時，仍會讀取 Profile 指定的 `.text` 等節區

- Resolver 每次啟動都按作用中 Profile 掃描符號，並對每個解析結果執行 Profile 宣告的 validator
- 符號組裝完成後，Feature 仍要滿足 Profile 宣告的相依、佈局 validator、ABI 和執行緒條件

### 開始遊戲介面的基礎適配

`sp-current.json` 宣告 `ue5.framework`、`ue5.names`、`ue5.objects`、`ue5.world`、`ue5.actors`、`ue5.functions`、`ue5.process-event`、`ue5.actor-process-event`、`ue5.ftext`、`ue5.object-find` 和 `ue5.assets`
選單場景也是一個 UE World，查詢它不表示已經驗證玩家或正式遊戲世界

- 白銀之城目前主模組的相關節區名為 `.std`，Profile 使用實際節區名掃描，不要求改寫 PE 節區
- 名稱池從 `FName::AppendString` 的 RIP 相對參照解析；Dumper 的 `GNames` 回退位址不能直接當作名稱池
`ue5-names-layout-v1` 還會按 Profile 佈局核對零號名稱 `None`，未初始化時等待 Game Tick 重驗
- `ue5-process-event-abi-v1` 要求入口、`ue5.ProcessEvent.Arguments`、`ue5.ProcessEvent.Frame`、`ue5.ProcessEvent.OutParms`、`ue5.ProcessEvent.Dispatch` 與 `ue5.UFunction.Invoke`
對應指令證據放在 `symbols`，四個檢查點相對入口的位置以及 E8 呼叫位置放在 `layout` 的 `processEvent.*Offset`
Runtime 核對唯一匹配、相對位置、入口 unwind 記錄和真實呼叫目標；任一缺失或失配就關閉該能力
- ProcessEvent 的啟動相依為 `ue5.framework` 和自身 ABI 證據，名稱池與函數反射初始化不構成它的安裝前提
`ue` 的 `processEventHookReady` 表示實際 Hook 狀態，Feature 可用僅表示校驗通過
- Tick Hook 成功之前不會發布相依 Game 執行緒的服務，也不會安裝 ProcessEvent Hook
Profile 在 Core 啟動時選定，僅替換磁碟檔案不會讓已經執行的無 Profile 工作階段自動接入
- 未提供 `ue5.pak` 適配時，Mod 的目錄和設定仍可讀取，原生掛載保持不可用；執行時等待有效引擎繫結，不把該等待狀態反覆記錄為啟動解除安裝失敗

新增適配透過唯讀選單資料及匹配的解密映像驗證：相關符號與 Feature 通過校驗，並正確讀取實際選單 FText 文字
FText 源字串、快取及字串表佈局由 Profile 提供；原生物件查找驗證包裝函數的真實呼叫目標，資源註冊表核對衍生類查詢虛表槽位和輸出集合 ABI，Actor ProcessEvent 核對到通用入口的 E8 呼叫
原生查找、資源查詢和 Actor Hook 尚未在新版 Core 中執行；這些驗證不呼叫目標 ProcessEvent 或修改遊戲狀態
磁碟更新在下次載入 Core 時生效，Pak 暫不適配，AHUD 繪製及玩家、移動、戰鬥等仍需正式世界驗證

### 自動學習與簽章恢復

Runtime 會在符號成功解析後讀取最多 128 位元組的 x64 指令，自動生成用於下次恢復的指令簽章，
不需要編寫備用 pattern
指令解碼保留 opcode、暫存器選擇、成員和堆疊位移及普通立即數，
僅將 RIP 相對位址與相對分支運算元萬用字元化
至少需要 4 條完整指令和 24 個固定位元組；
生成的簽章必須在宣告的可執行節區內唯一匹配原位置，
才會寫入 `state/signatures/<game>/signatures.json`

原簽章找不到目標或所有候選校驗失敗時，Resolver 嘗試掃描學習記錄；沒有記錄或學習視窗
零匹配時，嘗試從原 pattern 中可完整解碼的指令重新生成簽章，保留原宣告已有的萬用字元
恢復候選仍須通過原有符號 validator 和 Feature 佈局、ABI 校驗
多匹配、證據不足或保留的指令位元組無法匹配時會保持降級，不按相似度猜測；
遇到不支援的指令時只使用此前已完整解碼的證據
RIP 相對目標位址會從新指令重新計算，不複用舊 RVA
CLI `ue` 的符號結果增加
`signatureRecovered` 和 `activePattern`，用於區分成功恢復與原簽章命中

學習記錄按模組、節區、原 pattern 和作用中 Profile 內容雜湊/符號 ID 隔離；它不參與 Profile
選擇，也不修改 Profile 來源或原檔案
快取損壞會忽略，寫入失敗作為診斷報告，
不影響已通過校驗的解析結果
學習與恢復在啟動解析期間執行，停止請求會中止後續工作；單次底層節區掃描仍為同步呼叫

插件簽章保留在插件原有位置
現有 `backlane.interop.signature` v1 介面使用同一恢復器，
學習記錄分別放在各插件 state 目錄的 `signature-knowledge/signatures.json`，無需修改插件、
manifest 或 SDK，也無需遷入總 Profile
Game/Render 回呼不執行學習、恢復或狀態檔案 I/O

這是基於已有指令證據的恢復，無法涵蓋任意函數重寫
v1 不能修改已編譯插件中的偏移常數；
v2 只更新明確宣告且通過物件來源、存取寬度、對齊和一致性驗證的欄位，其他佈局仍可能需要人工適配

## Feature 降級

如果沒有作用中 Profile，或某些符號、佈局、ABI 校驗失敗：

- Core、UI、Diagnostics 以及不相依遊戲適配的插件**照常運作**
- 相依失效符號的 Adapter 服務按 **Feature** 保持 `unavailable`
- 宣告這些服務為 `optional` 的插件仍能載入，只是對應功能不可用

在管理介面的 **Diagnostics > Developer > UE5 Compatibility**，或用 CLI 的 `ue` 命令，可以查看作用中 Profile、符號解析結果和 Feature Matrix

## 校驗一個 Profile

`backlane-profile.exe` 可以檢查 Profile 格式，也可以離線生成 PE fingerprint
`fingerprint` 用於記錄驗證證據，Runtime 啟動時不會呼叫它

```powershell
.\backlane-profile.exe validate .\Backlane\profiles\sp\sp-current.json
```

## 相容性說明

- **Profile 不會與 Build identity 自動匹配** 實機驗證可以記錄當時的 fingerprint，但這個標記不是執行時相容門
- **mutation 服務更嚴格** 修改類服務（如玩家傳送）只在其引擎 ABI / 反射、相依簽章與 Game-thread gate 同時通過時才發布，且禁止 Pawn-vtable fallback
單次實機驗證不構成跨版本支援
- **Profile 或 Feature 校驗失敗**時，Core、UI、Diagnostics 和不相依遊戲適配的插件仍可使用

## 相關

- [設定參考 · [Profiles]](configuration.md#profiles)
- [診斷 CLI · `ue` 命令](diagnostics-cli.md#ue--profile-狀態唯讀)
- [疑難排解](troubleshooting.md)
