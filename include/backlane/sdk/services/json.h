#pragma once
#include "backlane/sdk/base.h"

#define BACKLANE_JSON_SERVICE_V1_ID "backlane.json"
#define BACKLANE_JSON_SERVICE_V1_VERSION 1u

#ifdef __cplusplus
extern "C" {
#endif

typedef enum BacklaneJsonKindV1 {
    BACKLANE_JSON_V1_NULL = 0,
    BACKLANE_JSON_V1_BOOLEAN = 1,
    BACKLANE_JSON_V1_NUMBER = 2,
    BACKLANE_JSON_V1_STRING = 3,
    BACKLANE_JSON_V1_ARRAY = 4,
    BACKLANE_JSON_V1_OBJECT = 5
} BacklaneJsonKindV1;

// A lightweight, plugin-scoped DOM over nlohmann/json. Every handle returned by
// parse, array_item, and object_find is owned by the plugin scope and must be
// released before the DLL is unloaded. Handle tokens are invalidated when the
// owning plugin generation stops.
typedef struct BacklaneJsonServiceV1 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    BacklaneStatusV1 (BACKLANE_CALL *parse)(
        void* user, BacklaneStringViewV1 document,
        BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *release)(
        void* user, BacklaneGenerationHandleV1 handle);
    BacklaneStatusV1 (BACKLANE_CALL *kind)(
        void* user, BacklaneGenerationHandleV1 handle, uint32_t* kind);
    BacklaneStatusV1 (BACKLANE_CALL *boolean_value)(
        void* user, BacklaneGenerationHandleV1 handle, int32_t* value);
    BacklaneStatusV1 (BACKLANE_CALL *number_value)(
        void* user, BacklaneGenerationHandleV1 handle, double* value);
    BacklaneStatusV1 (BACKLANE_CALL *string_value)(
        void* user, BacklaneGenerationHandleV1 handle,
        char* destination, size_t* inout_size);
    BacklaneStatusV1 (BACKLANE_CALL *array_size)(
        void* user, BacklaneGenerationHandleV1 handle, size_t* size);
    BacklaneStatusV1 (BACKLANE_CALL *array_item)(
        void* user, BacklaneGenerationHandleV1 handle, size_t index,
        BacklaneGenerationHandleV1* child);
    BacklaneStatusV1 (BACKLANE_CALL *object_size)(
        void* user, BacklaneGenerationHandleV1 handle, size_t* size);
    BacklaneStatusV1 (BACKLANE_CALL *object_key_at)(
        void* user, BacklaneGenerationHandleV1 handle, size_t index,
        char* destination, size_t* inout_size);
    BacklaneStatusV1 (BACKLANE_CALL *object_find)(
        void* user, BacklaneGenerationHandleV1 handle, BacklaneStringViewV1 key,
        BacklaneGenerationHandleV1* child);
    BacklaneStatusV1 (BACKLANE_CALL *serialize)(
        void* user, BacklaneGenerationHandleV1 handle,
        char* destination, size_t* inout_size);
} BacklaneJsonServiceV1;

#ifdef __cplusplus
}
#endif
