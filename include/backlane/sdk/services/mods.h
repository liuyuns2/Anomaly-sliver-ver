#pragma once
#include "backlane/sdk/base.h"
#define BACKLANE_MODS_SERVICE_V1_ID "backlane.mods"
#define BACKLANE_MODS_SERVICE_V1_VERSION 1u
#ifdef __cplusplus
extern "C" {
#endif
typedef struct BacklaneModEntryV1 {
    uint32_t struct_size;
    uint32_t enabled;
    uint32_t disabled_files;
    uint32_t index_complete;
    BacklaneStringViewV1 key;
    BacklaneStringViewV1 name;
    // Comma-separated vehicle identifiers, derived from container paths; vehicle cleanup only.
    BacklaneStringViewV1 vehicles;
    BacklaneStringViewV1 analysis_error;
    // Optional tail: comma-separated classification identifiers from resource directories.
    // Presentation only; a shared group does not imply a conflict or support for cleanup.
    BacklaneStringViewV1 resource_groups;
    // Optional tail: the directory containing this mod, relative to ~mods, with '/' separators.
    // Empty for a mod directly under ~mods. Preserves the original folder name casing.
    BacklaneStringViewV1 parent_folder;
} BacklaneModEntryV1;
typedef int (BACKLANE_CALL *BacklaneModVisitorV1)(void* user, const BacklaneModEntryV1* entry);
typedef int (BACKLANE_CALL *BacklaneModAssetVisitorV1)(void* user, BacklaneStringViewV1 package_path);
typedef struct BacklaneModsServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    // Any thread, immutable process startup mode: 1 = compatibility, 0 = hot.
    uint32_t (BACKLANE_CALL *compatibility_mode)(void* user);
    // Lifecycle/Worker only. Visitors run synchronously without internal locks held;
    // all views expire on callback return. No callbacks are retained.
    BacklaneStatusV1 (BACKLANE_CALL *enumerate)(void* user, BacklaneModVisitorV1 visitor, void* visitor_user);
    // Writes the same settings as Launcher; enabling atomically disables conflicting mods unless the
    // selection is forced (`forceLoad`), when they stay enabled and engine read priority settles overlaps.
    // The runtime watcher applies the selection. OK is a saved choice, not proof of mounting/GC.
    BacklaneStatusV1 (BACKLANE_CALL *set_enabled)(void* user, BacklaneStringViewV1 key, uint32_t enabled);
    // Enumerates package paths from the complete index; fails if any container is unreadable.
    BacklaneStatusV1 (BACKLANE_CALL *assets)(void* user, BacklaneStringViewV1 key,
        BacklaneModAssetVisitorV1 visitor, void* visitor_user);
    // Worker only. Applies and verifies the effective selection. Conflicting mods keep their
    // current mounts and are reported in pak-mods.json; a forced selection mounts them instead and
    // reports them under `forcedConflicts`. Unrelated mods still synchronize.
    // A failed preflight or mount leaves other candidates eligible after safe cleanup.
    // A failure's status.message is valid until the next synchronize call on this thread.
    // Does not clear resident UObjects. Compatibility mode returns CONFLICT.
    // Hot mode also returns CONFLICT when selected scripts require world reload.
    BacklaneStatusV1 (BACKLANE_CALL *synchronize)(void* user);
    // Optional V1 tail. Worker: freezes a full-fidelity mount selection and visits
    // its package referencer closure. Returning zero cancels preparation. No UObject work.
    BacklaneStatusV1 (BACKLANE_CALL *prepare_world_reload)(void* user,
        BacklaneModAssetVisitorV1 visitor, void* visitor_user, BacklaneGenerationHandleV1* transaction);
    // Game only, after the requested old world has ended actors: swaps the prepared
    // containers without schema-retention overlays. Caller retires package names first.
    BacklaneStatusV1 (BACKLANE_CALL *commit_world_reload)(void* user, BacklaneGenerationHandleV1 transaction);
    // Any thread: releases an unused/completed transaction. After commit, subsequent
    // selection changes remain staged until the next full world reload in this process.
    BacklaneStatusV1 (BACKLANE_CALL *finish_world_reload)(void* user, BacklaneGenerationHandleV1 transaction);
} BacklaneModsServiceV1;
#ifdef __cplusplus
}
#endif
