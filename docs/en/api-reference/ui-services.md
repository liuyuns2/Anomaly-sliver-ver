# UI services

Headers: `services/ui.h` (`backlane.ui`) and `services/ui_resources.h` (`window` / `font` / `texture` / `input`). These are host-owned C facades — **no ImGui type, context, allocator or draw-list pointer ever crosses the ABI**. For the shared conventions, see the [API reference overview](README.md).

## `backlane.ui`

- **ID**: `"backlane.ui"` · **Version** 1 · **capability** `ui`

`backlane.ui` publishes only `BacklaneUiServiceV1`. Window and widget calls are valid only inside the
current `on_draw` callback; `draw_screen_primitives` is also valid in `on_overlay`.
`developer_mode_enabled` can also be called from `on_update`.

### Common types

```c
#define BACKLANE_RGBA_V1(r, g, b, a) /* packs into uint32_t (R in the low bits) */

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

For `LINE`, `x/y` and `width/height` are its two endpoints. A rectangle uses `x/y` as its top-left
corner and `width/height` as its size. A circle uses `x/y` as its centre and `width` as its radius.
`thickness` applies to lines and outlined shapes.

### Service table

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

Optional tail fields require a `struct_size` check. The `overlay_*` calls draw on the foreground layer even when the plugin window is hidden under `ui-overlay`. `get_layout_metrics` reports the active content area and scaled widget geometry during Draw; `draw_screen_text` uses the background layer below plugin windows.



| Function | Description |
| --- | --- |
| `set_next_window_size(w, h, condition)` | Sets the size of the next window |
| `begin_window(title, open, flags)` / `end_window()` | Begins / ends a window, returns whether it is expanded |
| `text` / `button` / `button_enabled` / `checkbox` / `slider_float` / `color_edit4` / `input_*` | Basic widgets and bounded input |
| `checkbox_square` | Optional square check box. Sets `*value` to 1 when checked or 0 when cleared and returns 1 when the value changes. Check `struct_size` and the function pointer before calling |
| `same_line` / `set_cursor_pos_x` | Compact inline widgets and local horizontal positioning |
| `text_link(label, url)` | Shows a left-clickable text link; accepts only `http://` or `https://`, and after the click the host requests the default browser once drawing has finished |
| `begin_child` / `begin_table` / `begin_menu` / `begin_popup_modal` and the matching `end_*` | Scoped UI containers |
| `begin_tab_bar` / `begin_tab_item` and the matching `end_*` | Native tab containers; call the matching end function only when begin returned 1 |
| `filter_match` / `frame_state` / `developer_mode_enabled` | Current frame and session state queries |
| `draw_entity_bbox` | Projects an axis-aligned world box using the Unreal rotator convention and draws it in the foreground; returns 1 only when it is visible |
| `draw_entity_box3d` | Projects and draws all 12 edges of a world box |
| `draw_entity_label` | Projects the box and draws a centered label above its 2D bounds |
| `draw_screen_primitives` | Submits screen-space lines, rectangles, or circles below plugin windows; valid inside `on_draw` or `on_overlay` |

> [!NOTE]
> `draw_entity_*` (ESP drawing) requires the `entity-esp` capability. They are kept only for ABI v1 compatibility; new plugins should use the Game-thread draw callbacks of [`backlane.ue5.ahud`](ue5-services.md#backlaneue5ahud). `Entity ESP` already follows that path. The `ui` that `BacklanePluginDescriptorV1::on_draw` receives is an `BacklaneUiServiceV1*`.

Related enums:

```c
typedef enum BacklaneUiFrameStateV1 {   // bits of the frame_state() return value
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

`begin_table` accepts only `BacklaneUiTableFlagsV1` in `flags`. Use `BACKLANE_UI_TABLE_V1_SIZING_FIXED_FIT` to fit column widths to their content instead of stretching the columns of one row to the available width. `same_line(0, spacing)` gives a fixed small gap between adjacent widgets; `set_cursor_pos_x` takes a window-local X coordinate. Check the trailing fields of the service table with `struct_size` before calling them, so the plugin stays compatible with V1 hosts that do not yet provide these optional widgets.

`set_next_item_width(width)` affects only the next input or slider. A negative width reserves space from the current content region right edge; for example, `-52` leaves 52 pixels for the label while the input fills the rest. Native step buttons keep their normal size. Check `struct_size` and the callback before use. `begin_child` accepts `BACKLANE_UI_CHILD_V1_AUTO_RESIZE_Y` (`1u << 5u`) to size its height to actual content rather than filling the remaining height.

`draw_screen_primitives` is an append-only batch drawing entry point. Build the complete array in
plugin-owned storage and submit it once; the host copies the drawing data during the call and does not
retain the array pointer. The primitives render below plugin windows, so menus occlude world markers as
they do on the AHUD path. Batched drawing avoids one AHUD `ProcessEvent` per primitive and is better
suited to skeletons, trails, and large debug overlays. Keep the existing drawing path as a fallback
when either the host or plugin does not advertise this field.

An overlay that must remain visible after its plugin window closes should submit from
`BacklanePluginDescriptorV1::on_overlay`, not `on_draw`. `on_overlay` is independent of catalog-window
visibility and is intended for persistent skeletons, trails, and debug markers.

---

## UI resource services (`ui_resources.h`)

The following three resource services plus `backlane.input` give plugins scoped access to windows, fonts, textures and input without touching ImGui types. All handles are bound to a generation.

### `backlane.window`

- **ID**: `"backlane.window"` · **Version** 1 · **capability** `ui-window`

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

The host manages a window's persistent layout and visibility; `begin` / `end` surround the window content inside `on_draw`. Once a plugin registers a managed window, the open/hidden state in the plugin catalog is driven as one window group under the same generation: closing the last window marks the plugin UI as hidden, and reopening it from the plugin catalog restores the `default_open` window; if no window declares `default_open`, the host restores a deterministic fallback window. Hiding the window group closes every window, and reopening a partially visible window group does not additionally open auxiliary windows that were originally closed.

### `backlane.font`

- **ID**: `"backlane.font"` · **Version** 1 · **capability** `ui-font`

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
// BacklaneGlyphRangeV1: DEFAULT=0, LATIN=1, CYRILLIC=2, JAPANESE=3, CHINESE_FULL=4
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

Fonts load asynchronously: `request` returns a handle, `state` reports `QUEUED` / `READY` / `FAILED` / `STALE_DEVICE`; once the font is ready, switch fonts during drawing with `push` / `pop`. While a resource is not ready, the plugin should degrade its drawing.

### `backlane.texture`

- **ID**: `"backlane.texture"` · **Version** 1 · **capability** `ui-texture`

```c
typedef struct BacklaneTextureRequestV1 {
    uint32_t struct_size; uint32_t flags; BacklaneStringViewV1 relative_path;
    BacklaneByteSpanV1 encoded_bytes; uint32_t format;   // BacklaneTextureFormatV1
    uint32_t width; uint32_t height;                    // required for RGBA8; discovered while decoding encoded formats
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

You can request a texture from a relative path or from embedded `encoded_bytes`; `draw` draws it in the current window at the given size and tint.

### `backlane.texture.gpu`

- **ID**: `"backlane.texture.gpu"` · **Version** 1 · **capability** `ui-texture`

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

Imports a D3D12 shared NT texture handle from the same adapter, without exposing
UE objects, COM pointers or CPU pixel buffers. The resource must be a single-layer,
single-mip, single-sample RGBA8/BGRA8 UNORM or TYPELESS 2D texture whose dimensions
match the request.

The host duplicates the borrowed NT handle before returning. It opens the resource
and creates its SRV in the Render domain, without reading pixels back or waiting
for GPU completion. D3D11 backends and incompatible resources report `FAILED`.

The producer must order writes before sampling on the host graphics queue and
return the resource to a pixel-shader-readable state after every update.
Cross-queue synchronization belongs to the producer. `FORCE_OPAQUE` maps sampled
alpha to 1 for engine previews whose output alpha is zero.

The returned handle belongs to `backlane.texture`; use its `state`, `draw` and
`release` functions. Imports initially report `QUEUED`, share the texture cache
budget, retire resources after submission fences and are revoked by Scope at
stop or reload. This independently versioned service does not change the original
`BacklaneTextureServiceV1` layout; declare its service dependency in the Manifest.

`read_rgba8` is an optional Worker-only field. Render submits the GPU copy; waiting and pixel copying occur on Worker and cancellation follows the plugin Scope. The destination must hold `width * height * 4` bytes, up to `2048 * 2048 * 4`. Check `struct_size` before use. `ALL_SHADER_STAGES` requires the producer to leave the texture readable by pixel and compute shaders.

### `backlane.input`

- **ID**: `"backlane.input"` · **Version** 1 · **capability** `input`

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

Flag enums:

```c
// BacklaneInputModifiersV1: NONE=0, SHIFT=1<<0, CONTROL=1<<1, ALT=1<<2, SUPER=1<<3
// BacklaneInputCaptureFlagsV1: NONE=0, MOUSE=1<<0, KEYBOARD=1<<1, TEXT=1<<2
// BacklaneHotkeyFlagsV1: NONE=0, ALLOW_EXTRA_MODIFIERS=1<<0,
//                       ALLOW_WHILE_UI_CAPTURED=1<<1, ONLY_WHILE_UI_CAPTURED=1<<2
```

`register_hotkey` registers a hotkey callback; modifiers match exactly by default, and the flags can relax that. `capture_state` reports whether the UI is currently capturing the mouse / keyboard / text.

For complete usage, see [`examples/hello_ui`](../../../examples/hello_ui/plugin.c).
