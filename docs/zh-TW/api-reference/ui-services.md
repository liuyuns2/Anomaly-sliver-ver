# UI 服務

對應標頭檔：`services/ui.h`（`backlane.ui`）與 `services/ui_resources.h`（`window` / `font` / `texture` / `input`），這些是宿主擁有的 C facade——**沒有任何 ImGui 型別、context、allocator 或 draw-list 指標跨越 ABI**，通用約定見 [API 參考總覽](README.md)

## `backlane.ui`

- **ID**：`"backlane.ui"` · **版本** 1 · **capability** `ui`

`backlane.ui` 只發佈 `BacklaneUiServiceV1`，視窗和控制項呼叫僅在目前 `on_draw` 回呼內有效；
`draw_screen_primitives` 也可在 `on_overlay` 中呼叫，`developer_mode_enabled` 還可在
`on_update` 中呼叫

### 通用型別

```c
#define BACKLANE_RGBA_V1(r, g, b, a) /* 打包为 uint32_t（R 低位） */

typedef struct BacklaneEspCameraV1 {
    uint32_t struct_size; uint32_t flags;
    double position[3]; double rotation[3];
    float horizontal_fov_degrees; uint32_t reserved;
} BacklaneEspCameraV1;
typedef struct BacklaneEspEntityBoundsV1 {
    uint32_t struct_size; uint32_t flags; double center[3]; double extent[3];
} BacklaneEspEntityBoundsV1;
typedef struct BacklaneEspBoxStyleV1 {
    uint32_t struct_size; uint32_t flags;         // BacklaneEspBoxFlagsV1
    uint32_t color_rgba; uint32_t outline_color_rgba;
    float thickness; float outline_thickness;
} BacklaneEspBoxStyleV1;
// BacklaneEspBoxFlagsV1: BACKLANE_ESP_BOX_V1_NONE = 0, BACKLANE_ESP_BOX_V1_OUTLINE = 1<<0

typedef enum BacklaneUiScreenPrimitiveKindV1 {
    BACKLANE_UI_SCREEN_PRIMITIVE_V1_LINE = 1,
    BACKLANE_UI_SCREEN_PRIMITIVE_V1_FILLED_RECT = 2,
    BACKLANE_UI_SCREEN_PRIMITIVE_V1_OUTLINE_RECT = 3,
    BACKLANE_UI_SCREEN_PRIMITIVE_V1_FILLED_CIRCLE = 4,
    BACKLANE_UI_SCREEN_PRIMITIVE_V1_OUTLINE_CIRCLE = 5
} BacklaneUiScreenPrimitiveKindV1;

typedef struct BacklaneUiScreenPrimitiveV1 {
    uint32_t struct_size; uint32_t kind; uint32_t color_rgba;
    float x, y, width, height, thickness;
} BacklaneUiScreenPrimitiveV1;
```

`LINE` 的 `x/y` 和 `width/height` 分別是兩個端點；矩形以 `x/y` 為左上角、`width/height`
為尺寸；圓以 `x/y` 為圓心、`width` 為半徑，`thickness` 用於線和空心圖形

### 服務表

```c
typedef struct BacklaneUiLayoutMetricsV1 {
    uint32_t struct_size;
    uint32_t reserved;
    float available_width;
    float available_height;
    float cursor_x;
    float font_size;
    float frame_height;
    float item_spacing_x;
    float item_spacing_y;
    float frame_padding_x;
    float cell_padding_x;
    float cell_padding_y;
    float tab_bar_trailing_height;
} BacklaneUiLayoutMetricsV1;

typedef struct BacklaneUiServiceV1 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    void (BACKLANE_CALL *set_next_window_size)(
        void* user, float width, float height, uint32_t condition);
    int (BACKLANE_CALL *begin_window)(
        void* user, BacklaneStringViewV1 title, int* open, uint32_t flags);
    void (BACKLANE_CALL *end_window)(void* user);
    void (BACKLANE_CALL *text)(void* user, BacklaneStringViewV1 text);
    int (BACKLANE_CALL *button)(
        void* user, BacklaneStringViewV1 label, float width, float height);
    int (BACKLANE_CALL *draw_entity_bbox)(
        void* user, const BacklaneEspCameraV1* camera,
        const BacklaneEspEntityBoundsV1* bounds, const BacklaneEspBoxStyleV1* style);
    int (BACKLANE_CALL *checkbox)(void* user, BacklaneStringViewV1 label, int* value);
    int (BACKLANE_CALL *slider_float)(
        void* user, BacklaneStringViewV1 label, float* value,
        float minimum, float maximum);
    int (BACKLANE_CALL *color_edit4)(
        void* user, BacklaneStringViewV1 label, float rgba[4]);
    int (BACKLANE_CALL *draw_entity_box3d)(
        void* user, const BacklaneEspCameraV1* camera,
        const BacklaneEspEntityBoundsV1* bounds, const BacklaneEspBoxStyleV1* style);
    int (BACKLANE_CALL *draw_entity_label)(
        void* user, const BacklaneEspCameraV1* camera,
        const BacklaneEspEntityBoundsV1* bounds, BacklaneStringViewV1 text,
        uint32_t color_rgba);
    void (BACKLANE_CALL *separator)(void* user);
    int (BACKLANE_CALL *begin_child)(
        void* user, BacklaneStringViewV1 id,
        float width, float height, uint32_t flags);
    void (BACKLANE_CALL *end_child)(void* user);
    int (BACKLANE_CALL *begin_table)(
        void* user, BacklaneStringViewV1 id, int32_t columns,
        uint32_t flags, float outer_width, float outer_height);
    void (BACKLANE_CALL *table_next_row)(void* user);
    int (BACKLANE_CALL *table_next_column)(void* user);
    void (BACKLANE_CALL *end_table)(void* user);
    int (BACKLANE_CALL *begin_menu)(
        void* user, BacklaneStringViewV1 label, int enabled);
    void (BACKLANE_CALL *end_menu)(void* user);
    void (BACKLANE_CALL *open_popup)(void* user, BacklaneStringViewV1 id);
    int (BACKLANE_CALL *begin_popup_modal)(
        void* user, BacklaneStringViewV1 id, int* open, uint32_t flags);
    void (BACKLANE_CALL *end_popup)(void* user);
    void (BACKLANE_CALL *close_current_popup)(void* user);
    int (BACKLANE_CALL *filter_match)(
        void* user, BacklaneStringViewV1 filter, BacklaneStringViewV1 value);
    uint32_t (BACKLANE_CALL *frame_state)(void* user);
    void (BACKLANE_CALL *set_next_window_size_constraints)(
        void* user, float minimum_width, float minimum_height,
        float maximum_width, float maximum_height);
    void (BACKLANE_CALL *get_window_size)(void* user, float* width, float* height);
    int (BACKLANE_CALL *input_uint32)(
        void* user, BacklaneStringViewV1 label, uint32_t* value,
        uint32_t step, uint32_t step_fast);
    int (BACKLANE_CALL *input_double)(
        void* user, BacklaneStringViewV1 label, double* value,
        double step, double step_fast);
    // Valid during on_draw and on_update.
    int (BACKLANE_CALL *developer_mode_enabled)(void* user);
    // The buffer is plugin-owned, must have capacity for a trailing null, and is
    // accessed only during the current on_draw callback.
    int (BACKLANE_CALL *input_text)(
        void* user, BacklaneStringViewV1 label, char* buffer,
        size_t buffer_capacity, uint32_t flags);
    int (BACKLANE_CALL *button_enabled)(
        void* user, BacklaneStringViewV1 label,
        float width, float height, int enabled);
    void (BACKLANE_CALL *same_line)(
        void* user, float offset_from_start_x, float spacing);
    void (BACKLANE_CALL *set_cursor_pos_x)(void* user, float local_x);
    // Displays a text link and queues a host-owned browser launch when it is
    // left-clicked. The URL must use the http:// or https:// scheme.
    int (BACKLANE_CALL *text_link)(
        void* user, BacklaneStringViewV1 label, BacklaneStringViewV1 url);
    // Tab containers are scoped like begin_table/begin_menu. The matching
    // end function is required only when the begin function returns non-zero.
    int (BACKLANE_CALL *begin_tab_bar)(
        void* user, BacklaneStringViewV1 id, uint32_t flags);
    int (BACKLANE_CALL *begin_tab_item)(
        void* user, BacklaneStringViewV1 label, int* open,
        uint32_t flags, int enabled);
    void (BACKLANE_CALL *end_tab_item)(void* user);
    void (BACKLANE_CALL *end_tab_bar)(void* user);
    // Uses the current Backlane UI font and wraps text against the available content width.
    void (BACKLANE_CALL *text_wrapped)(void* user, BacklaneStringViewV1 text);
    // Fits the child height to its content, capped by the remaining parent area (or max_height).
    // A max_height of zero uses the parent's available content height.
    int (BACKLANE_CALL *begin_child_auto_fit_y)(
        void* user, BacklaneStringViewV1 id, float width, float max_height);
    // Optional append-only API: renders the same slider but disables interaction when enabled == 0.
    int (BACKLANE_CALL *slider_float_enabled)(
        void* user, BacklaneStringViewV1 label, float* value,
        float minimum, float maximum, int enabled);
    // Width for the next input/slider only; negative values reserve space at the right edge.
    // A width of -1 fills the remaining content width, leaving one pixel.
    void (BACKLANE_CALL *set_next_item_width)(void* user, float width);
    // Optional append-only overlay API. Overlay calls draw on the foreground of the main
    // viewport, above every window, in viewport pixels with the origin at its top left.
    // They are valid only during on_draw and need no window. Angles are radians, 0 points
    // right and positive angles turn clockwise (screen Y grows downward).
    void (BACKLANE_CALL *overlay_viewport_size)(void* user, float* width, float* height);
    // Draws the host liquid glass material and returns 1, or draws the host's solid fallback
    // and returns 0 when the glass renderer is unavailable or Reduce Transparency is on.
    // A rounding of half the shorter side makes a disc or capsule.
    int (BACKLANE_CALL *overlay_glass)(
        void* user, float x, float y, float width, float height,
        const BacklaneUiGlassStyleV1* style);
    void (BACKLANE_CALL *overlay_rect_filled)(
        void* user, float x, float y, float width, float height,
        uint32_t color_rgba, float rounding);
    void (BACKLANE_CALL *overlay_line)(
        void* user, float x0, float y0, float x1, float y1,
        uint32_t color_rgba, float thickness);
    void (BACKLANE_CALL *overlay_circle)(
        void* user, float center_x, float center_y, float radius,
        uint32_t color_rgba, float thickness);
    // Fills the band between inner_radius and outer_radius from angle_start to angle_end.
    void (BACKLANE_CALL *overlay_ring_sector)(
        void* user, float center_x, float center_y, float inner_radius, float outer_radius,
        float angle_start, float angle_end, uint32_t color_rgba);
    // A font_size of zero uses the current Backlane UI font size.
    void (BACKLANE_CALL *overlay_measure_text)(
        void* user, BacklaneStringViewV1 text, float font_size, float* width, float* height);
    void (BACKLANE_CALL *overlay_text)(
        void* user, float x, float y, BacklaneStringViewV1 text,
        uint32_t color_rgba, float font_size);
    // Liquid glass shaped as a ring sector; returns like overlay_glass. The span
    // angle_end - angle_start must be greater than 0 and less than pi. style->rounding
    // rounds the four corners and is capped at half the band thickness.
    int (BACKLANE_CALL *overlay_glass_ring_sector)(
        void* user, float center_x, float center_y, float inner_radius, float outer_radius,
        float angle_start, float angle_end, const BacklaneUiGlassStyleV1* style);
    // Appends a batch below host plugin windows. Valid during on_draw and on_overlay.
    int (BACKLANE_CALL *draw_screen_primitives)(
        void* user, const BacklaneUiScreenPrimitiveV1* primitives,
        size_t count);
    // Optional on_draw widget. Draws a square check box and returns 1 when value changes.
    int (BACKLANE_CALL *checkbox_square)(void* user, BacklaneStringViewV1 label, int* value);
    // Optional on_draw button. Selection uses the host accent and contrasting
    // text; labels wrap within the resolved width. Zero height fits the label.
    int (BACKLANE_CALL *button_selected)(
        void* user, BacklaneStringViewV1 label, float width, float height,
        int selected, int enabled);
    // Optional append-only. Returns zero for an undersized output structure.
    int (BACKLANE_CALL *get_layout_metrics)(void* user, BacklaneUiLayoutMetricsV1* metrics);
    // Text on the same background layer as draw_screen_primitives, below plugin windows.
    void (BACKLANE_CALL *draw_screen_text)(
        void* user, float x, float y, BacklaneStringViewV1 text,
        uint32_t color_rgba, float font_size);
} BacklaneUiServiceV1;
```

可選尾欄位呼叫前必須檢查 `struct_size`，`get_layout_metrics` 在 Draw 中讀取目前內容區與縮放後的控制項尺寸；`draw_screen_text` 使用插件視窗下方的背景繪製層



| 函數 | 說明 |
| --- | --- |
| `set_next_window_size(w, h, condition)` | 設定下一個視窗尺寸 |
| `begin_window(title, open, flags)` / `end_window()` | 開始 / 結束視窗，回傳是否展開 |
| `text` / `button` / `button_enabled` / `checkbox` / `slider_float` / `color_edit4` / `input_*` | 基礎控制項與有界輸入 |
| `checkbox_square` | 選用的方形勾選框，勾選時將 `*value` 設為 1，取消勾選時設為 0，值變化時回傳 1，呼叫前檢查 `struct_size` 和函數指標 |
| `button_selected` | 選用的選取按鈕，`selected` 非零時使用宿主強調色及對比文字，`enabled` 為零時停用；標籤在按鈕寬度內換行，高度為零時自動適應；點擊回傳 1，選取狀態由呼叫方保存；呼叫前檢查 `struct_size` 和函數指標 |
| `same_line` / `set_cursor_pos_x` | 緊湊的內聯控制項和局部水平定位 |
| `text_link(label, url)` | 顯示左鍵可點的文字連結；僅接受 `http://` 或 `https://`，點擊後由宿主在繪製結束後請求預設瀏覽器開啟 |
| `begin_child` / `begin_table` / `begin_menu` / `begin_popup_modal` 及對應 `end_*` | 作用域 UI 容器 |
| `begin_tab_bar` / `begin_tab_item` 及對應 `end_*` | 原生分頁容器；只有 begin 回傳 1 時才呼叫對應的 end 函數 |
| `filter_match` / `frame_state` / `developer_mode_enabled` | 目前影格和工作階段狀態查詢 |
| `draw_entity_bbox` | 用 Unreal rotator 約定投影一個軸對齊世界盒並在前景繪製；僅當可見時回傳 1 |
| `draw_entity_box3d` | 投影並繪製世界盒的全部 12 條稜 |
| `draw_entity_label` | 投影盒並在其 2D 邊界上方繪製置中標籤 |
| `draw_screen_primitives` | 一次提交一批位於插件視窗下方的螢幕空間線段、矩形或圓形；可在 `on_draw` 或 `on_overlay` 中呼叫 |

> [!NOTE]
> `draw_entity_*`（ESP 繪製）需要 `entity-esp` capability，它們僅為 ABI v1 相容而保留；新插件應使用
> [`backlane.ue5.ahud`](ue5-services.md#backlaneue5ahud) 的 Game-thread 繪製回呼，`Entity ESP` 已採用該路徑
> `BacklanePluginDescriptorV1::on_draw` 收到的 `ui` 就是 `BacklaneUiServiceV1*`

相關列舉：

```c
typedef enum BacklaneUiFrameStateV1 {   // frame_state() 返回值的位
    BACKLANE_UI_FRAME_V1_NONE = 0,
    BACKLANE_UI_FRAME_V1_ITEM_HOVERED = 1<<0, BACKLANE_UI_FRAME_V1_WINDOW_FOCUSED = 1<<1,
    BACKLANE_UI_FRAME_V1_ITEM_ACTIVE = 1<<2, BACKLANE_UI_FRAME_V1_WANT_CAPTURE_MOUSE = 1<<3,
    BACKLANE_UI_FRAME_V1_WANT_CAPTURE_KEYBOARD = 1<<4, BACKLANE_UI_FRAME_V1_WANT_TEXT_INPUT = 1<<5
} BacklaneUiFrameStateV1;
typedef enum BacklaneUiTextInputFlagsV1 {
    BACKLANE_UI_TEXT_INPUT_V1_NONE = 0, BACKLANE_UI_TEXT_INPUT_V1_DIGITS = 1<<0
} BacklaneUiTextInputFlagsV1;
typedef enum BacklaneUiTableFlagsV1 {
    BACKLANE_UI_TABLE_V1_NONE = 0, BACKLANE_UI_TABLE_V1_SIZING_FIXED_FIT = 1<<0
} BacklaneUiTableFlagsV1;
typedef enum BacklaneUiTabBarFlagsV1 {
    BACKLANE_UI_TAB_BAR_V1_NONE = 0,
    BACKLANE_UI_TAB_BAR_V1_REORDERABLE = 1<<0,
    BACKLANE_UI_TAB_BAR_V1_AUTO_SELECT_NEW_TABS = 1<<1,
    BACKLANE_UI_TAB_BAR_V1_NO_TAB_LIST_SCROLLING_BUTTONS = 1<<2,
    BACKLANE_UI_TAB_BAR_V1_NO_TOOLTIP = 1<<3,
    BACKLANE_UI_TAB_BAR_V1_FITTING_POLICY_RESIZE_DOWN = 1<<4,
    BACKLANE_UI_TAB_BAR_V1_FITTING_POLICY_SCROLL = 1<<5
} BacklaneUiTabBarFlagsV1;
typedef enum BacklaneUiTabItemFlagsV1 {
    BACKLANE_UI_TAB_ITEM_V1_NONE = 0,
    BACKLANE_UI_TAB_ITEM_V1_UNSAVED_DOCUMENT = 1<<0,
    BACKLANE_UI_TAB_ITEM_V1_SET_SELECTED = 1<<1,
    BACKLANE_UI_TAB_ITEM_V1_NO_CLOSE_WITH_MIDDLE_MOUSE_BUTTON = 1<<2,
    BACKLANE_UI_TAB_ITEM_V1_NO_PUSH_ID = 1<<3,
    BACKLANE_UI_TAB_ITEM_V1_NO_TOOLTIP = 1<<4
} BacklaneUiTabItemFlagsV1;
```

`begin_table` 的 `flags` 只接受 `BacklaneUiTableFlagsV1`，使用
`BACKLANE_UI_TABLE_V1_SIZING_FIXED_FIT` 讓欄寬貼合內容，而不是把同一列的欄拉伸到可用寬度
`same_line(0, spacing)` 可在相鄰控制項之間使用固定小間隔；`set_cursor_pos_x` 接受視窗本地 X 座標
服務表尾部欄位必須先用 `struct_size` 檢查後再呼叫，以相容尚未提供這些選用控制項的 V1 宿主

`draw_screen_primitives` 是 append-only 的批次繪製入口，插件應先在自有緩衝區建構完整陣列再呼叫一次；
宿主在呼叫期間複製繪製資料，不保留陣列指標，圖元位於插件視窗下方，因此選單會正常遮住世界標記
批次繪製比逐圖元呼叫 AHUD `ProcessEvent` 更適合骨骼點、軌跡和大量除錯標記；宿主或插件不支援
該欄位時，應保留既有繪製路徑作為降級

需要在插件視窗關閉後繼續顯示的覆蓋層應透過 `BacklanePluginDescriptorV1::on_overlay` 提交，而不是依賴
`on_draw`，`on_overlay` 不參與視窗顯示狀態，適合骨骼、軌跡和持續存在的除錯標記

`set_next_item_width(width)` 僅影響下一個輸入或滑桿，負值表示從目前內容區域右邊緣保留的距離，例如 `-52` 為右側標籤保留 52 像素，數值輸入框佔用其餘寬度；原生加減按鈕保持正常尺寸，呼叫前檢查 `struct_size` 和函數指標，`begin_child` 的 `BACKLANE_UI_CHILD_V1_AUTO_RESIZE_Y`（`1u << 5u`）讓面板依實際內容計算高度；不要用占滿剩餘高度的子面板冒充內容高度

### 前景疊加層與液態玻璃

`overlay_*` 是追加的選用欄位，呼叫前用 `struct_size` 確認涵蓋到 `overlay_text`；宿主只在八個函數都存在時才發佈這段尾部，它們只在 `on_draw` 內有效，不需要開啟視窗，繪製在主視口的前景層（所有視窗之上），座標為視口像素，原點在左上角，角度單位為弧度，0 指向右方，順時針為正（螢幕 Y 軸向下）

```c
typedef struct BacklaneUiGlassStyleV1 {
    uint32_t struct_size; uint32_t flags;   // BacklaneUiGlassFlagsV1: NONE=0, NO_SHADOW=1<<0, NO_RIM=1<<1（去掉高光描边与接触细线）
    uint32_t variant;                        // BacklaneUiGlassVariantV1: REGULAR=0, CLEAR=1, MATERIAL=2, THUMB=3
    uint32_t tint_rgba;                      // alpha 为 0 时使用变体自带色调
    float rounding; float scale;             // scale <= 0 视为 1
    float opacity;                           // 可选，0..1 整体淡入淡出；struct_size 不含此字段时为 1
    float refraction_scale;                  // 可选，边缘折射倍数，<= 0 或缺省为 1，上限 4
} BacklaneUiGlassStyleV1;
```

`overlay_glass` 繪製與管理介面相同的液態玻璃材質：先擷取此刻已繪製的影格內容（包括先前的 overlay 呼叫），再畫出帶折射、高光邊和陰影的圓角矩形；`rounding` 取短邊一半即為圓或膠囊，玻璃渲染器不可用或開啟「減少透明度」時繪製宿主的實色回退並回傳 0，`THUMB` 是不模糊的放大水滴，應先畫它再畫其上的文字，每次呼叫都會擷取一次背景，同一影格內應控制玻璃面的數量

`overlay_glass_ring_sector` 用同一種液態玻璃畫環形扇區，回傳值同 `overlay_glass`；跨度 `angle_end - angle_start` 必須大於 0 且小於 π，`style->rounding` 圓化四個角，上限為環寬的一半，它在 `overlay_text` 之後單獨追加，呼叫前需要再用 `struct_size` 確認

`overlay_ring_sector` 填滿 `inner_radius` 與 `outer_radius` 之間、`angle_start` 到 `angle_end` 的環形扇區；`overlay_text` / `overlay_measure_text` 的 `font_size` 為 0 時使用目前 Backlane UI 字型大小

---

## UI 資源服務（`ui_resources.h`）

以下資源服務與 `backlane.input` 讓插件擁有 scoped 的視窗、字型、紋理與輸入，無需接觸 ImGui 型別，所有 handle 繫結 generation

### `backlane.window`

- **ID**：`"backlane.window"` · **版本** 1 · **capability** `ui-window`

```c
typedef struct BacklaneWindowSpecV1 {
    uint32_t struct_size; uint32_t flags;      // BacklaneWindowFlagsV1
    BacklaneStringViewV1 id; BacklaneStringViewV1 title;
    float initial_width, initial_height;
    float minimum_width, minimum_height, maximum_width, maximum_height;
    int32_t default_open; uint32_t reserved;
} BacklaneWindowSpecV1;
typedef struct BacklaneWindowStateV1 {
    uint32_t struct_size; uint32_t flags;
    float width, height; uint64_t ui_generation; int32_t open; uint32_t reserved;
} BacklaneWindowStateV1;
// BacklaneWindowFlagsV1: NONE=0, NO_SAVED_SETTINGS=1<<0, NO_COLLAPSE=1<<1

typedef struct BacklaneWindowServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *register_window)(void* user, const BacklaneWindowSpecV1*, BacklaneGenerationHandleV1*);
    BacklaneStatusV1 (BACKLANE_CALL *release_window)(void* user, BacklaneGenerationHandleV1);
    BacklaneStatusV1 (BACKLANE_CALL *set_open)(void* user, BacklaneGenerationHandleV1, int32_t open);
    BacklaneStatusV1 (BACKLANE_CALL *toggle)(void* user, BacklaneGenerationHandleV1);
    BacklaneStatusV1 (BACKLANE_CALL *state)(void* user, BacklaneGenerationHandleV1, BacklaneWindowStateV1*);
    BacklaneStatusV1 (BACKLANE_CALL *begin)(void* user, BacklaneGenerationHandleV1, uint32_t flags, int32_t* visible);
    BacklaneStatusV1 (BACKLANE_CALL *end)(void* user, BacklaneGenerationHandleV1);
} BacklaneWindowServiceV1;
```

宿主管理視窗的持久配置與可見性；`begin` / `end` 在 `on_draw` 內包圍視窗內容，插件一旦註冊
managed window，插件清單中的開啟/隱藏狀態就由同一 generation 下的視窗群組統一驅動：關閉最後一個
視窗會把插件 UI 標記為隱藏，從插件清單重新開啟時會恢復 `default_open` 視窗；如果沒有視窗宣告
`default_open`，宿主會恢復一個確定的回退視窗，隱藏視窗群組會關閉全部視窗，重新開啟已部分可見的
視窗群組不會額外開啟原本關閉的輔助視窗

### `backlane.font`

- **ID**：`"backlane.font"` · **版本** 1 · **capability** `ui-font`

```c
typedef struct BacklaneFontRequestV1 {
    uint32_t struct_size; uint32_t flags; BacklaneStringViewV1 relative_path;
    float size_pixels; uint32_t glyph_range;   // BacklaneGlyphRangeV1
    uint32_t reserved;
} BacklaneFontRequestV1;
typedef struct BacklaneFontStateV1 {
    uint32_t struct_size; uint32_t flags;       // BacklaneFontStateFlagsV1
    float effective_size_pixels; float scale;
    uint64_t device_generation; int32_t ready; uint32_t reserved;
} BacklaneFontStateV1;
// BacklaneGlyphRangeV1: DEFAULT=0, LATIN=1, CYRILLIC=2, JAPANESE=3, CHINESE_FULL=4,
//                      PRIVATE_USE=5（U+E000..U+F8FF，Material Symbols 等图标字体）
// BacklaneFontStateFlagsV1: NONE=0, QUEUED=1<<0, READY=1<<1, FAILED=1<<2, STALE_DEVICE=1<<3

typedef struct BacklaneFontServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *request)(void* user, const BacklaneFontRequestV1*, BacklaneGenerationHandleV1*);
    BacklaneStatusV1 (BACKLANE_CALL *release)(void* user, BacklaneGenerationHandleV1);
    BacklaneStatusV1 (BACKLANE_CALL *state)(void* user, BacklaneGenerationHandleV1, BacklaneFontStateV1*);
    BacklaneStatusV1 (BACKLANE_CALL *push)(void* user, BacklaneGenerationHandleV1);
    BacklaneStatusV1 (BACKLANE_CALL *pop)(void* user);
} BacklaneFontServiceV1;
```

字型非同步載入：`request` 回傳控制代碼，`state` 回報 `QUEUED` / `READY` / `FAILED` / `STALE_DEVICE`；就緒後用 `push` / `pop` 在繪製中切換字型，資源未就緒時插件應降級繪製

### `backlane.texture`

- **ID**：`"backlane.texture"` · **版本** 1 · **capability** `ui-texture`

```c
typedef struct BacklaneTextureRequestV1 {
    uint32_t struct_size; uint32_t flags; BacklaneStringViewV1 relative_path;
    BacklaneByteSpanV1 encoded_bytes; uint32_t format;   // BacklaneTextureFormatV1
    uint32_t width; uint32_t height;                    // RGBA8 必填；编码格式解码时发现
    uint32_t reserved;
} BacklaneTextureRequestV1;
typedef struct BacklaneTextureStateV1 {
    uint32_t struct_size; uint32_t flags; uint32_t width, height;
    uint64_t device_generation; uint64_t byte_size;
} BacklaneTextureStateV1;
// BacklaneTextureFormatV1: AUTO=0, RGBA8=1
// BacklaneTextureStateFlagsV1: NONE=0, QUEUED=1<<0, READY=1<<1, FAILED=1<<2, STALE_DEVICE=1<<3

typedef struct BacklaneTextureServiceV1 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    BacklaneStatusV1 (BACKLANE_CALL *request)(
        void* user, const BacklaneTextureRequestV1* request, BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *release)(
        void* user, BacklaneGenerationHandleV1 handle);
    BacklaneStatusV1 (BACKLANE_CALL *state)(
        void* user, BacklaneGenerationHandleV1 handle, BacklaneTextureStateV1* state);
    BacklaneStatusV1 (BACKLANE_CALL *draw)(
        void* user, BacklaneGenerationHandleV1 handle, float width, float height,
        uint32_t tint_rgba);
    // Optional append-only: draws the texture on the foreground of the main viewport at
    // (x, y) in viewport pixels, above every window, like the backlane.ui overlay calls.
    // Valid only during on_draw.
    BacklaneStatusV1 (BACKLANE_CALL *draw_overlay)(
        void* user, BacklaneGenerationHandleV1 handle, float x, float y, float width,
        float height, uint32_t tint_rgba);
} BacklaneTextureServiceV1;
```

可從相對路徑或內嵌 `encoded_bytes` 請求紋理，`draw` 在目前視窗依尺寸與 tint 繪製，`draw_overlay` 是追加的選用欄位（先用 `struct_size` 確認），不需要視窗，把紋理畫在所有視窗之上，適合與 `overlay_*` 搭配的 HUD

### `backlane.texture.gpu`

- **ID**：`"backlane.texture.gpu"` · **版本** 1 · **capability** `ui-texture`

```c
typedef struct BacklaneGpuTextureServiceV1 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    BacklaneStatusV1 (BACKLANE_CALL *request_shared_d3d12)(
        void* user, uint64_t shared_nt_handle, uint32_t width, uint32_t height, uint32_t flags,
        BacklaneGenerationHandleV1* handle);
    // Optional append-only. Worker only: read one scoped texture into tightly
    // packed RGBA8. GPU copying is submitted by Render; waits and pixel copying
    // occur on Worker. Cancellation follows the plugin scope. The destination
    // must hold width * height * 4 bytes (maximum 2048 * 2048 * 4).
    BacklaneStatusV1 (BACKLANE_CALL *read_rgba8)(
        void* user, BacklaneGenerationHandleV1 handle, BacklaneMutableByteSpanV1 destination,
        uint32_t* width, uint32_t* height);
} BacklaneGpuTextureServiceV1;
typedef enum BacklaneGpuTextureFlagsV1 {
    BACKLANE_GPU_TEXTURE_V1_NONE = 0,
    BACKLANE_GPU_TEXTURE_V1_FORCE_OPAQUE = 1u << 0u,
    // Producer leaves this texture readable by both pixel and compute shaders.
    BACKLANE_GPU_TEXTURE_V1_ALL_SHADER_STAGES = 1u << 1u
} BacklaneGpuTextureFlagsV1;
```

匯入同一轉接器上的 D3D12 共用 NT 紋理控制代碼，不傳遞 UE 物件、COM 指標或 CPU 像素緩衝區
支援單層、單 mip、單取樣的 RGBA8/BGRA8 UNORM 或 TYPELESS 二維紋理；尺寸必須與請求一致
呼叫會複製借用的 NT 控制代碼，回傳後呼叫方可以關閉原控制代碼，宿主在 Render 域開啟資源並建立 SRV，
不回讀像素，不等待 GPU 完成；D3D11 後端或不相容資源透過紋理狀態回報 `FAILED`

生產者必須在宿主圖形佇列中保證寫入先於取樣，並在每次更新後將資源恢復到像素著色器可讀狀態
同一資源可持續更新，已匯入的紋理控制代碼和 SRV 可直接重用；跨佇列同步由生產者負責
`FORCE_OPAQUE` 將 SRV 的 alpha 分量對應為 1，適合引擎輸出 alpha 為 0
的模型預覽，回傳控制代碼屬於 `backlane.texture` 域，用其 `state` / `draw` / `release` 操作；未就緒時
查詢到 `QUEUED`，資源計入同一快取預算，描述符和資源依提交柵欄延遲銷毀，停止或重新載入由 Scope 撤銷
這是獨立的版本化服務，原 `BacklaneTextureServiceV1` 配置不變；使用方需要在 manifest 宣告服務相依

`read_rgba8` 是選用的 Worker 專用尾欄位：Render 提交 GPU 複製，Worker 等待並複製像素，取消跟隨插件 Scope，目標緩衝區必須容納 `width * height * 4` 位元組，上限為 `2048 * 2048 * 4`；呼叫前檢查 `struct_size`，`ALL_SHADER_STAGES` 要求生產者將資源保留為像素與計算著色器均可讀的狀態

### `backlane.input`

- **ID**：`"backlane.input"` · **版本** 1 · **capability** `input`

```c
typedef struct BacklaneInputSnapshotV1 {
    uint32_t struct_size; uint32_t modifiers;   // BacklaneInputModifiersV1
    uint64_t sequence; uint64_t timestamp_milliseconds;
    float mouse_x, mouse_y; int32_t mouse_wheel;
    uint32_t capture_flags;                     // BacklaneInputCaptureFlagsV1
    uint8_t keys[32]; uint8_t mouse_buttons; uint8_t reserved[7];
} BacklaneInputSnapshotV1;
typedef struct BacklaneHotkeySpecV1 {
    uint32_t struct_size; uint32_t modifiers; uint32_t virtual_key;
    uint32_t flags;                             // BacklaneHotkeyFlagsV1
    BacklaneStringViewV1 id;
} BacklaneHotkeySpecV1;
typedef void (BACKLANE_CALL *BacklaneHotkeyCallbackV1)(void* user,
    BacklaneGenerationHandleV1 hotkey, const BacklaneInputSnapshotV1* snapshot);

typedef struct BacklaneInputServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *snapshot)(void* user, BacklaneInputSnapshotV1*);
    BacklaneStatusV1 (BACKLANE_CALL *was_pressed)(void* user, uint32_t virtual_key, int32_t* pressed);
    BacklaneStatusV1 (BACKLANE_CALL *register_hotkey)(void* user, const BacklaneHotkeySpecV1*,
        BacklaneHotkeyCallbackV1 callback, void* callback_user, BacklaneGenerationHandleV1*);
    BacklaneStatusV1 (BACKLANE_CALL *release_hotkey)(void* user, BacklaneGenerationHandleV1);
    BacklaneStatusV1 (BACKLANE_CALL *capture_state)(void* user, uint32_t* capture_flags);
} BacklaneInputServiceV1;
```

標誌列舉：

```c
// BacklaneInputModifiersV1: NONE=0, SHIFT=1<<0, CONTROL=1<<1, ALT=1<<2, SUPER=1<<3
// BacklaneInputCaptureFlagsV1: NONE=0, MOUSE=1<<0, KEYBOARD=1<<1, TEXT=1<<2
// BacklaneHotkeyFlagsV1: NONE=0, ALLOW_EXTRA_MODIFIERS=1<<0,
//                       ALLOW_WHILE_UI_CAPTURED=1<<1, ONLY_WHILE_UI_CAPTURED=1<<2
```

`register_hotkey` 註冊熱鍵回呼；預設修飾鍵精確比對，可用標誌放寬，`capture_state` 回報 UI 是否正在捕捉滑鼠 / 鍵盤 / 文字

完整用法見 [`examples/hello_ui`](../../../examples/hello_ui/plugin.c)
