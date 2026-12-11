#pragma once
#include "backlane/sdk/base.h"
#define BACKLANE_UE5_BUILD_SERVICE_V1_ID "backlane.ue5.build"
#define BACKLANE_UE5_BUILD_SERVICE_V1_VERSION 1u
#define BACKLANE_UE5_AHUD_SERVICE_V1_ID "backlane.ue5.ahud"
#define BACKLANE_UE5_AHUD_SERVICE_V1_VERSION 1u
#define BACKLANE_UE5_FRAMEWORK_SERVICE_V1_ID "backlane.ue5.framework"
#define BACKLANE_UE5_FRAMEWORK_SERVICE_V1_VERSION 1u
#define BACKLANE_UE5_PROCESS_EVENT_SERVICE_V1_ID "backlane.ue5.process-event"
#define BACKLANE_UE5_PROCESS_EVENT_SERVICE_V1_VERSION 1u
#define BACKLANE_UE5_NAMES_SERVICE_V1_ID "backlane.ue5.names"
// Version 2 adds find_utf8, which resolves a name to the id it is registered
// under. Consumers read it through the struct size they were handed.
#define BACKLANE_UE5_NAMES_SERVICE_V1_VERSION 2u
#define BACKLANE_UE5_OBJECTS_SERVICE_V1_ID "backlane.ue5.objects"
#define BACKLANE_UE5_OBJECTS_SERVICE_V1_VERSION 1u
#define BACKLANE_UE5_OBJECT_HANDLE_INDEX(handle) ((uint32_t)((handle).id) - 1u)
#define BACKLANE_UE5_OBJECT_HANDLE_SERIAL(handle) ((uint32_t)((handle).id >> 32u))
#define BACKLANE_UE5_WORLD_SERVICE_V1_ID "backlane.ue5.world"
#define BACKLANE_UE5_WORLD_SERVICE_V1_VERSION 1u
#ifdef __cplusplus
extern "C" {
#endif
typedef struct BacklaneUe5BuildServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *build_id)(void* user, char* destination, size_t* inout_size);
    BacklaneStatusV1 (BACKLANE_CALL *profile_hash)(void* user, char* destination, size_t* inout_size);
    uint32_t (BACKLANE_CALL *feature_state)(void* user, BacklaneStringViewV1 feature_id);
} BacklaneUe5BuildServiceV1;
typedef enum BacklaneUe5AhudFrameFlagsV1 {
    BACKLANE_UE5_AHUD_FRAME_V1_NONE = 0
} BacklaneUe5AhudFrameFlagsV1;
typedef struct BacklaneUe5AhudFrameV1 {
    uint32_t struct_size; uint32_t flags; void* user;
    uint32_t viewport_width; uint32_t viewport_height;
    int (BACKLANE_CALL *project)(
        void* user, const double world[3], float screen[2], double* depth);
    int (BACKLANE_CALL *measure_text)(
        void* user, BacklaneStringViewV1 text, float scale, float* width, float* height);
    int (BACKLANE_CALL *draw_text)(
        void* user, BacklaneStringViewV1 text, float x, float y,
        uint32_t color_rgba, float scale);
    int (BACKLANE_CALL *draw_line)(
        void* user, float start_x, float start_y, float end_x, float end_y,
        uint32_t color_rgba, float thickness);
    int (BACKLANE_CALL *draw_rect)(
        void* user, float x, float y, float width, float height,
        uint32_t color_rgba);
} BacklaneUe5AhudFrameV1;
// Calls to the same subscribed endpoint are serialized on the UE Game thread.
// The frame and every function in it are valid only until the callback returns.
typedef void (BACKLANE_CALL *BacklaneUe5AhudDrawCallbackV1)(
    void* user, const BacklaneUe5AhudFrameV1* frame);
typedef struct BacklaneUe5AhudServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *subscribe)(
        void* user, BacklaneUe5AhudDrawCallbackV1 callback, void* callback_user,
        BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *unsubscribe)(
        void* user, BacklaneGenerationHandleV1 handle);
} BacklaneUe5AhudServiceV1;
// A successful unsubscribe prevents future callback admission and normally
// drains an already-entered callback before returning. Self-unsubscribe from
// that callback only closes future admission; callback_user must remain valid
// until the current callback returns.
typedef struct BacklaneUe5FrameworkServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    uint32_t (BACKLANE_CALL *game_thread_id)(void* user);
    uint64_t (BACKLANE_CALL *tick_sequence)(void* user);
    int (BACKLANE_CALL *is_game_thread)(void* user);
} BacklaneUe5FrameworkServiceV1;
// One host UObject::ProcessEvent hook fans out to all subscribers. Subscribers
// run serially on the UE Game thread before the original function. The
// parameter buffer is valid only for the duration of the callback, may be null
// for a zero-parameter function, and may be adjusted in place.
typedef void (BACKLANE_CALL *BacklaneUe5ProcessEventCallbackV1)(
    void* user, uintptr_t object, uintptr_t function, void* parameters);
typedef struct BacklaneUe5ProcessEventServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *subscribe)(
        void* user, BacklaneUe5ProcessEventCallbackV1 callback,
        void* callback_user, BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *unsubscribe)(
        void* user, BacklaneGenerationHandleV1 handle);
    // Appended V1 extension; check struct_size before reading invoke.
    // Synchronous, Game thread only. Handles use the ue5.objects domain, not
    // ue5.world snapshot identities. Object handles from this service
    // also produces compatible receiver handles.
    // parameters is a caller-owned in/out buffer with capacity >= UFunction::ParmsSize;
    // out/return fields are available on return. Null is valid for zero-parameter calls.
    // The caller supplies an actual UFunction, compatible receiver and initialized UE values.
    // No function allowlist, parameter schema matching, or FunctionFlags rewriting.
    BacklaneStatusV1 (BACKLANE_CALL *invoke)(
        void* user, BacklaneGenerationHandleV1 object,
        BacklaneGenerationHandleV1 function, void* parameters, size_t parameter_size);
} BacklaneUe5ProcessEventServiceV1;
typedef struct BacklaneUe5NamesServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *resolve_utf8)(void* user, uint32_t name_id, char* destination, size_t* inout_size);
    // Resolves an in-process UE FText value to UTF-8. The address is valid only
    // for the current Game-thread snapshot and is never retained by the Host.
    // Reads Profile-validated cached display text or loaded string-table source
    // text. Unsupported history returns NOT_FOUND; no UE text function is called.
    BacklaneStatusV1 (BACKLANE_CALL *resolve_ftext_utf8)(
        void* user, uintptr_t ftext_address, char* destination, size_t* inout_size);
    // Resolves a UTF-8 name to the id it is registered under in this process. The
    // id an FName carries is assigned as names are registered, so it differs from
    // run to run and cannot be recorded; a type whose name is known can only be
    // named again by asking for it. The pool is searched from its newest entries
    // backwards, so a name registered late -- which every reflected type is --
    // is found within the first few blocks. Returns NOT_FOUND when no entry in
    // the pool spells the name.
    BacklaneStatusV1 (BACKLANE_CALL *find_utf8)(
        void* user, BacklaneStringViewV1 name, uint32_t* name_id);
} BacklaneUe5NamesServiceV1;
typedef struct BacklaneUe5ObjectSnapshotV1 {
    uint32_t struct_size; uint32_t reserved; BacklaneGenerationHandleV1 handle; uint32_t name_id; uint32_t flags;
} BacklaneUe5ObjectSnapshotV1;
typedef struct BacklaneUe5ObjectsServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    uint64_t (BACKLANE_CALL *generation)(void* user);
    uint32_t (BACKLANE_CALL *count)(void* user);
    BacklaneStatusV1 (BACKLANE_CALL *snapshot_at)(void* user, uint32_t index, BacklaneUe5ObjectSnapshotV1* snapshot);
    BacklaneStatusV1 (BACKLANE_CALL *snapshot_by_handle)(void* user, BacklaneGenerationHandleV1 handle, BacklaneUe5ObjectSnapshotV1* snapshot);
    BacklaneStatusV1 (BACKLANE_CALL *find_exact)(void* user, BacklaneStringViewV1 path, BacklaneGenerationHandleV1* handle);
} BacklaneUe5ObjectsServiceV1;
typedef struct BacklaneUe5WorldSnapshotV1 {
    uint32_t struct_size; uint32_t reserved; BacklaneGenerationHandleV1 handle; uint64_t change_sequence; uint32_t name_id; uint32_t flags;
} BacklaneUe5WorldSnapshotV1;
typedef struct BacklaneUe5WorldServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *current)(void* user, BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *snapshot)(void* user, BacklaneGenerationHandleV1 handle, BacklaneUe5WorldSnapshotV1* snapshot);
} BacklaneUe5WorldServiceV1;

#define BACKLANE_UE5_STREAMING_SOURCE_SERVICE_V1_ID "backlane.ue5.streaming-source"
#define BACKLANE_UE5_STREAMING_SOURCE_SERVICE_V1_VERSION 1u
#define BACKLANE_UE5_STREAMING_SOURCE_DURATION_V1_UNTIL_CLEARED 0u
// Redirects world streaming: while an override is active the local player controller's
// streaming source is evaluated at the requested position instead of at the pawn, which
// makes that area load before anything is moved there. The Host owns the single
// process-wide streaming-source hook, so any number of consumers share it. Consumers share
// one override slot, so the most recent request wins until it expires or is cleared.
typedef enum BacklaneUe5StreamingSourceOverrideFlagsV1 {
    BACKLANE_UE5_STREAMING_SOURCE_OVERRIDE_V1_NONE = 0,
    // Also redirect the streaming source rotation, as a free camera following the view does.
    BACKLANE_UE5_STREAMING_SOURCE_OVERRIDE_V1_ROTATION = 1
} BacklaneUe5StreamingSourceOverrideFlagsV1;
typedef struct BacklaneUe5StreamingSourceOverrideV1 {
    uint32_t struct_size; uint32_t flags;
    double position[3];
    // Used only with BACKLANE_UE5_STREAMING_SOURCE_OVERRIDE_V1_ROTATION.
    double rotation[3];
    // BACKLANE_UE5_STREAMING_SOURCE_DURATION_V1_UNTIL_CLEARED keeps the override until
    // clear_override. Any other value expires it that many milliseconds after the call,
    // which bounds the request even when the consumer never clears it.
    uint32_t duration_milliseconds; uint32_t reserved;
} BacklaneUe5StreamingSourceOverrideV1;
typedef struct BacklaneUe5StreamingSourceServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    // Valid only from the Game callback domain. Returns UNAVAILABLE when the active
    // Profile does not carry a validated streaming source, and INVALID_ARGUMENT when the
    // position is not finite.
    BacklaneStatusV1 (BACKLANE_CALL *set_override)(void* user, const BacklaneUe5StreamingSourceOverrideV1* request);
    BacklaneStatusV1 (BACKLANE_CALL *clear_override)(void* user);
} BacklaneUe5StreamingSourceServiceV1;

#define BACKLANE_UE5_ASSETS_SERVICE_V1_ID "backlane.ue5.assets"
#define BACKLANE_UE5_ASSETS_SERVICE_V1_VERSION 1u
// Synchronous visitors run on the calling Worker and are never retained. Views
// expire when the visitor returns. Return zero to cancel enumeration; on any
// non-OK status discard the partial result. No UObject is exposed or loaded by
// class enumeration.
typedef int (BACKLANE_CALL *BacklaneUe5AssetClassVisitorV1)(void* user, BacklaneStringViewV1 path);
typedef int (BACKLANE_CALL *BacklaneUe5StringTableVisitorV1)(
    void* user, BacklaneStringViewV1 key, BacklaneStringViewV1 source_string);
typedef struct BacklaneUe5AssetsServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    // Game only: bind a loaded base UClass by its full path (e.g. /Script/Engine.Actor).
    // This does not enumerate or load its descendants. Repeated calls are cheap.
    BacklaneStatusV1 (BACKLANE_CALL *prepare_class)(void* user, BacklaneStringViewV1 base_class);
    // Worker only: engine registry query including never-loaded generated classes.
    // Class paths are complete; callers must not append another _C suffix.
    BacklaneStatusV1 (BACKLANE_CALL *enumerate_derived)(void* user, BacklaneStringViewV1 base_class,
        BacklaneUe5AssetClassVisitorV1 visitor, void* visitor_user);
    // Game only: request an entire StringTable asset through engine async loading,
    // then copy at most 8 entries with a 1 ms soft budget checked between entries.
    // Individual engine calls cannot be preempted. UNAVAILABLE means
    // pending; call on subsequent ticks, never spin. No monster blueprint/CDO load.
    BacklaneStatusV1 (BACKLANE_CALL *prepare_string_table)(void* user, BacklaneStringViewV1 asset_path);
    // Worker only: visit an immutable complete table, independent of loaded actors.
    // Values are the asset's source strings, NOT a culture-specific locres lookup.
    // Keys and source strings may be empty; empty entries do not end enumeration.
    BacklaneStatusV1 (BACKLANE_CALL *enumerate_string_table)(void* user, BacklaneStringViewV1 asset_path,
        BacklaneUe5StringTableVisitorV1 visitor, void* visitor_user);
} BacklaneUe5AssetsServiceV1;

#ifdef __cplusplus
}
#endif
