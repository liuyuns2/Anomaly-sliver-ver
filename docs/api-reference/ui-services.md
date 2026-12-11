# UI 服务

对应头文件：`services/ui.h`（`backlane.ui`）与 `services/ui_resources.h`（`window` / `font` / `texture` / `input`）。这些是宿主拥有的 C facade——**没有任何 ImGui 类型、context、allocator 或 draw-list 指针跨越 ABI**。通用约定见 [API 参考总览](README.md)。

## `backlane.ui`

- **ID**：`"backlane.ui"` · **版本** 1 · **capability** `ui`

`backlane.ui` 只发布 `BacklaneUiServiceV1`。窗口和控件调用仅在当前 `on_draw` 回调内有效；
`draw_screen_primitives` 也可在 `on_overlay` 中调用。`developer_mode_enabled` 还可在
`on_update` 中调用。

### 通用类型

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

`LINE` 的 `x/y` 和 `width/height` 分别是两个端点；矩形以 `x/y` 为左上角、`width/height`
为尺寸；圆以 `x/y` 为圆心、`width` 为半径。`thickness` 用于线和空心图形。

### 服务表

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

可选尾字段调用前必须检查 `struct_size`。`get_layout_metrics` 在 Draw 中读取当前内容区与缩放后的控件尺寸；`draw_screen_text` 使用插件窗口下方的背景绘制层。



| 函数 | 说明 |
| --- | --- |
| `set_next_window_size(w, h, condition)` | 设置下一个窗口尺寸 |
| `begin_window(title, open, flags)` / `end_window()` | 开始 / 结束窗口，返回是否展开 |
| `text` / `button` / `button_enabled` / `checkbox` / `slider_float` / `color_edit4` / `input_*` | 基础控件与有界输入 |
| `checkbox_square` | 可选的方形勾选框。勾选时将 `*value` 设为 1，取消勾选时设为 0。值变化时返回 1。调用前检查 `struct_size` 和函数指针 |
| `button_selected` | 可选的选中按钮，`selected` 非零时使用宿主强调色及对比文字，`enabled` 为零时禁用；标签在按钮宽度内换行，高度为零时自动适应；点击返回 1，选中状态由调用方保存；调用前检查 `struct_size` 和函数指针 |
| `same_line` / `set_cursor_pos_x` | 紧凑的内联控件和局部水平定位 |
| `text_link(label, url)` | 显示左键可点的文本链接；仅接受 `http://` 或 `https://`，点击后由宿主在绘制结束后请求默认浏览器打开 |
| `begin_child` / `begin_table` / `begin_menu` / `begin_popup_modal` 及对应 `end_*` | 作用域 UI 容器 |
| `begin_tab_bar` / `begin_tab_item` 及对应 `end_*` | 原生选项卡容器；只有 begin 返回 1 时才调用匹配的 end 函数 |
| `filter_match` / `frame_state` / `developer_mode_enabled` | 当前帧和会话状态查询 |
| `draw_entity_bbox` | 用 Unreal rotator 约定投影一个轴对齐世界盒并在前景绘制；仅当可见时返回 1 |
| `draw_entity_box3d` | 投影并绘制世界盒的全部 12 条棱 |
| `draw_entity_label` | 投影盒并在其 2D 边界上方绘制居中标签 |
| `draw_screen_primitives` | 一次提交一批位于插件窗口下方的屏幕空间线段、矩形或圆形；可在 `on_draw` 或 `on_overlay` 中调用 |

> [!NOTE]
> `draw_entity_*`（ESP 绘制）需要 `entity-esp` capability。它们仅为 ABI v1 兼容而保留；新插件应使用
> [`backlane.ue5.ahud`](ue5-services.md#backlaneue5ahud) 的 Game-thread 绘制回调。`Entity ESP` 已采用该路径。
> `BacklanePluginDescriptorV1::on_draw` 收到的 `ui` 就是 `BacklaneUiServiceV1*`。

相关枚举：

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

`begin_table` 的 `flags` 只接受 `BacklaneUiTableFlagsV1`。使用
`BACKLANE_UI_TABLE_V1_SIZING_FIXED_FIT` 让列宽贴合内容，而不是把同一行的列拉伸到可用宽度。
`same_line(0, spacing)` 可在相邻控件之间使用固定小间隔；`set_cursor_pos_x` 接受窗口本地 X 坐标。
服务表尾部字段必须先用 `struct_size` 检查后再调用，以兼容尚未提供这些可选控件的 V1 宿主。

`draw_screen_primitives` 是 append-only 的批量绘制入口。插件应先在自有缓冲区构造完整数组再调用一次；
宿主在调用期间复制绘制数据，不保留数组指针。图元位于插件窗口下方，因此菜单会正常遮住世界标记。
批量绘制比逐图元调用 AHUD `ProcessEvent` 更适合骨骼点、轨迹和大量调试标记；宿主或插件不支持
该字段时，应保留已有绘制路径作为降级。

需要在插件窗口关闭后继续显示的覆盖层应通过 `BacklanePluginDescriptorV1::on_overlay` 提交，而不是依赖
`on_draw`。`on_overlay` 不参与窗口显示状态，适合骨骼、轨迹和持续存在的调试标记。

`set_next_item_width(width)` 仅影响下一个输入或滑块。负值表示从当前内容区域右边缘保留的距离，例如 `-52` 为右侧标签保留 52 像素，数值输入框占用其余宽度；原生加减按钮保持正常尺寸。调用前检查 `struct_size` 和函数指针。`begin_child` 的 `BACKLANE_UI_CHILD_V1_AUTO_RESIZE_Y`（`1u << 5u`）让面板按实际内容计算高度；不要用占满剩余高度的子面板冒充内容高度。

### 前景叠加层与液态玻璃

`overlay_*` 是追加的可选字段，调用前用 `struct_size` 确认覆盖到 `overlay_text`；宿主只在八个函数都存在时发布这段尾部。它们只在 `on_draw` 内有效，不需要打开窗口，绘制在主视口的前景层（所有窗口之上），坐标为视口像素，原点在左上角。角度单位为弧度，0 指向右方，顺时针为正（屏幕 Y 轴向下）。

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

`overlay_glass` 绘制与管理界面相同的液态玻璃材质：先截取此刻已绘制的帧内容（包括之前的 overlay 调用），再画出带折射、高光边和阴影的圆角矩形；`rounding` 取短边一半即为圆或胶囊。玻璃渲染器不可用或开启"减少透明度"时绘制宿主的实色回退并返回 0。`THUMB` 是不模糊的放大水滴，应先画它再画其上的文字。每次调用都会截取一次背景，同一帧内应控制玻璃面的数量。

`overlay_glass_ring_sector` 用同一种液态玻璃画环形扇区，返回值同 `overlay_glass`；跨度 `angle_end - angle_start` 必须大于 0 且小于 π，`style->rounding` 圆化四个角，上限为环宽的一半。它在 `overlay_text` 之后单独追加，调用前需要再用 `struct_size` 确认。

`overlay_ring_sector` 填充 `inner_radius` 与 `outer_radius` 之间、`angle_start` 到 `angle_end` 的环形扇区；`overlay_text` / `overlay_measure_text` 的 `font_size` 为 0 时使用当前 Backlane UI 字体大小。

---

## UI 资源服务（`ui_resources.h`）

以下资源服务与 `backlane.input` 让插件拥有 scoped 的窗口、字体、纹理与输入，无需接触 ImGui 类型。所有 handle 绑定 generation。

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

宿主管理窗口的持久布局与可见性；`begin` / `end` 在 `on_draw` 内包围窗口内容。插件一旦注册
managed window，插件列表中的打开/隐藏状态就由同一 generation 下的窗口组统一驱动：关闭最后一个
窗口会把插件 UI 标记为隐藏，从插件列表重新打开时会恢复 `default_open` 窗口；如果没有窗口声明
`default_open`，宿主会恢复一个确定的回退窗口。隐藏窗口组会关闭全部窗口，重新打开已部分可见的
窗口组不会额外打开原本关闭的辅助窗口。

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

字体异步加载：`request` 返回句柄，`state` 报告 `QUEUED` / `READY` / `FAILED` / `STALE_DEVICE`；就绪后用 `push` / `pop` 在绘制中切换字体。资源未就绪时插件应降级绘制。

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

可从相对路径或内嵌 `encoded_bytes` 请求纹理，`draw` 在当前窗口按尺寸与 tint 绘制。`draw_overlay` 是追加的可选字段（先用 `struct_size` 确认），不需要窗口，把纹理画在所有窗口之上，适合与 `overlay_*` 搭配的 HUD。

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

导入同一适配器上的 D3D12 共享 NT 纹理句柄，不传递 UE 对象、COM 指针或 CPU 像素缓冲。
支持单层、单 mip、单采样的 RGBA8/BGRA8 UNORM 或 TYPELESS 二维纹理；尺寸必须与请求一致。
调用会复制借用的 NT 句柄，返回后调用方可以关闭原句柄。宿主在 Render 域打开资源并建立 SRV，
不回读像素，不等待 GPU 完成；D3D11 后端或不兼容资源通过纹理状态报告 `FAILED`。

生产者必须在宿主图形队列中保证写入先于采样，并在每次更新后将资源恢复到像素着色器可读状态。
同一资源可持续更新，已导入的纹理句柄和 SRV 可直接复用；跨队列同步由生产者负责。
`FORCE_OPAQUE` 将 SRV 的 alpha 分量映射为 1，适合引擎输出 alpha 为 0
的模型预览。返回句柄属于 `backlane.texture` 域，用其 `state` / `draw` / `release` 操作；未就绪时
查询到 `QUEUED`。资源计入同一缓存预算，描述符和资源按提交栅栏延迟销毁，停止或重载由 Scope 撤销。
这是独立的版本化服务，原 `BacklaneTextureServiceV1` 布局不变；使用方需要在 manifest 声明服务依赖。

`read_rgba8` 是可选的 Worker 专用尾字段：Render 提交 GPU 复制，Worker 等待并复制像素，取消跟随插件 Scope。目标缓冲必须容纳 `width * height * 4` 字节，上限为 `2048 * 2048 * 4`；调用前检查 `struct_size`。`ALL_SHADER_STAGES` 要求生产者将资源保留为像素与计算着色器均可读的状态。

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

标志枚举：

```c
// BacklaneInputModifiersV1: NONE=0, SHIFT=1<<0, CONTROL=1<<1, ALT=1<<2, SUPER=1<<3
// BacklaneInputCaptureFlagsV1: NONE=0, MOUSE=1<<0, KEYBOARD=1<<1, TEXT=1<<2
// BacklaneHotkeyFlagsV1: NONE=0, ALLOW_EXTRA_MODIFIERS=1<<0,
//                       ALLOW_WHILE_UI_CAPTURED=1<<1, ONLY_WHILE_UI_CAPTURED=1<<2
```

`register_hotkey` 注册热键回调；默认修饰键精确匹配，可用标志放宽。`capture_state` 报告 UI 是否正在捕获鼠标 / 键盘 / 文本。

完整用法见 [`examples/hello_ui`](../../examples/hello_ui/plugin.c)。
