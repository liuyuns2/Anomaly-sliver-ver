#pragma once

#include "backlane/sdk/base.h"

#define BACKLANE_LOCALIZATION_SERVICE_V1_ID "backlane.localization"
#define BACKLANE_LOCALIZATION_SERVICE_V1_VERSION 1u

#ifdef __cplusplus
extern "C" {
#endif

typedef struct BacklaneLocalizationServiceV1 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    BacklaneStatusV1 (BACKLANE_CALL *locale)(
        void* user, char* destination, size_t* inout_size);
    BacklaneStatusV1 (BACKLANE_CALL *translate)(
        void* user,
        BacklaneStringViewV1 key,
        BacklaneStringViewV1 english_fallback,
        const BacklaneStringViewV1* arguments,
        size_t argument_count,
        char* destination,
        size_t* inout_size);
} BacklaneLocalizationServiceV1;

#ifdef __cplusplus
}
#endif
