#pragma once

#include "backlane/sdk/base.h"

#define BACKLANE_WINDOW_SERVICE_V1_ID "backlane.window"
#define BACKLANE_WINDOW_SERVICE_V1_VERSION 1u
#define BACKLANE_FONT_SERVICE_V1_ID "backlane.font"
#define BACKLANE_FONT_SERVICE_V1_VERSION 1u
#define BACKLANE_TEXTURE_SERVICE_V1_ID "backlane.texture"
#define BACKLANE_TEXTURE_SERVICE_V1_VERSION 1u
#define BACKLANE_GPU_TEXTURE_SERVICE_V1_ID "backlane.texture.gpu"
#define BACKLANE_GPU_TEXTURE_SERVICE_V1_VERSION 1u
#define BACKLANE_INPUT_SERVICE_V1_ID "backlane.input"
#define BACKLANE_INPUT_SERVICE_V1_VERSION 1u

#ifdef __cplusplus
extern "C" {
#endif

typedef enum BacklaneWindowFlagsV1 {
    BACKLANE_WINDOW_V1_NONE = 0,
    BACKLANE_WINDOW_V1_NO_SAVED_SETTINGS = 1u << 0u,
    BACKLANE_WINDOW_V1_NO_COLLAPSE = 1u << 1u
} BacklaneWindowFlagsV1;

typedef struct BacklaneWindowSpecV1 {
    uint32_t struct_size;
    uint32_t flags;
    BacklaneStringViewV1 id;
    BacklaneStringViewV1 title;
    float initial_width;
    float initial_height;
    float minimum_width;
    float minimum_height;
    float maximum_width;
    float maximum_height;
    int32_t default_open;
    uint32_t reserved;
} BacklaneWindowSpecV1;

typedef struct BacklaneWindowStateV1 {
    uint32_t struct_size;
    uint32_t flags;
    float width;
    float height;
    uint64_t ui_generation;
    int32_t open;
    uint32_t reserved;
} BacklaneWindowStateV1;

typedef enum BacklaneGlyphRangeV1 {
    BACKLANE_GLYPH_RANGE_V1_DEFAULT = 0,
    BACKLANE_GLYPH_RANGE_V1_LATIN = 1,
    BACKLANE_GLYPH_RANGE_V1_CYRILLIC = 2,
    BACKLANE_GLYPH_RANGE_V1_JAPANESE = 3,
    BACKLANE_GLYPH_RANGE_V1_CHINESE_FULL = 4,
    // The Basic Multilingual Plane private use area (U+E000..U+F8FF), where icon fonts
    // such as Material Symbols place their glyphs.
    BACKLANE_GLYPH_RANGE_V1_PRIVATE_USE = 5
} BacklaneGlyphRangeV1;

typedef struct BacklaneFontRequestV1 {
    uint32_t struct_size;
    uint32_t flags;
    BacklaneStringViewV1 relative_path;
    float size_pixels;
    uint32_t glyph_range;
    uint32_t reserved;
} BacklaneFontRequestV1;

typedef enum BacklaneFontStateFlagsV1 {
    BACKLANE_FONT_STATE_V1_NONE = 0,
    BACKLANE_FONT_STATE_V1_QUEUED = 1u << 0u,
    BACKLANE_FONT_STATE_V1_READY = 1u << 1u,
    BACKLANE_FONT_STATE_V1_FAILED = 1u << 2u,
    BACKLANE_FONT_STATE_V1_STALE_DEVICE = 1u << 3u
} BacklaneFontStateFlagsV1;

typedef struct BacklaneFontStateV1 {
    uint32_t struct_size;
    uint32_t flags;
    float effective_size_pixels;
    float scale;
    uint64_t device_generation;
    int32_t ready;
    uint32_t reserved;
} BacklaneFontStateV1;

typedef enum BacklaneTextureFormatV1 {
    BACKLANE_TEXTURE_FORMAT_V1_AUTO = 0,
    BACKLANE_TEXTURE_FORMAT_V1_RGBA8 = 1
} BacklaneTextureFormatV1;

typedef enum BacklaneTextureStateFlagsV1 {
    BACKLANE_TEXTURE_STATE_V1_NONE = 0,
    BACKLANE_TEXTURE_STATE_V1_QUEUED = 1u << 0u,
    BACKLANE_TEXTURE_STATE_V1_READY = 1u << 1u,
    BACKLANE_TEXTURE_STATE_V1_FAILED = 1u << 2u,
    BACKLANE_TEXTURE_STATE_V1_STALE_DEVICE = 1u << 3u
} BacklaneTextureStateFlagsV1;

typedef struct BacklaneTextureRequestV1 {
    uint32_t struct_size;
    uint32_t flags;
    BacklaneStringViewV1 relative_path;
    BacklaneByteSpanV1 encoded_bytes;
    uint32_t format;
    // Required for BACKLANE_TEXTURE_FORMAT_V1_RGBA8. Encoded formats discover
    // dimensions during decode and leave these fields zero.
    uint32_t width;
    uint32_t height;
    uint32_t reserved;
} BacklaneTextureRequestV1;

typedef struct BacklaneTextureStateV1 {
    uint32_t struct_size;
    uint32_t flags;
    uint32_t width;
    uint32_t height;
    uint64_t device_generation;
    uint64_t byte_size;
} BacklaneTextureStateV1;

typedef enum BacklaneInputModifiersV1 {
    BACKLANE_INPUT_MODIFIER_V1_NONE = 0,
    BACKLANE_INPUT_MODIFIER_V1_SHIFT = 1u << 0u,
    BACKLANE_INPUT_MODIFIER_V1_CONTROL = 1u << 1u,
    BACKLANE_INPUT_MODIFIER_V1_ALT = 1u << 2u,
    BACKLANE_INPUT_MODIFIER_V1_SUPER = 1u << 3u
} BacklaneInputModifiersV1;

typedef enum BacklaneInputCaptureFlagsV1 {
    BACKLANE_INPUT_CAPTURE_V1_NONE = 0,
    BACKLANE_INPUT_CAPTURE_V1_MOUSE = 1u << 0u,
    BACKLANE_INPUT_CAPTURE_V1_KEYBOARD = 1u << 1u,
    BACKLANE_INPUT_CAPTURE_V1_TEXT = 1u << 2u
} BacklaneInputCaptureFlagsV1;

typedef struct BacklaneInputSnapshotV1 {
    uint32_t struct_size;
    uint32_t modifiers;
    uint64_t sequence;
    uint64_t timestamp_milliseconds;
    float mouse_x;
    float mouse_y;
    int32_t mouse_wheel;
    uint32_t capture_flags;
    uint8_t keys[32];
    uint8_t mouse_buttons;
    uint8_t reserved[7];
} BacklaneInputSnapshotV1;

typedef struct BacklaneHotkeySpecV1 {
    uint32_t struct_size;
    uint32_t modifiers;
    uint32_t virtual_key;
    uint32_t flags;
    BacklaneStringViewV1 id;
} BacklaneHotkeySpecV1;

typedef enum BacklaneHotkeyFlagsV1 {
    BACKLANE_HOTKEY_V1_NONE = 0,
    // By default modifiers match exactly. This permits additional modifiers.
    BACKLANE_HOTKEY_V1_ALLOW_EXTRA_MODIFIERS = 1u << 0u,
    BACKLANE_HOTKEY_V1_ALLOW_WHILE_UI_CAPTURED = 1u << 1u,
    BACKLANE_HOTKEY_V1_ONLY_WHILE_UI_CAPTURED = 1u << 2u,
    // While the host UI is open, reserve matching key messages instead of forwarding them to the game.
    BACKLANE_HOTKEY_V1_CONSUME_GAME_INPUT = 1u << 3u
} BacklaneHotkeyFlagsV1;

typedef void (BACKLANE_CALL *BacklaneHotkeyCallbackV1)(
    void* user, BacklaneGenerationHandleV1 hotkey, const BacklaneInputSnapshotV1* snapshot);

typedef struct BacklaneWindowServiceV1 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    BacklaneStatusV1 (BACKLANE_CALL *register_window)(
        void* user, const BacklaneWindowSpecV1* spec, BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *release_window)(
        void* user, BacklaneGenerationHandleV1 handle);
    BacklaneStatusV1 (BACKLANE_CALL *set_open)(
        void* user, BacklaneGenerationHandleV1 handle, int32_t open);
    BacklaneStatusV1 (BACKLANE_CALL *toggle)(
        void* user, BacklaneGenerationHandleV1 handle);
    BacklaneStatusV1 (BACKLANE_CALL *state)(
        void* user, BacklaneGenerationHandleV1 handle, BacklaneWindowStateV1* state);
    BacklaneStatusV1 (BACKLANE_CALL *begin)(
        void* user, BacklaneGenerationHandleV1 handle, uint32_t flags, int32_t* visible);
    BacklaneStatusV1 (BACKLANE_CALL *end)(
        void* user, BacklaneGenerationHandleV1 handle);
} BacklaneWindowServiceV1;

typedef struct BacklaneFontServiceV1 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    BacklaneStatusV1 (BACKLANE_CALL *request)(
        void* user, const BacklaneFontRequestV1* request, BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *release)(
        void* user, BacklaneGenerationHandleV1 handle);
    BacklaneStatusV1 (BACKLANE_CALL *state)(
        void* user, BacklaneGenerationHandleV1 handle, BacklaneFontStateV1* state);
    BacklaneStatusV1 (BACKLANE_CALL *push)(
        void* user, BacklaneGenerationHandleV1 handle);
    BacklaneStatusV1 (BACKLANE_CALL *pop)(void* user);
} BacklaneFontServiceV1;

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

// Imports a shader-readable D3D12 texture on the current graphics
// adapter. No pixels cross the CPU and no GPU completion wait is performed.
// The producer must order writes before sampling on the host graphics queue,
// restoring the pixel-shader-readable state after every update. Cross-queue
// synchronization is the producer's responsibility. The Host duplicates the borrowed NT handle
// during this call, owns the imported texture until release, and retires GPU
// descriptors behind the submission fence. The returned handle belongs to the
// backlane.texture domain: use that service's state/draw/release functions.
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

typedef struct BacklaneInputServiceV1 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    BacklaneStatusV1 (BACKLANE_CALL *snapshot)(void* user, BacklaneInputSnapshotV1* snapshot);
    BacklaneStatusV1 (BACKLANE_CALL *was_pressed)(
        void* user, uint32_t virtual_key, int32_t* pressed);
    BacklaneStatusV1 (BACKLANE_CALL *register_hotkey)(
        void* user, const BacklaneHotkeySpecV1* spec, BacklaneHotkeyCallbackV1 callback,
        void* callback_user, BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *release_hotkey)(
        void* user, BacklaneGenerationHandleV1 handle);
    BacklaneStatusV1 (BACKLANE_CALL *capture_state)(void* user, uint32_t* capture_flags);
} BacklaneInputServiceV1;

#ifdef __cplusplus
}
#endif
