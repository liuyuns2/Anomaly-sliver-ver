#pragma once
#include "backlane/sdk/base.h"
#define BACKLANE_PLUGIN_STATE_SERVICE_V1_ID "backlane.plugin-state"
#define BACKLANE_PLUGIN_STATE_SERVICE_V1_VERSION 1u
#ifdef __cplusplus
extern "C" {
#endif
typedef struct BacklanePluginStateServiceV1 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    BacklaneStatusV1 (BACKLANE_CALL *directory)(void* user, char* destination, size_t* inout_size);
} BacklanePluginStateServiceV1;
#ifdef __cplusplus
}
#endif
