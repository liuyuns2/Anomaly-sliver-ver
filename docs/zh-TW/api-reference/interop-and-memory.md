# Interop 與記憶體

對應標頭檔：`services/interop.h`（簽章 / Hook / Patch）與 `services/core.h`（原始記憶體），通用約定見 [API 參考總覽](README.md)

> [!CAUTION]
> 本頁的服務直接修改程序執行狀態，所有 handle 繫結 plugin generation：tracked Patch 在 release / stop / reload 時恢復原位元組，function Hook 的 detour 必須以 `begin_callback` / `end_callback` 包圍

## 原始記憶體 grant

`backlane.core` 的 `read_memory` / `write_memory` 不隨服務自動授予，而是獨立 grant：

| 呼叫 | 所需 capability | 缺失時 |
| --- | --- | --- |
| `read_memory` | `memory-read` | `PERMISSION_DENIED` |
| `write_memory` | `memory-write` | `PERMISSION_DENIED` |


---

## `backlane.interop.signature`

- **ID**：`"backlane.interop.signature"` · **版本** 1 / 2 / 3 · **capability** `interop-signature`

```c
typedef struct BacklaneSignatureServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *resolve)(void* user,
        BacklaneStringViewV1 module_name, BacklaneStringViewV1 section_name,
        BacklaneStringViewV1 pattern, uintptr_t* address);
} BacklaneSignatureServiceV1;
```

查詢版本 1 始終回傳原來的 `BacklaneSignatureServiceV1`，`resolve` 在指定模組 / 節區內匹配
位元組簽章（支援 `??`、`4?`、`?F` 萬用字元），唯一命中時寫入 `*address`，多重匹配回傳 `CONFLICT`，
Lifecycle / Worker 呼叫會學習指令，原簽章零匹配時嘗試恢復，v1 保留物件成員和堆疊位移，
不更新插件內的欄位常量，Game / Render 呼叫不執行學習、恢復或狀態檔案 I/O

學習視窗保留原宣告的運算元萬用字元，只在保留完整指令與固定成員位移後縮短，原完整視窗仍用於消除新版新增的重複前綴，
共享指令模板可用最多兩個直接呼叫或跳轉目標的指令指紋區分，錨點不匹配、候選列舉達到上限或仍有
歧義時拒絕恢復，快取中的錨點必須落在已解碼的分支指令邊界內

### 版本 2：同時解析位址與欄位布局

查詢版本 2 回傳獨立的 `BacklaneSignatureServiceV2`，保留原來的 `resolve` 並增加：

```c
BacklaneStatusV1 (BACKLANE_CALL *resolve_layout)(
    void* user, const BacklaneSignatureLayoutRequestV2* request,
    uintptr_t* addresses, uint32_t address_count,
    uint32_t* offsets, uint32_t offset_count);
```

宣告由插件保管，不需要遷入總 Profile，各結構均須填寫 `struct_size`，完整定義見
`backlane/sdk/services/interop.h`：

| 宣告 | 內容 |
| --- | --- |
| `BacklaneSignatureFieldV2` | 唯一欄位 `id`、原始 `seed_offset`、`alignment`（1 / 2 / 4 / 8） |
| `BacklaneSignatureMemberV2` | `field_index`、`addend`、存取 `width`（1 / 2 / 4 / 8 位元組）、允許的 `access` 旗標 |
| `BacklaneSignatureWitnessV2` | 唯一函式 `id`、原始 `pattern`、成員繫結陣列及數量 |
| `BacklaneSignatureLayoutRequestV2` | 模組、可執行節區、欄位陣列及數量、函式陣列及數量 |

`access` 可組合 `BACKLANE_SIGNATURE_MEMBER_READ_V2`、`BACKLANE_SIGNATURE_MEMBER_WRITE_V2`、
`BACKLANE_SIGNATURE_MEMBER_ADDRESS_V2`，
位址計算不存取欄位，因此不檢查其存取寬度，讀寫操作必須符合宣告的寬度，
提取關係為「指令中的物件成員位移 = 欄位偏移 + addend」，例如透過 `TArray::Num` 學習陣列
基址時使用 `addend = 8`，原偏移只標識舊指令中的語意位置，解析失敗不會退回這些值

每組最多 32 個欄位、32 個函式，每函式最多 32 個繫結，pattern 文本最多 1024 位元組，
函式簽章從 Windows x64 函式入口開始，以入口 RCX 為物件，框架透過受支援的 MOV / LEA
追蹤物件來源，僅放開繫結的成員位移，保留其他成員、堆疊位置、普通立即數及指令結構，
同時識別 MOVSS / MOVSD 的浮點欄位讀寫，XMM 寫入不改變通用暫存器的物件來源，直接和間接呼叫
均清除易失暫存器的來源，欄位寬度變化仍會被拒絕，
掃描視窗最多 128 位元組，至少 4 條完整指令、16 個固定位元組，原簽章仍然精確命中的函式按原簽章
唯一性驗收，由學習記錄恢復的函式若不足 24 個固定位元組，其每個欄位都必須有另一個不同函式
位址給出一致結果，同一欄位的所有提取點和函式證據必須一致，並滿足 alignment，歧義回傳
`CONFLICT`，某個欄位沒有任何已驗證證據則回傳 `NOT_FOUND`

該呼叫同步執行，只允許 Lifecycle / Worker，Game / Render 回傳 `UNAVAILABLE`，
輸出陣列由呼叫方配置，數量必須分別等於 `witness_count` 與 `field_count`，按宣告順序回傳，
插件上下文有效且請求前綴、輸出指標和數量有效後，任何失敗都會清零兩組輸出，成功時整組發布：
每個欄位一個偏移，每個函式一個位址，模組中已不存在的函式（例如某個函式被遊戲改寫的
prologue 打散）在成功結果裡發布為位址 0，且不提供欄位證據，因此單個函式失效不會連帶
其餘欄位和其餘函式位址，需要該位址的呼叫方應自行用 `resolve` 再找一次，
不配置跨 DLL 的 handle 或宿主物件，狀態訊息須在目前執行緒下一次布局呼叫前複製

學習記錄與 v1 一起儲存在各插件 state 目錄的 `signature-knowledge/signatures.json`，
按模組、節區、原簽章和欄位繫結隔離，整組通過驗證後才儲存，記錄損毀被忽略，儲存失敗不使
已驗證的結果失效，函式重寫、物件來源不明、存取寬度改變或指令編碼發生變化時，仍會保持降級，
這是基於插件所給語意證據的恢復，不是任意新欄位的自動語意識別

C++ 插件可使用 [`backlane/sdk/signature.hpp`](../../../include/backlane/sdk/signature.hpp) 中的
`FieldSeed` / `MemberUse` / `Witness` 宣告及 `ResolveLayout`，回傳快照由插件本地持有，
`address(id)` / `offset(id)` 查找不掃描、不存取磁碟，查詢未宣告的 ID 會拋出 `std::out_of_range`

### 版本 3：批次解析簽章

查詢版本 3 回傳 `BacklaneSignatureServiceV3`，保留 V1 `resolve` 和 V2 `resolve_layout`，
追加 `resolve_batch`，它在 Lifecycle / Worker 中對同一模組和節區的最多 128 條簽章
批次掃描，逐條回傳 `OK`、`NOT_FOUND` 或 `CONFLICT` 及唯一位址，原有學習和恢復仍逐條生效，
舊版宿主或不支援批次的呼叫方繼續使用 V1/V2

```c
BacklaneStatusV1 (BACKLANE_CALL *resolve_batch)(
    void* user, BacklaneStringViewV1 module_name, BacklaneStringViewV1 section_name,
    const BacklaneStringViewV1* patterns, uint32_t count,
    uint32_t* status_codes, uintptr_t* addresses);
```

---

## `backlane.interop.hook`

- **ID**：`"backlane.interop.hook"` · **版本** 1 · **capability** `interop-hook`

同一 plugin generation 可對不同函式建立多個 function hook

```c
typedef enum BacklaneHookKindV1 {
    BACKLANE_HOOK_V1_FUNCTION = 1, BACKLANE_HOOK_V1_IAT = 2,
    BACKLANE_HOOK_V1_EXPORT = 3, BACKLANE_HOOK_V1_VTABLE = 4
} BacklaneHookKindV1;

typedef struct BacklaneHookRequestV1 {
    uint32_t struct_size; uint32_t kind;   // BacklaneHookKindV1
    uintptr_t target; void* detour; BacklaneStringViewV1 label;
} BacklaneHookRequestV1;

typedef struct BacklaneHookServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *create)(void* user, const BacklaneHookRequestV1* request,
        uintptr_t* original, BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *release)(void* user, BacklaneGenerationHandleV1 handle);
    BacklaneStatusV1 (BACKLANE_CALL *begin_callback)(void* user,
        BacklaneGenerationHandleV1 hook, BacklaneGenerationHandleV1* callback_lease);
    BacklaneStatusV1 (BACKLANE_CALL *end_callback)(void* user, BacklaneGenerationHandleV1 callback_lease);
} BacklaneHookServiceV1;
```

| 函式 | 說明 |
| --- | --- |
| `create(request, original, handle)` | 安裝 hook，`original` 回傳呼叫原函式的入口 |
| `release(handle)` | 解除安裝 hook |
| `begin_callback(hook, callback_lease)` | 進入 detour 時取得回呼租約 |
| `end_callback(callback_lease)` | 退出 detour 時歸還租約 |

> [!IMPORTANT]
> detour 實作**必須**以 `begin_callback` / `end_callback` 成對包圍，宿主藉此在停止 / 卸載時安全 drain，
> `begin_callback` 失敗時仍應執行原函式，但不得繼續執行插件自己的 hook 邏輯，插件應在 `on_stop`
> 中主動釋放 hook，宿主會在該回呼之後回收剩餘 hook 作為後備，停止流程凍結新回呼後，
> `end_callback` 仍必須能結束此前取得的回呼租約，當前實作的 hook kind 以
> `BACKLANE_HOOK_V1_FUNCTION` 為主，有 Owner 的 HookManager 只啟停並回收自身 hook，不使用全域開關

---

## `backlane.interop.patch`

- **ID**：`"backlane.interop.patch"` · **版本** 1 · **capability** `interop-patch`

```c
typedef struct BacklanePatchServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *apply)(void* user, uintptr_t address,
        BacklaneByteSpanV1 replacement, BacklaneStringViewV1 label, BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *release)(void* user, BacklaneGenerationHandleV1 handle);
} BacklanePatchServiceV1;
```

| 函式 | 說明 |
| --- | --- |
| `apply(address, replacement, label, handle)` | 寫入 `replacement` 位元組，儲存原位元組，回傳 tracked handle |
| `release(handle)` | 恢復原位元組 |

> [!NOTE]
> **可恢復的 Patch 必須使用 `backlane.interop.patch`**（而非直接 `write_memory`），這樣宿主能在 release / stop / reload 時確定性恢復原位元組
