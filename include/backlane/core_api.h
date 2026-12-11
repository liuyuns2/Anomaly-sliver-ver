#pragma once

#include <Windows.h>

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BACKLANE_BOOTSTRAP_ABI_VERSION 1u
#define BACKLANE_RUNTIME_STATE_INFO_VERSION 1u

#define BACKLANE_CORE_START_ENTRY "BacklaneStart"
#define BACKLANE_CORE_MANUAL_MAP_CXX_THROW_ENTRY "BacklaneManualMapCxxThrow"
#define BACKLANE_CORE_REQUEST_STOP_ENTRY "BacklaneRequestStop"
#define BACKLANE_CORE_GET_STATE_ENTRY "BacklaneGetState"
#define BACKLANE_CORE_WAIT_FOR_STOP_ENTRY "BacklaneWaitForStop"

typedef uint32_t BacklaneBootstrapType;
enum {
    BACKLANE_BOOTSTRAP_TYPE_UNKNOWN = 0u,
    BACKLANE_BOOTSTRAP_TYPE_DWMAPI_PROXY = 1u,
    BACKLANE_BOOTSTRAP_TYPE_EXTERNAL = 2u
};

typedef uint32_t BacklaneRuntimeState;
enum {
    BACKLANE_RUNTIME_STATE_DORMANT = 0u,
    BACKLANE_RUNTIME_STATE_BOOTSTRAPPING = 1u,
    BACKLANE_RUNTIME_STATE_STARTING_BLOCKING_SERVICES = 2u,
    BACKLANE_RUNTIME_STATE_STARTING_ASYNC_SERVICES = 3u,
    BACKLANE_RUNTIME_STATE_AWAITING_GAME_READINESS = 4u,
    BACKLANE_RUNTIME_STATE_RUNNING = 5u,
    BACKLANE_RUNTIME_STATE_STOP_REQUESTED = 6u,
    BACKLANE_RUNTIME_STATE_STOPPING_PLUGINS = 7u,
    BACKLANE_RUNTIME_STATE_STOPPING_SERVICES = 8u,
    BACKLANE_RUNTIME_STATE_FAILED = 9u,
    BACKLANE_RUNTIME_STATE_STOPPED = 10u
};

typedef struct BacklaneStartInfo {
    uint32_t struct_size;
    uint32_t bootstrap_abi_version;
    BacklaneBootstrapType bootstrap_type;
    uint32_t flags;
    HMODULE bootstrap_module;
    HMODULE game_module;
    const WCHAR* runtime_root;
    const WCHAR* log_directory;
    HANDLE external_stop_event;
} BacklaneStartInfo;

#define BACKLANE_START_INFO_V1_SIZE 56u

typedef struct BacklaneRuntimeStateInfo {
    uint32_t struct_size;
    uint32_t state_info_version;
    BacklaneRuntimeState state;
    uint32_t last_error;
    uint64_t session_generation;
} BacklaneRuntimeStateInfo;

#define BACKLANE_RUNTIME_STATE_INFO_V1_SIZE 24u

typedef DWORD(WINAPI* BacklaneStartFn)(const BacklaneStartInfo* start_info);
typedef DWORD(WINAPI* BacklaneRequestStopFn)(void);
typedef DWORD(WINAPI* BacklaneGetStateFn)(BacklaneRuntimeStateInfo* state_info);
typedef DWORD(WINAPI* BacklaneWaitForStopFn)(DWORD timeout_ms);

#ifdef __cplusplus
}
#endif
