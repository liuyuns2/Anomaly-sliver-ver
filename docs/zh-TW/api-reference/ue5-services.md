# UE5 服務

對應標頭檔：`services/ue5.h`，這些是**引擎通用**的轉接服務，不含遊戲專用欄位，它們只在作用中 [Profile](../user-guide/ue5-profiles.md) 的相應符號驗證通過後才發佈，否則依 Feature 保持 `UNAVAILABLE`，通用約定見 [API 參考總覽](README.md)

> [!IMPORTANT]
> 服務表屬於某個 Host 生命週期的 generation；來自已停止 generation 的快取表只回報 `UNAVAILABLE`（純量查詢回傳 0）

## `backlane.ue5.build`

- **ID**：`"backlane.ue5.build"` · **版本** 1 · **capability** `ue5-build`

```c
typedef struct BacklaneUe5BuildServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *build_id)(void* user, char* destination, size_t* inout_size);
    BacklaneStatusV1 (BACKLANE_CALL *profile_hash)(void* user, char* destination, size_t* inout_size);
    uint32_t (BACKLANE_CALL *feature_state)(void* user, BacklaneStringViewV1 feature_id);
} BacklaneUe5BuildServiceV1;
```

| 函數 | 說明 |
| --- | --- |
| `build_id` | Build 識別碼（兩段式緩衝區）；目前生產 Runtime 已停用 PE fingerprint，因此回傳空字串 |
| `profile_hash` | 作用中 Profile 的 hash（兩段式緩衝區） |
| `feature_state(feature_id)` | 回傳 `BacklaneFeatureStateV1`（0 = 不可用，1 = 可用） |

宿主在 Adapter 啟動時發佈 `backlane.ue5.build` 供 Feature discovery，請使用 `feature_state` 判斷能力是否可用，不要把目前為空的 `build_id` 當作相容性依據

## `backlane.ue5.framework`

- **ID**：`"backlane.ue5.framework"` · **版本** 1 · **capability** `game-events`

```c
typedef struct BacklaneUe5FrameworkServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    uint32_t (BACKLANE_CALL *game_thread_id)(void* user);
    uint64_t (BACKLANE_CALL *tick_sequence)(void* user);
    int (BACKLANE_CALL *is_game_thread)(void* user);
} BacklaneUe5FrameworkServiceV1;
```

提供遊戲執行緒錨點：`game_thread_id`、單調遞增的 `tick_sequence`、`is_game_thread`（目前是否在 Game 執行緒）

## `backlane.ue5.process-event`

- **ID**：`"backlane.ue5.process-event"` · **版本** 1 · **capability** `game-events`

```c
typedef void (BACKLANE_CALL *BacklaneUe5ProcessEventCallbackV1)(
    void* user, uintptr_t object, uintptr_t function, void* parameters);
typedef struct BacklaneUe5ProcessEventServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *subscribe)(
        void* user, BacklaneUe5ProcessEventCallbackV1 callback,
        void* callback_user, BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *unsubscribe)(
        void* user, BacklaneGenerationHandleV1 handle);
    // Appended V1 extension; check struct_size before reading invoke.
    // Synchronous, Game thread only. Handles come from ue5.objects, not ue5.world.
    // parameters is a caller-owned in/out buffer with capacity >= UFunction::ParmsSize;
    // out/return fields are available on return. Null is valid for zero-parameter calls.
    // The caller supplies an actual UFunction, compatible receiver and initialized UE values.
    // No function allowlist, parameter schema matching, or FunctionFlags rewriting.
    BacklaneStatusV1 (BACKLANE_CALL *invoke)(
        void* user, BacklaneGenerationHandleV1 object,
        BacklaneGenerationHandleV1 function, void* parameters, size_t parameter_size);
} BacklaneUe5ProcessEventServiceV1;
```

| 函數 | 說明 |
| --- | --- |
| `subscribe` | 訂閱宿主共用的 UObject ProcessEvent Hook，回傳訂閱 handle |
| `unsubscribe` | 關閉訂閱並排空已進入的回呼；訂閱 handle 不能用於 `invoke` |
| `invoke` | 在 Game 執行緒同步呼叫指定 UFunction，回傳後可讀取同一緩衝區內的 out/return 欄位 |

### 訂閱與發佈條件

訂閱回呼在 **Game 執行緒、原函數之前**串列執行，可以原地修改參數；沒有跳過原呼叫或呼叫後回呼
介面，回呼中的物件位址、函數位址和參數只在回呼期間有效，不得跨回呼快取，主動呼叫正常經過
共用 Hook，允許在回呼中巢狀呼叫；訂閱者必須避免自行觸發的遞迴迴圈

服務在 framework/ProcessEvent Hook 和相應 Profile Feature 可用後發佈，不相依於選用的 AHUD
反射繫結，服務已可訂閱不代表 `invoke` 的物件註冊表、呼叫器和參數大小配置已經可用；缺少這些
前置條件時，`invoke` 回傳 `UNAVAILABLE`，不影響既有訂閱能力

### 主動呼叫合約

取得相容物件控制代碼，`player.snapshot.handle` 是玩家樣本身分，不能直接作為接收物件傳入

| 參數 | 合約 |
| --- | --- |
| `user` | 原樣回傳服務表中的 `user` |
| `object` | 接收呼叫的物件 handle，必須來自 `backlane.ue5.objects` |
| `function` | UFunction 的物件 handle，同樣來自 `backlane.ue5.objects` |
| `parameters` | 呼叫者擁有的可寫 UE 參數緩衝區；零參數函數允許 `NULL` |
| `parameter_size` | 緩衝區容量，至少為 Profile 配置中該 UFunction 的 `ParmsSize`，可以更大 |

物件／函數 handle 可由 `snapshot_at`、`snapshot_by_handle` 或 `find_exact` 取得；不能傳入
`ue5.world` 的獨立 handle、訂閱 handle，或把裸位址強行塞進 handle，外掛不需要自己掃描
ProcessEvent 入口，呼叫僅允許在 Game 執行緒執行，例如外掛 Game update 或 ProcessEvent
回呼，不能直接在 UI Render 回呼、Lifecycle 或 Worker 執行緒呼叫；宿主不會自動排佇或跨執行緒執行

校驗只涵蓋服務與呼叫器/註冊表可用、執行緒、handle 的 generation/serial、可讀的 `ParmsSize`
和緩衝區容量，不設函數白名單，不做 owner 或逐欄位 schema 比對，不修改 `FunctionFlags`；
也沒有額外的 4 KiB 緩衝區上限或要求 UFunction 位址高於 4 GiB 的限制

這是低階呼叫邊界：呼叫者須保證 `function` 確實是 UFunction、receiver 與函數相容，並正確
建構/銷毀參數中的 UE 型別（如字串、陣列），原生和藍圖函數均沿引擎正常分派，不繞過引擎條件
緩衝區在呼叫期間須保持有效，宿主不複製或保留它；回傳值在已知配置的 return 欄位內，沒有獨立
回傳值參數，`OK` 只表示分派完成，不代表函數內部商業邏輯成功，例外隔離不保證撤銷已發生的引擎副作用

### 相容呼叫範例

`invoke` 是 V1 表尾擴充，服務版本仍為 1，原有欄位偏移不變，使用
`Host::Query<BacklaneUe5ProcessEventServiceV1>(BACKLANE_UE5_PROCESS_EVENT_SERVICE_V1_ID, 1)`
或 C Host API 查詢服務後，仍須檢查表大小再讀取 `invoke`，以相容僅支援訂閱的舊宿主
以下 helper 使用已經取得的物件／函數 handle，**必須在 Game 執行緒呼叫**：

```c
BacklaneStatusV1 InvokeUFunction(
    const BacklaneUe5ProcessEventServiceV1* service,
    BacklaneGenerationHandleV1 object,
    BacklaneGenerationHandleV1 function,
    void* parameters, size_t capacity) {
    if (service == NULL ||
        service->struct_size < offsetof(BacklaneUe5ProcessEventServiceV1, invoke) +
            sizeof(service->invoke) || service->invoke == NULL) {
        BacklaneStatusV1 unavailable = {
            BACKLANE_STATUS_V1_UNAVAILABLE, 0, {NULL, 0}};
        return unavailable;
    }
    return service->invoke(service->user, object, function, parameters, capacity);
}
```

### `invoke` 狀態碼

| 狀態 | 含義 |
| --- | --- |
| `OK` | 引擎分派已回傳，out/return 欄位可由呼叫者讀取 |
| `CONFLICT` | Game 執行緒尚未確定，或目前不是 Game 執行緒 |
| `NOT_FOUND` | 物件／函數 handle 失效，或參數大小欄位不可讀 |
| `INVALID_ARGUMENT` | 非零參數函數傳入空緩衝區 |
| `BUFFER_TOO_SMALL` | 緩衝區容量小於 `ParmsSize` |
| `UNAVAILABLE` | 服務已停止，或所需呼叫器、物件註冊表、Feature/配置不可用 |
| `FAILED` | 呼叫器回報失敗，或呼叫邊界攔截到例外 |

停止後快取的服務表只回傳 `UNAVAILABLE`，不會在下一次 Start 時恢復；須重新查詢目前 generation
的服務並重新取得有效物件 handle

## `backlane.ue5.ahud`

- **ID**：`"backlane.ue5.ahud"` · **版本** 1 · **capability** `ue5-ahud`

```c
typedef struct BacklaneUe5AhudFrameV1 {
    uint32_t struct_size; uint32_t flags; void* user;
    uint32_t viewport_width; uint32_t viewport_height;
    int (BACKLANE_CALL *project)(
        void* user, const double world[3], float screen[2], double* depth);
    int (BACKLANE_CALL *measure_text)(
        void* user, BacklaneStringViewV1 text, float scale,
        float* width, float* height);
    int (BACKLANE_CALL *draw_text)(
        void* user, BacklaneStringViewV1 text, float x, float y,
        uint32_t color_rgba, float scale);
    int (BACKLANE_CALL *draw_line)(
        void* user, float start_x, float start_y, float end_x, float end_y,
        uint32_t color_rgba, float thickness);
    int (BACKLANE_CALL *draw_rect)(
        void* user, float x, float y, float width, float height,
        uint32_t color_rgba);
} BacklaneUe5AhudFrameV1;

typedef void (BACKLANE_CALL *BacklaneUe5AhudDrawCallbackV1)(
    void* user, const BacklaneUe5AhudFrameV1* frame);

typedef struct BacklaneUe5AhudServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *subscribe)(
        void* user, BacklaneUe5AhudDrawCallbackV1 callback, void* callback_user,
        BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *unsubscribe)(
        void* user, BacklaneGenerationHandleV1 handle);
} BacklaneUe5AhudServiceV1;
```

宿主在 UE 原生 `ReceiveDrawHUD` 完成後，於 Game 執行緒同步呼叫訂閱者；同一訂閱 endpoint 的
callback 串列執行，不會並行進入，`frame`、`frame->user` 及其中全部函數只在目前 callback 回傳前
有效；不得快取，也不得從其他執行緒呼叫，服務不向外掛公開 `AHUD*`、`UCanvas*` 或其他 UE 物件
訂閱成功後，宿主會先完成一次即時 UFunction 反射繫結；六個函數的名稱、owner、參數型別、偏移和
`ParmsSize` 全部驗證通過後才開始 callback admission，繫結仍在掃描期間不會呼叫訂閱者

| 函數 | 說明 |
| --- | --- |
| `project` | 把三維世界座標投影到螢幕；成功且位於相機前方時回傳非零，`depth` 可為空 |
| `measure_text` | 使用 AHUD 預設字型測量 UTF-8 文字；成功回傳非零 |
| `draw_text` | 使用 AHUD 預設字型繪製 UTF-8 文字；成功回傳非零 |
| `draw_line` | 繪製指定厚度的線段；成功回傳非零 |
| `draw_rect` | 繪製實心矩形；成功回傳非零 |
| `subscribe` | 建立獨立同步繪製訂閱，回傳 generation handle |
| `unsubscribe` | 成功後阻止未來 callback admission；從 callback 外呼叫時，會在回傳前排空已進入的 callback |

`color_rgba` 使用 `BACKLANE_RGBA_V1(red, green, blue, alpha)` 的位元組配置，回呼應只消費已發佈的
不可變快照並提交繪製，不應執行檔案、網路或生命週期工作，外掛例外由宿主邊界隔離；同一影格的其他
訂閱仍可繼續執行

AHUD 是新外掛的世界空間繪製入口；不要在 `backlane.ui` 的 Render-thread 回呼中執行 ESP 投影或繪製

callback 內允許使用自身 handle 呼叫 `unsubscribe`，這種 self-unsubscribe 只阻止未來 admission，
不會等待目前 callback 自身回傳；外掛必須保證 `callback_user` 至少存活到目前 callback 回傳

## `backlane.ue5.names`

- **ID**：`"backlane.ue5.names"` · **版本** 2 · **capability** `ue5-names`

```c
typedef struct BacklaneUe5NamesServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *resolve_utf8)(void* user, uint32_t name_id, char* destination, size_t* inout_size);
    BacklaneStatusV1 (BACKLANE_CALL *resolve_ftext_utf8)(
        void* user, uintptr_t ftext_address, char* destination, size_t* inout_size);
    BacklaneStatusV1 (BACKLANE_CALL *find_utf8)(
        void* user, BacklaneStringViewV1 name, uint32_t* name_id);
} BacklaneUe5NamesServiceV1;
```

把 `FName` 的 `name_id` 解碼為 UTF-8 字串（兩段式緩衝區）

`resolve_ftext_utf8` 接受目前 Game 快照中有效的 `FText` 位址，需要選用的 `ue5.ftext` 配置校驗通過，它優先複製既有的本地化顯示文字；對於文字表參考，尚無顯示快取時讀取已載入文字表的來源文字，來源文字不保證與目前語言的翻譯一致，該操作不呼叫 UE 文字函數、不載入資源、不重建文字歷史，也不保留輸入位址，未知型別、無效字串或未載入的文字表回傳 `NOT_FOUND`；一般 `FName` 解析可獨立使用

`find_utf8` 依精確 UTF-8 文字查詢目前程序註冊的 FName ID；ID 不可跨程序重用，使用時查詢版本 2，並先檢查 `struct_size`

## `backlane.ue5.objects`

- **ID**：`"backlane.ue5.objects"` · **版本** 1 · **capability** `ue5-objects`

```c
typedef struct BacklaneUe5ObjectSnapshotV1 {
    uint32_t struct_size; uint32_t reserved;
    BacklaneGenerationHandleV1 handle; uint32_t name_id; uint32_t flags;
} BacklaneUe5ObjectSnapshotV1;
typedef struct BacklaneUe5ObjectsServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    uint64_t (BACKLANE_CALL *generation)(void* user);
    uint32_t (BACKLANE_CALL *count)(void* user);
    BacklaneStatusV1 (BACKLANE_CALL *snapshot_at)(void* user, uint32_t index, BacklaneUe5ObjectSnapshotV1*);
    BacklaneStatusV1 (BACKLANE_CALL *snapshot_by_handle)(void* user, BacklaneGenerationHandleV1, BacklaneUe5ObjectSnapshotV1*);
    BacklaneStatusV1 (BACKLANE_CALL *find_exact)(void* user, BacklaneStringViewV1 path, BacklaneGenerationHandleV1*);
} BacklaneUe5ObjectsServiceV1;
```

| 函數 | 說明 |
| --- | --- |
| `generation` | 目前物件表 generation |
| `count` | 物件數量 |
| `snapshot_at(index, ...)` | 依索引取物件快照 |
| `snapshot_by_handle(handle, ...)` | 依 handle 取物件快照 |
| `find_exact(path, ...)` | 僅在 Game 執行緒依精確 UTF-8 物件路徑呼叫 Profile 驗證過的 UE 原生查詢；物件尚未載入時回傳 `NOT_FOUND` |

`find_exact` 是版本 1 表尾追加欄位，呼叫方必須先用 `struct_size` 檢查欄位是否存在；舊宿主不會發佈該欄位

輔助巨集從 handle 拆出索引 / 序號：

```c
#define BACKLANE_UE5_OBJECT_HANDLE_INDEX(handle)  ((uint32_t)((handle).id) - 1u)
#define BACKLANE_UE5_OBJECT_HANDLE_SERIAL(handle) ((uint32_t)((handle).id >> 32u))
```

## `backlane.ue5.world`

- **ID**：`"backlane.ue5.world"` · **版本** 1 · **capability** `ue5-world`

```c
typedef struct BacklaneUe5WorldSnapshotV1 {
    uint32_t struct_size; uint32_t reserved;
    BacklaneGenerationHandleV1 handle; uint64_t change_sequence;
    uint32_t name_id; uint32_t flags;
} BacklaneUe5WorldSnapshotV1;
typedef struct BacklaneUe5WorldServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *current)(void* user, BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *snapshot)(void* user, BacklaneGenerationHandleV1, BacklaneUe5WorldSnapshotV1*);
} BacklaneUe5WorldServiceV1;
```

`current` 回傳目前 World 的 generation handle；`snapshot` 取該 handle 的 World 快照（含 `change_sequence`）

---

## `backlane.ue5.streaming-source`

- **ID**：`"backlane.ue5.streaming-source"` · **版本** 1 · **capability** `ue5-streaming-source`
- **相依**：feature `ue5.streaming-source`（validator `ue5-streaming-source-layout-v1`，layout 鍵 `controller.streamingSourceVtableOffset`）

```c
#define BACKLANE_UE5_STREAMING_SOURCE_DURATION_V1_UNTIL_CLEARED 0u
typedef enum BacklaneUe5StreamingSourceOverrideFlagsV1 {
    BACKLANE_UE5_STREAMING_SOURCE_OVERRIDE_V1_NONE = 0,
    BACKLANE_UE5_STREAMING_SOURCE_OVERRIDE_V1_ROTATION = 1
} BacklaneUe5StreamingSourceOverrideFlagsV1;
typedef struct BacklaneUe5StreamingSourceOverrideV1 {
    uint32_t struct_size; uint32_t flags;
    double position[3];
    double rotation[3];
    uint32_t duration_milliseconds; uint32_t reserved;
} BacklaneUe5StreamingSourceOverrideV1;
typedef struct BacklaneUe5StreamingSourceServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *set_override)(void* user,
        const BacklaneUe5StreamingSourceOverrideV1* request);
    BacklaneStatusV1 (BACKLANE_CALL *clear_override)(void* user);
} BacklaneUe5StreamingSourceServiceV1;
```

`set_override` 讓本機玩家控制器的串流來源在該位置求值，從而在角色移動過去之前把目標區域載入出來；`rotation` 僅在 `BACKLANE_UE5_STREAMING_SOURCE_OVERRIDE_V1_ROTATION` 置位時生效（自由相機跟隨視角用），`duration_milliseconds` 為 `UNTIL_CLEARED` 時一直保留到 `clear_override`，其他值在該毫秒數後自動失效——即使消費者忘記清除也不會長期劫持串流來源，兩個呼叫都必須在 Game 回呼範圍內執行，否則回傳 `CONFLICT`

> [!NOTE]
> 宿主擁有唯一的程序級串流來源 Hook，消費者共用一個覆寫槽位，最後一次請求生效，直到過期或被清除；不再需要時應呼叫 `clear_override`，該服務要求 `ue5.streaming-source` Feature、本機玩家鏈與控制器虛表配置均通過校驗，否則保持 `UNAVAILABLE`；隨附的 SP Profile 目前未啟用該 Feature

## `backlane.ue5.assets`

- **ID**：`"backlane.ue5.assets"` · **版本** 1 · **capability** `ue5-assets`

透過 Asset Registry 的衍生類別索引列出完整藍圖類別路徑，包含從未載入的類別
另可主動非同步載入指定的 StringTable 資產並取得整表來源文字；不相依於場景裡已載入的角色，
也不會為了收集名稱而大量載入怪物藍圖或 CDO，名稱表來源文字不等於依語言選取的 `locres` 翻譯

| 成員 | 執行緒 | 說明 |
| --- | --- | --- |
| `prepare_class` | Game | 繫結已載入基底類別的完整路徑，如 `/Script/Engine.Actor` |
| `enumerate_derived` | Worker | 查詢註冊表，透過同步 visitor 回傳完整的生成類別路徑 |
| `prepare_string_table` | Game | 請求名稱表非同步載入，後續每次最多複製 8 項，並在項目之間檢查 1 ms 軟預算 |
| `enumerate_string_table` | Worker | 透過同步 visitor 讀取完整、不可變的鍵 / 來源文字快照 |

鍵和來源文字都允許為空，空項目不會中止採集或列舉

準備方法回傳 `UNAVAILABLE` 表示尚未就緒，呼叫方應在後續 Game tick 繼續，不能迴圈等待
`prepare_string_table` 只接受呼叫方已確認是 StringTable 的資產路徑，原生載入收尾和單次引擎呼叫
無法搶佔，因此軟預算不保證每次呼叫的絕對耗時，長目錄查詢、排序、名稱比對和檔案 I/O 應放在 Worker
服務相依於作用中 Profile 的 `ue5.assets` ABI 校驗、註冊表入口簽章、記憶體釋放入口及反射參數合約，
不相符時不可用，不猜測偏移

visitor 在呼叫者的 Worker 中同步執行，不會被宿主保留；字串視圖只在目前 visitor 呼叫期間有效
回傳 0 會取消列舉，呼叫方只應在方法回傳 `OK` 後發佈新目錄；任何失敗或取消都應捨棄本次部分結果
路徑已經包含生成類別名稱，不得額外加上 `_C`，不同基底類別查詢互不覆寫，沒有共用的分頁游標
停止服務會撤銷並排空呼叫 lease；舊服務表在停止後回傳 `UNAVAILABLE`

外掛可用 `backlane.scheduler` 安排 Worker，並用 `backlane.storage` 原子性儲存使用者快取
快取只用於啟動加速，每次啟動應重新查詢註冊表；成功後整體替換目錄，以移除遊戲更新後消失的資產
失敗時保留舊快照，並顯示快取 / 重新整理失敗狀態
