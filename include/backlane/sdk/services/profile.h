#pragma once
#include "backlane/sdk/base.h"

#define BACKLANE_PROFILE_SERVICE_V1_ID "backlane.profile"
#define BACKLANE_PROFILE_SERVICE_V1_VERSION 1u

#ifdef __cplusplus
extern "C" {
#endif

// Reads profile/<relative_path> from this plugin's immutable package generation
// and validates plugin-profile.schema.json. Lifecycle/Worker only. The returned
// document is an backlane.json handle; inspect and release it through that service.
// Both services require the json capability. No paths outside profile/ are allowed.
typedef struct BacklaneProfileServiceV1 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    BacklaneStatusV1 (BACKLANE_CALL *load)(
        void* user, BacklaneStringViewV1 relative_path,
        BacklaneGenerationHandleV1* document);
} BacklaneProfileServiceV1;

#ifdef __cplusplus
}
#endif
