#pragma once
#include "backlane/sdk/base.h"
#include "backlane/sdk/services/ui.h"
#include "backlane/sdk/version.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct BacklaneHostApiV1 {
    uint32_t struct_size; uint16_t api_major; uint16_t api_minor; void* host_context;
    BacklaneAllocatorV1 allocator;
    BacklaneStatusV1 (BACKLANE_CALL *query_service)(void* host_context, BacklaneStringViewV1 service_id, uint32_t minimum_version, const void** service);
} BacklaneHostApiV1;
typedef void (BACKLANE_CALL *BacklanePluginRenderCallbackV1)(
    void* plugin_context, const BacklaneUiServiceV1* ui);
typedef struct BacklanePluginDescriptorV1 {
    uint32_t struct_size; uint16_t api_major; uint16_t api_minor;
    BacklaneStringViewV1 id; BacklaneStringViewV1 name; BacklaneStringViewV1 author; BacklaneStringViewV1 version;
    BacklaneStatusV1 (BACKLANE_CALL *on_load)(const BacklaneHostApiV1* host, void** plugin_context);
    BacklaneStatusV1 (BACKLANE_CALL *on_start)(void* plugin_context);
    BacklaneStatusV1 (BACKLANE_CALL *on_stop)(void* plugin_context, uint32_t deadline_milliseconds);
    void (BACKLANE_CALL *on_unload)(void* plugin_context);
    void (BACKLANE_CALL *on_update)(void* plugin_context, double delta_seconds);
    BacklanePluginRenderCallbackV1 on_draw;
    // Persistent game-window overlay. Runs every render frame while started,
    // including while the plugin catalog window is closed. Do not create UI
    // windows here; use draw_screen_primitives or other draw-only operations.
    BacklanePluginRenderCallbackV1 on_overlay;
} BacklanePluginDescriptorV1;
typedef BacklaneStatusV1 (BACKLANE_CALL *BacklanePluginEntryV1Fn)(BacklanePluginDescriptorV1* descriptor);
#ifdef __cplusplus
}
#endif
