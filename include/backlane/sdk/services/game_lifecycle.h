#pragma once
#include "backlane/sdk/base.h"

#define BACKLANE_GAME_LIFECYCLE_SERVICE_V1_ID "backlane.game-lifecycle"
#define BACKLANE_GAME_LIFECYCLE_SERVICE_V1_VERSION 1u

#ifdef __cplusplus
extern "C" {
#endif

typedef BacklaneStatusV1 (BACKLANE_CALL *BacklaneGameStopCleanupV1)(void* user);

/* Scope-owned restoration of game state before plugin Stop/Unload. The host
 * freezes ordinary callbacks and drains their leases first, then
 * runs registered cleanups in reverse registration order on Game under a
 * lifecycle lease. No filesystem I/O is allowed in a cleanup. A failed cleanup
 * or deadline quarantines the generation; its DLL/context remain mapped.
 * callback_user must remain alive until unregister succeeds or on_unload.
 * Register during Load/Start, before making persistent game-state changes. */
typedef struct BacklaneGameLifecycleServiceV1 {
    uint32_t struct_size;
    uint32_t service_version;
    void* user;
    BacklaneStatusV1 (BACKLANE_CALL *register_stop_cleanup)(
        void* user, BacklaneGameStopCleanupV1 callback, void* callback_user,
        BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *unregister_stop_cleanup)(
        void* user, BacklaneGenerationHandleV1 handle);
} BacklaneGameLifecycleServiceV1;

#ifdef __cplusplus
}
#endif
