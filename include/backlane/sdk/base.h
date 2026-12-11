#pragma once

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32)
#define BACKLANE_CALL __cdecl
#if defined(__cplusplus)
#define BACKLANE_SDK_EXPORT extern "C" __declspec(dllexport)
#else
#define BACKLANE_SDK_EXPORT __declspec(dllexport)
#endif
#else
#define BACKLANE_CALL
#define BACKLANE_SDK_EXPORT
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct BacklaneStringViewV1 { const char* data; size_t size; } BacklaneStringViewV1;
typedef struct BacklaneByteSpanV1 { const uint8_t* data; size_t size; } BacklaneByteSpanV1;
typedef struct BacklaneMutableByteSpanV1 { uint8_t* data; size_t size; } BacklaneMutableByteSpanV1;

typedef enum BacklaneStatusCodeV1 {
    BACKLANE_STATUS_V1_OK = 0,
    BACKLANE_STATUS_V1_INVALID_ARGUMENT = 1,
    BACKLANE_STATUS_V1_UNAVAILABLE = 2,
    BACKLANE_STATUS_V1_NOT_FOUND = 3,
    BACKLANE_STATUS_V1_BUFFER_TOO_SMALL = 4,
    BACKLANE_STATUS_V1_FAILED = 5,
    BACKLANE_STATUS_V1_TIMEOUT = 6,
    BACKLANE_STATUS_V1_PERMISSION_DENIED = 7,
    BACKLANE_STATUS_V1_CONFLICT = 8,
    BACKLANE_STATUS_V1_CANCELLED = 9
} BacklaneStatusCodeV1;

typedef struct BacklaneStatusV1 {
    uint32_t code;
    uint32_t reserved;
    BacklaneStringViewV1 message;
} BacklaneStatusV1;

typedef struct BacklaneAllocatorV1 {
    uint32_t struct_size;
    uint32_t reserved;
    void* user;
    void* (BACKLANE_CALL *allocate)(void* user, size_t size, size_t alignment);
    void* (BACKLANE_CALL *reallocate)(void* user, void* memory, size_t size, size_t alignment);
    void (BACKLANE_CALL *release)(void* user, void* memory, size_t alignment);
} BacklaneAllocatorV1;

typedef struct BacklaneGenerationHandleV1 { uint64_t id; uint64_t generation; } BacklaneGenerationHandleV1;
typedef enum BacklaneFeatureStateV1 {
    BACKLANE_FEATURE_V1_UNAVAILABLE = 0,
    BACKLANE_FEATURE_V1_AVAILABLE = 1
} BacklaneFeatureStateV1;

#ifdef __cplusplus
}
#endif
