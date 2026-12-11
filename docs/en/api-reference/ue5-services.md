# UE5 services

Header: `services/ue5.h`. These are **engine-generic** adaptation services and carry no game-specific fields. They are published only after the corresponding symbols of the active [Profile](../user-guide/ue5-profiles.md) pass validation; otherwise they stay `UNAVAILABLE` as a Feature. See [API reference overview](README.md) for the shared conventions.

> [!IMPORTANT]
> A service table belongs to one Host lifecycle generation; a cached table from a stopped generation reports `UNAVAILABLE` only (scalar queries return 0).

## `backlane.ue5.build`

- **ID**: `"backlane.ue5.build"` · **version** 1 · **capability** `ue5-build`

```c
typedef struct BacklaneUe5BuildServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *build_id)(void* user, char* destination, size_t* inout_size);
    BacklaneStatusV1 (BACKLANE_CALL *profile_hash)(void* user, char* destination, size_t* inout_size);
    uint32_t (BACKLANE_CALL *feature_state)(void* user, BacklaneStringViewV1 feature_id);
} BacklaneUe5BuildServiceV1;
```

| Function | Description |
| --- | --- |
| `build_id` | Build identity (two-phase buffer); the current production Runtime has PE fingerprinting disabled, so it returns an empty string |
| `profile_hash` | Hash of the active Profile (two-phase buffer) |
| `feature_state(feature_id)` | Returns `BacklaneFeatureStateV1` (0 = unavailable, 1 = available) |

The host publishes `backlane.ue5.build` at Adapter startup for Feature discovery. Use `feature_state` to decide whether a capability is available, and never treat the currently empty `build_id` as compatibility evidence.

## `backlane.ue5.framework`

- **ID**: `"backlane.ue5.framework"` · **version** 1 · **capability** `game-events`

```c
typedef struct BacklaneUe5FrameworkServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    uint32_t (BACKLANE_CALL *game_thread_id)(void* user);
    uint64_t (BACKLANE_CALL *tick_sequence)(void* user);
    int (BACKLANE_CALL *is_game_thread)(void* user);
} BacklaneUe5FrameworkServiceV1;
```

Provides game-thread anchors: `game_thread_id`, a monotonically increasing `tick_sequence`, and `is_game_thread` (whether the caller is currently on the Game thread).

## `backlane.ue5.process-event`

- **ID**: `"backlane.ue5.process-event"` · **version** 1 · **capability** `game-events`

```c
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
    // Synchronous, Game thread only. Handles come from ue5.objects, not ue5.world.
    // parameters is a caller-owned in/out buffer with capacity >= UFunction::ParmsSize;
    // out/return fields are available on return. Null is valid for zero-parameter calls.
    // The caller supplies an actual UFunction, compatible receiver and initialized UE values.
    // No function allowlist, parameter schema matching, or FunctionFlags rewriting.
    BacklaneStatusV1 (BACKLANE_CALL *invoke)(
        void* user, BacklaneGenerationHandleV1 object,
        BacklaneGenerationHandleV1 function, void* parameters, size_t parameter_size);
} BacklaneUe5ProcessEventServiceV1;
```

| Function | Description |
| --- | --- |
| `subscribe` | Subscribes to the host's shared UObject ProcessEvent hook and returns a subscription handle |
| `unsubscribe` | Closes the subscription and drains admitted callbacks; subscription handles cannot be used with `invoke` |
| `invoke` | Synchronously calls a UFunction on the Game thread; out/return fields remain in the same buffer |

### Subscription and publication

Subscribers run serially on the **Game thread before the original function** and may edit parameters
in place. There is no skip-original or post-call callback API. Object/function addresses and the
parameter buffer are valid only during the callback and must not be retained. Active invocation
passes through the shared hook and permits nested calls from callbacks; subscribers must prevent
their own recursive loops.

Publication requires the framework/ProcessEvent hooks and corresponding Profile Features, not the
optional AHUD reflection binding. A published subscription service does not imply that the invoker,
object registry, and parameter-size layout needed by `invoke` are ready. Missing prerequisites return
`UNAVAILABLE` without disabling subscription support.

### Invocation contract

For the local player's Pawn / Controller, obtain compatible object handles through
`player.snapshot.handle` identifies a player sample and cannot be used directly as the receiver.

| Parameter | Contract |
| --- | --- |
| `user` | Pass the service table's `user` unchanged |
| `object` | Receiver object handle from `backlane.ue5.objects` |
| `function` | UFunction object handle, also from `backlane.ue5.objects` |
| `parameters` | Caller-owned writable UE parameter buffer; `NULL` is allowed for zero-parameter functions |
| `parameter_size` | Buffer capacity, at least the UFunction's Profile-defined `ParmsSize`; larger capacities are accepted |

Obtain object/function handles with `snapshot_at`, `snapshot_by_handle`, or `find_exact`. Do not pass
independent `ue5.world` handles, subscription handles, or raw addresses cast into handles. Plugins do
not need to scan the ProcessEvent entry point themselves. Invoke only on the Game thread, such as a
plugin Game update or ProcessEvent callback, never directly from UI Render, Lifecycle, or Worker
callbacks. The host does not queue calls or dispatch them across threads.

Checks cover service/invoker/registry availability, thread affinity, handle generation/serial,
a readable `ParmsSize`, and buffer capacity. There is no function allowlist, owner/per-field schema
matching, FunctionFlags rewriting, additional 4 KiB buffer cap, or requirement that UFunction data
addresses be above 4 GiB.

This is a low-level boundary: the caller must provide an actual UFunction, a compatible receiver,
and correctly construct/destroy UE parameter values such as strings and arrays. Native and Blueprint
functions follow normal engine dispatch without bypassing engine conditions. Keep the buffer alive
throughout the call; the host neither copies nor retains it. Read the result from the known return
field layout; there is no separate return-value argument. `OK` means dispatch returned, not that the
function's business operation succeeded. Exception isolation does not undo engine side effects.

### Compatible invocation example

`invoke` is appended to the V1 table; version 1 and all previous field offsets remain unchanged.
After querying with `Host::Query<BacklaneUe5ProcessEventServiceV1>(BACKLANE_UE5_PROCESS_EVENT_SERVICE_V1_ID, 1)`
or the C Host API, check the table size before reading `invoke` for subscription-only host compatibility.
This helper accepts already acquired object/function handles and **must run on the Game thread**:

```c
BacklaneStatusV1 InvokeUFunction(
    const BacklaneUe5ProcessEventServiceV1* service,
    BacklaneGenerationHandleV1 object,
    BacklaneGenerationHandleV1 function,
    void* parameters, size_t capacity) {
    if (service == NULL ||
        service->struct_size < offsetof(BacklaneUe5ProcessEventServiceV1, invoke) +
            sizeof(service->invoke) || service->invoke == NULL) {
        BacklaneStatusV1 unavailable = {
            BACKLANE_STATUS_V1_UNAVAILABLE, 0, {NULL, 0}};
        return unavailable;
    }
    return service->invoke(service->user, object, function, parameters, capacity);
}
```

### `invoke` status codes

| Status | Meaning |
| --- | --- |
| `OK` | Engine dispatch returned; the caller can inspect out/return fields |
| `CONFLICT` | The Game thread is not yet known, or this is not the Game thread |
| `NOT_FOUND` | An object/function handle is stale, or the parameter-size field is unreadable |
| `INVALID_ARGUMENT` | Null buffer for a nonzero-parameter function |
| `BUFFER_TOO_SMALL` | Buffer capacity is smaller than `ParmsSize` |
| `UNAVAILABLE` | Stopped service or unavailable invoker, registry, Feature/layout prerequisites |
| `FAILED` | The invoker reported failure or the invocation boundary caught an exception |

Cached tables from a stopped generation return only `UNAVAILABLE` and do not reactivate on the next
Start. Requery the current generation's service and acquire valid object handles again.

## `backlane.ue5.ahud`

- **ID**: `"backlane.ue5.ahud"` · **version** 1 · **capability** `ue5-ahud`

```c
typedef struct BacklaneUe5AhudFrameV1 {
    uint32_t struct_size; uint32_t flags; void* user;
    uint32_t viewport_width; uint32_t viewport_height;
    int (BACKLANE_CALL *project)(
        void* user, const double world[3], float screen[2], double* depth);
    int (BACKLANE_CALL *measure_text)(
        void* user, BacklaneStringViewV1 text, float scale,
        float* width, float* height);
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
```

After UE's native `ReceiveDrawHUD` completes, the host calls subscribers synchronously on the Game thread; callbacks of the same subscription endpoint run serially and never enter concurrently. `frame`, `frame->user` and every function in them are valid only until the current callback returns; do not cache them and do not call them from other threads. The service does not expose `AHUD*`, `UCanvas*` or any other UE object to plugins. After a successful subscription the host first completes one live UFunction reflection binding; callback admission begins only once the names, owners, parameter types, offsets and `ParmsSize` of all six functions pass validation, and subscribers are not called while the binding is still scanning.

| Function | Description |
| --- | --- |
| `project` | Projects a 3D world position onto the screen; returns non-zero on success and when the position is in front of the camera, `depth` may be null |
| `measure_text` | Measures UTF-8 text using the AHUD default font; returns non-zero on success |
| `draw_text` | Draws UTF-8 text using the AHUD default font; returns non-zero on success |
| `draw_line` | Draws a line segment with the given thickness; returns non-zero on success |
| `draw_rect` | Draws a filled rectangle; returns non-zero on success |
| `subscribe` | Creates an independent synchronous draw subscription and returns a generation handle |
| `unsubscribe` | Blocks future callback admission once it succeeds; when called outside a callback it drains already-entered callbacks before returning |

`color_rgba` uses the byte layout of `BACKLANE_RGBA_V1(red, green, blue, alpha)`. Callbacks should consume only published immutable snapshots and submit draw calls; they should not perform file, network or lifecycle work. Plugin exceptions are isolated by the host boundary; other subscriptions in the same frame still run.

AHUD is the world-space drawing entry point for new plugins; do not run ESP projection or drawing inside `backlane.ui` Render-thread callbacks.

You may call `unsubscribe` with your own handle from inside a callback. Such a self-unsubscribe only blocks future admission and does not wait for the current callback itself to return; the plugin must keep `callback_user` alive at least until the current callback returns.

## `backlane.ue5.names`

- **ID**: `"backlane.ue5.names"` · **version** 2 · **capability** `ue5-names`

```c
typedef struct BacklaneUe5NamesServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *resolve_utf8)(void* user, uint32_t name_id, char* destination, size_t* inout_size);
    BacklaneStatusV1 (BACKLANE_CALL *resolve_ftext_utf8)(
        void* user, uintptr_t ftext_address, char* destination, size_t* inout_size);
    BacklaneStatusV1 (BACKLANE_CALL *find_utf8)(
        void* user, BacklaneStringViewV1 name, uint32_t* name_id);
} BacklaneUe5NamesServiceV1;
```

Decodes an `FName` `name_id` into a UTF-8 string (two-phase buffer).

`resolve_ftext_utf8` accepts an `FText` address that is valid in the current Game snapshot and requires the optional `ue5.ftext` layout validation to pass. It prefers to copy existing localized display text; for text-table references, when no display cache exists yet, it reads the source text of the loaded text table, and that source text is not guaranteed to match the translation for the current language. The operation does not call UE text functions, does not load assets, does not rebuild text history, and does not retain the input address. Unknown types, invalid strings or unloaded text tables return `NOT_FOUND`; plain `FName` resolution remains independently available.

`find_utf8` resolves an exact UTF-8 spelling to the FName ID registered in the current process. IDs cannot be reused across processes. Query version 2 and validate `struct_size` before accessing the field.

## `backlane.ue5.objects`

- **ID**: `"backlane.ue5.objects"` · **version** 1 · **capability** `ue5-objects`

```c
typedef struct BacklaneUe5ObjectSnapshotV1 {
    uint32_t struct_size; uint32_t reserved;
    BacklaneGenerationHandleV1 handle; uint32_t name_id; uint32_t flags;
} BacklaneUe5ObjectSnapshotV1;
typedef struct BacklaneUe5ObjectsServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    uint64_t (BACKLANE_CALL *generation)(void* user);
    uint32_t (BACKLANE_CALL *count)(void* user);
    BacklaneStatusV1 (BACKLANE_CALL *snapshot_at)(void* user, uint32_t index, BacklaneUe5ObjectSnapshotV1*);
    BacklaneStatusV1 (BACKLANE_CALL *snapshot_by_handle)(void* user, BacklaneGenerationHandleV1, BacklaneUe5ObjectSnapshotV1*);
    BacklaneStatusV1 (BACKLANE_CALL *find_exact)(void* user, BacklaneStringViewV1 path, BacklaneGenerationHandleV1*);
} BacklaneUe5ObjectsServiceV1;
```

| Function | Description |
| --- | --- |
| `generation` | Generation of the current object table |
| `count` | Number of objects |
| `snapshot_at(index, ...)` | Takes an object snapshot by index |
| `snapshot_by_handle(handle, ...)` | Takes an object snapshot by handle |
| `find_exact(path, ...)` | Calls the Profile-validated native UE lookup by exact UTF-8 object path on the Game thread only; returns `NOT_FOUND` while the object is not yet loaded |

`find_exact` is a field appended at the end of the version 1 table. Callers must first check that the field exists with `struct_size`; older hosts do not publish it.

Helper macros split a handle into index / serial:

```c
#define BACKLANE_UE5_OBJECT_HANDLE_INDEX(handle)  ((uint32_t)((handle).id) - 1u)
#define BACKLANE_UE5_OBJECT_HANDLE_SERIAL(handle) ((uint32_t)((handle).id >> 32u))
```

## `backlane.ue5.world`

- **ID**: `"backlane.ue5.world"` · **version** 1 · **capability** `ue5-world`

```c
typedef struct BacklaneUe5WorldSnapshotV1 {
    uint32_t struct_size; uint32_t reserved;
    BacklaneGenerationHandleV1 handle; uint64_t change_sequence;
    uint32_t name_id; uint32_t flags;
} BacklaneUe5WorldSnapshotV1;
typedef struct BacklaneUe5WorldServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *current)(void* user, BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *snapshot)(void* user, BacklaneGenerationHandleV1, BacklaneUe5WorldSnapshotV1*);
} BacklaneUe5WorldServiceV1;
```

`current` returns the generation handle of the current World; `snapshot` takes the World snapshot for that handle (including `change_sequence`).

---

## `backlane.ue5.streaming-source`

- **ID**: `"backlane.ue5.streaming-source"` · **version** 1 · **capability** `ue5-streaming-source`
- **Dependencies**: feature `ue5.streaming-source` (validator `ue5-streaming-source-layout-v1`, layout key `controller.streamingSourceVtableOffset`)

```c
#define BACKLANE_UE5_STREAMING_SOURCE_DURATION_V1_UNTIL_CLEARED 0u
typedef enum BacklaneUe5StreamingSourceOverrideFlagsV1 {
    BACKLANE_UE5_STREAMING_SOURCE_OVERRIDE_V1_NONE = 0,
    BACKLANE_UE5_STREAMING_SOURCE_OVERRIDE_V1_ROTATION = 1
} BacklaneUe5StreamingSourceOverrideFlagsV1;
typedef struct BacklaneUe5StreamingSourceOverrideV1 {
    uint32_t struct_size; uint32_t flags;
    double position[3];
    double rotation[3];
    uint32_t duration_milliseconds; uint32_t reserved;
} BacklaneUe5StreamingSourceOverrideV1;
typedef struct BacklaneUe5StreamingSourceServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *set_override)(void* user,
        const BacklaneUe5StreamingSourceOverrideV1* request);
    BacklaneStatusV1 (BACKLANE_CALL *clear_override)(void* user);
} BacklaneUe5StreamingSourceServiceV1;
```

`set_override` makes the local player controller's streaming source evaluate at that position, so the target area is loaded before the character moves there; `rotation` takes effect only when `BACKLANE_UE5_STREAMING_SOURCE_OVERRIDE_V1_ROTATION` is set (used for free camera view following). When `duration_milliseconds` is `UNTIL_CLEARED` the override is kept until `clear_override`; any other value expires automatically after that many milliseconds — even if the consumer forgets to clear it, the streaming source is not hijacked long term. Both calls must execute inside the Game callback domain, otherwise they return `CONFLICT`.

> [!NOTE]
> The host owns one process-level streaming source hook. Consumers share one override slot; the latest request wins until it expires or is cleared. Clear the override when it is no longer needed. The service requires a validated `ue5.streaming-source` Feature, local-player chain and controller vtable layout; otherwise it remains `UNAVAILABLE`. The bundled SP Profile does not enable this Feature.

## `backlane.ue5.assets`

Version 1, capability `ue5-assets`. The service queries the engine Asset Registry's
class inheritance index, including generated classes that have never been loaded.
It can asynchronously request an entire StringTable asset and copy its source
strings without loading monster blueprints or their CDOs. Source strings are not
culture-specific `locres` translations.

| Method | Domain | Contract |
| --- | --- | --- |
| `prepare_class` | Game | Bind a loaded base class by full path, e.g. `/Script/Engine.Actor` |
| `enumerate_derived` | Worker | Synchronously visit complete generated-class paths from the registry |
| `prepare_string_table` | Game | Start async loading, then copy up to 8 entries with a 1 ms soft budget checked between entries |
| `enumerate_string_table` | Worker | Visit an immutable, complete key/source-string snapshot |

Keys and source strings may be empty. Empty entries do not stop collection or enumeration.

Preparation returns `UNAVAILABLE` while pending; advance on later ticks, never
spin. Only pass confirmed StringTable asset paths. Native calls and engine load
finalization cannot be preempted, so the soft budget is not an absolute time bound.
The Profile must validate native registry/free entries, container ABI and reflected
parameters. Unknown layouts disable the service.

Visitors execute on the caller's Worker, are not retained, and their views expire
on return. Return zero to cancel. Publish results only after `OK`; discard partial
results on failure or cancellation. Paths already contain the generated class name.
Queries for different bases do not share a cursor. Stopping drains active leases;
cached service tables return `UNAVAILABLE` after stop.

Use `backlane.scheduler` for Worker tasks and `backlane.storage` for atomic user
caches. Refresh at startup and replace the complete catalog after success. Keep
the previous snapshot on failure and label it as cached.
