#pragma once
#include "backlane/sdk/base.h"
#define BACKLANE_CORE_SERVICE_V1_ID "backlane.core"
#define BACKLANE_CORE_SERVICE_V1_VERSION 1u
#ifdef __cplusplus
extern "C" {
#endif
typedef enum BacklaneCoreLogLevelV1 {
    BACKLANE_CORE_LOG_LEVEL_V1_TRACE = 0,
    BACKLANE_CORE_LOG_LEVEL_V1_INFO = 1,
    BACKLANE_CORE_LOG_LEVEL_V1_WARNING = 2,
    BACKLANE_CORE_LOG_LEVEL_V1_ERROR = 3
} BacklaneCoreLogLevelV1;

typedef struct BacklaneCoreServiceV1 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    void (BACKLANE_CALL *log)(void* user, uint32_t level, BacklaneStringViewV1 message);
    BacklaneStatusV1 (BACKLANE_CALL *read_memory)(void* user, uintptr_t address, BacklaneMutableByteSpanV1 destination);
    BacklaneStatusV1 (BACKLANE_CALL *write_memory)(void* user, uintptr_t address, BacklaneByteSpanV1 source);
    BacklaneStatusV1 (BACKLANE_CALL *plugin_directory)(void* user, char* destination, size_t* inout_size);
} BacklaneCoreServiceV1;
#ifdef __cplusplus
}
#endif
