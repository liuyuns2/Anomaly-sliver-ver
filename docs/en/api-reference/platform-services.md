# Platform-scoped services

Corresponding header: `services/platform.h`. These services are independently versioned scoped service tables, and each one requires its own capability. For general conventions see [API reference overview](README.md).

## Common types

```c
typedef enum BacklaneNotificationSeverityV1 {
    BACKLANE_NOTIFICATION_V1_INFO = 0, BACKLANE_NOTIFICATION_V1_WARNING = 1,
    BACKLANE_NOTIFICATION_V1_ERROR = 2
} BacklaneNotificationSeverityV1;

typedef struct BacklaneRuntimeInfoV1 {
    uint32_t struct_size;
    uint32_t runtime_version_major, runtime_version_minor, runtime_version_patch;
    uint32_t process_id, thread_id;
    uint64_t uptime_milliseconds, plugin_generation;
} BacklaneRuntimeInfoV1;
```

Callback typedefs:

```c
typedef BacklaneStatusV1 (BACKLANE_CALL *BacklaneConfigMigrationV1)(void* user,
    uint32_t source_schema_version, BacklaneByteSpanV1 source,
    BacklaneMutableByteSpanV1 destination, size_t* inout_size);
typedef BacklaneStatusV1 (BACKLANE_CALL *BacklaneDiagnosticSelfTestV1)(void* user,
    BacklaneMutableByteSpanV1 destination, size_t* inout_size);
typedef void (BACKLANE_CALL *BacklaneTaskCallbackV1)(void* user, BacklaneGenerationHandleV1 task);
typedef BacklaneStatusV1 (BACKLANE_CALL *BacklaneCommandCallbackV1)(void* user,
    BacklaneStringViewV1 arguments, BacklaneMutableByteSpanV1 destination, size_t* inout_size);
```

---

## `backlane.config`

- **ID**: `"backlane.config"` · **Version** 1 · **capability** `configuration`

Manages the **plugin-local** JSON document: register a schema, then read / write atomically / migrate. The host owns the persistence location (`Backlane\config\plugins\`).

```c
typedef struct BacklaneConfigServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *register_schema)(void* user,
        BacklaneStringViewV1 schema_id, uint32_t schema_version,
        BacklaneByteSpanV1 schema_json, BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *unregister_schema)(void* user, BacklaneGenerationHandleV1 handle);
    BacklaneStatusV1 (BACKLANE_CALL *read)(void* user, BacklaneStringViewV1 schema_id,
        uint32_t* schema_version, BacklaneMutableByteSpanV1 destination, size_t* inout_size);
    BacklaneStatusV1 (BACKLANE_CALL *write_atomic)(void* user, BacklaneStringViewV1 schema_id,
        uint32_t schema_version, BacklaneByteSpanV1 document);
    BacklaneStatusV1 (BACKLANE_CALL *migrate)(void* user, BacklaneStringViewV1 schema_id,
        BacklaneConfigMigrationV1 migration, void* migration_user);
} BacklaneConfigServiceV1;
```

| Function | Description |
| --- | --- |
| `register_schema` | Registers a stable `schema_id` in **every loaded generation**; only after that can you read / write / migrate. The returned handle is owned by the Scope |
| `unregister_schema` | Unregisters the schema handle |
| `read` | Reads the persisted document through the two-phase buffer protocol; `NOT_FOUND` means nothing has been saved yet; `schema_version` returns the stored version |
| `write_atomic` | **Atomically replaces** the document after validating it against the registered schema |
| `migrate` | Uses a callback to migrate an older document version to the current schema |

For usage see [`examples/reliable_config`](../../../examples/reliable_config/plugin.cpp).

### C++ configuration save queue

`backlane/sdk/config_save_queue.hpp` provides the header-only
`backlane::sdk::ConfigSaveQueue`, installed with the SDK and used inside the plugin
DLL without changing the C ABI. Declare `backlane.config` / `backlane.scheduler` v1
and the `configuration` / `scheduler` capabilities in the manifest.

After registering the schema on Lifecycle, call
`Bind(host, config, schema_id, schema_version)`. `Queue(document)` copies the latest
JSON document without file I/O. Consecutive edits replace the pending snapshot;
after 500 ms without edits, Worker calls `write_atomic`. A `true` return means the
document was queued, not persisted. Failed writes retain pending data for retry;
when the scheduler is unavailable, call `Flush()` explicitly.

`Flush()` synchronously saves pending data and must run on Worker/Lifecycle. It
returns `true` when nothing is pending or the write succeeds, and `false` on
failure. Call it and handle its result in `on_stop`; destroy the queue only in
`on_unload`. The queue must outlive all scheduled callbacks for its generation.
`Reset()` discards pending data without cancelling scheduled tasks; both it and
rebinding must run on Lifecycle after those callbacks have drained.

---

## `backlane.storage`

- **ID**: `"backlane.storage"` · **Version** 1 · **capability** `storage`

Plugin-private raw file read / atomic write / delete (relative paths).

```c
typedef struct BacklaneStorageServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *read)(void* user, BacklaneStringViewV1 relative_path,
        BacklaneMutableByteSpanV1 destination, size_t* inout_size);
    BacklaneStatusV1 (BACKLANE_CALL *write_atomic)(void* user,
        BacklaneStringViewV1 relative_path, BacklaneByteSpanV1 source);
    BacklaneStatusV1 (BACKLANE_CALL *remove)(void* user, BacklaneStringViewV1 relative_path);
} BacklaneStorageServiceV1;
```

Prefer `backlane.config` for structured settings; `storage` suits binary or non-schema data.

---

## `backlane.json`

- **ID**: `"backlane.json"` · **Version** 1 · **capability** `json`

Provides plugins with scoped, lightweight JSON DOM parsing / traversal / serialization. Every returned handle is bound to a plugin generation and is invalidated by the Scope when the plugin stops; a plugin may also actively `release` a handle it no longer needs.

```c
typedef enum BacklaneJsonKindV1 {
    BACKLANE_JSON_V1_NULL = 0, BACKLANE_JSON_V1_BOOLEAN = 1,
    BACKLANE_JSON_V1_NUMBER = 2, BACKLANE_JSON_V1_STRING = 3,
    BACKLANE_JSON_V1_ARRAY = 4, BACKLANE_JSON_V1_OBJECT = 5
} BacklaneJsonKindV1;

typedef struct BacklaneJsonServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *parse)(void* user, BacklaneStringViewV1 document,
        BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *release)(void* user, BacklaneGenerationHandleV1 handle);
    BacklaneStatusV1 (BACKLANE_CALL *kind)(void* user, BacklaneGenerationHandleV1 handle,
        uint32_t* kind);
    BacklaneStatusV1 (BACKLANE_CALL *boolean_value)(void* user,
        BacklaneGenerationHandleV1 handle, int32_t* value);
    BacklaneStatusV1 (BACKLANE_CALL *number_value)(void* user,
        BacklaneGenerationHandleV1 handle, double* value);
    BacklaneStatusV1 (BACKLANE_CALL *string_value)(void* user,
        BacklaneGenerationHandleV1 handle, char* destination, size_t* inout_size);
    BacklaneStatusV1 (BACKLANE_CALL *array_size)(void* user,
        BacklaneGenerationHandleV1 handle, size_t* size);
    BacklaneStatusV1 (BACKLANE_CALL *array_item)(void* user,
        BacklaneGenerationHandleV1 handle, size_t index, BacklaneGenerationHandleV1* child);
    BacklaneStatusV1 (BACKLANE_CALL *object_size)(void* user,
        BacklaneGenerationHandleV1 handle, size_t* size);
    BacklaneStatusV1 (BACKLANE_CALL *object_key_at)(void* user,
        BacklaneGenerationHandleV1 handle, size_t index, char* destination,
        size_t* inout_size);
    BacklaneStatusV1 (BACKLANE_CALL *object_find)(void* user,
        BacklaneGenerationHandleV1 handle, BacklaneStringViewV1 key,
        BacklaneGenerationHandleV1* child);
    BacklaneStatusV1 (BACKLANE_CALL *serialize)(void* user,
        BacklaneGenerationHandleV1 handle, char* destination, size_t* inout_size);
} BacklaneJsonServiceV1;
```

`parse` accepts a complete UTF-8 JSON document; `string_value` / `serialize` / `object_key_at` follow the two-phase buffer protocol. The child handles returned by `array_item` and `object_find` must also be released, or they are invalidated along with the plugin generation.

---

## `backlane.profile`

- **ID**: `"backlane.profile"` · **Version** 1 · **capability** `json`
- Header: `backlane/sdk/services/profile.h`; C++ helper: `backlane/sdk/profile.hpp`.
- Declare both `backlane.profile` and `backlane.json` v1 in the manifest.

```c
typedef struct BacklaneProfileServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *load)(void* user,
        BacklaneStringViewV1 relative_path, BacklaneGenerationHandleV1* document);
} BacklaneProfileServiceV1;
```

`load("compatibility.profile.json")` reads `profile/compatibility.profile.json` from the current DLL generation's package snapshot, not user state/config. Call only from Lifecycle/Worker; Game/Render returns `UNAVAILABLE`. The UTF-8 relative `.json` path is limited to 512 bytes. Absolute paths, parent traversal, reparse points and files over 1 MiB are rejected. A missing file returns `NOT_FOUND`, invalid paths/documents/schema return `INVALID_ARGUMENT`, and I/O errors return `FAILED`. The output handle is zero on failure.

The result is a read-only `backlane.json` document handle, queried and released through that service. Each child independently retains its document; releasing the root leaves existing children valid. All handles belong to the generation's PluginScope. C++ `LoadProfile` returns an owned `Profile` snapshot of strings, layout values and candidates, releasing temporary host handles before returning. Plugins need no third-party JSON parser. `Profile::symbol(name)` throws `std::out_of_range` for undeclared names; check required fields before installing hooks.

All plugins use `schemas/plugin-profile.schema.json`, installed with the SDK under `share/backlane/schemas/`. `schemaVersion` is 1. Unknown root fields, duplicate keys and duplicate symbol names are rejected:

| Field | Meaning |
| --- | --- |
| `game` / `module` / `section` | Game ID, module filename and PE section |
| `contract` | Semantic contract supported by the plugin, never Build identity |
| `layout` | Shared named uint32 offsets, sizes and seeds |
| `symbols` | 0–128 `{name, candidates}` entries, with 1–16 candidates per symbol |
| Candidate `pattern` / `entry` | Space-separated hexadecimal bytes; only pattern accepts `??`; entry is exact |
| Candidate `callOffset` | Optional E8 rel32 instruction position, within the pattern |
| Candidate `values` | Candidate-specific named uint32 layout values |

C++ `ResolveProfileSymbol(signature, core, profile, name)` uses the existing signature/memory services to validate a unique candidate, optional E8 rel32 target and exact entry bytes. Failure returns an empty result and `error`; no hooks are installed. The result's `candidate` borrows the supplied profile, which must remain alive while used. This helper additionally requires `interop-signature` and `memory-read`. Schema validation does not establish native layout compatibility: plugins must validate their semantic contract, required fields and calling conventions. Never fall back to compiled signatures or offsets when validation fails.

---

## `backlane.runtime-info`

- **ID**: `"backlane.runtime-info"` · **Version** 1 · **capability** `runtime-info`

```c
typedef struct BacklaneRuntimeInfoServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *snapshot)(void* user, BacklaneRuntimeInfoV1* snapshot);
    BacklaneStatusV1 (BACKLANE_CALL *runtime_version_utf8)(void* user, char* destination, size_t* inout_size);
} BacklaneRuntimeInfoServiceV1;
```

`snapshot` fills an `BacklaneRuntimeInfoV1` (version, PID, TID, uptime, plugin generation); `runtime_version_utf8` returns the version string (two-phase buffer).

---

## `backlane.diagnostics`

- **ID**: `"backlane.diagnostics"` · **Version** 1 · **capability** `diagnostics`

Register self tests, run self tests, export a diagnostic snapshot.

```c
typedef struct BacklaneDiagnosticsServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *register_self_test)(void* user, BacklaneStringViewV1 id,
        BacklaneDiagnosticSelfTestV1 callback, void* callback_user, BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *unregister_self_test)(void* user, BacklaneGenerationHandleV1 handle);
    BacklaneStatusV1 (BACKLANE_CALL *run_self_test)(void* user, BacklaneStringViewV1 id,
        BacklaneMutableByteSpanV1 destination, size_t* inout_size);
    BacklaneStatusV1 (BACKLANE_CALL *snapshot_json)(void* user,
        BacklaneMutableByteSpanV1 destination, size_t* inout_size);
} BacklaneDiagnosticsServiceV1;
```

> [!NOTE]
> This is a different layer from the [diagnostics named pipe protocol](../user-guide/diagnostics-cli.md): here a plugin registers self tests with the host, whereas the pipe protocol lets an external client send commands to the Runtime.

---

## `backlane.scheduler`

- **ID**: `"backlane.scheduler"` · **Version** 1 · **capability** `scheduler`

```c
typedef struct BacklaneSchedulerServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *schedule)(void* user, uint32_t delay_milliseconds,
        BacklaneTaskCallbackV1 callback, void* callback_user, BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *cancel)(void* user, BacklaneGenerationHandleV1 handle);
} BacklaneSchedulerServiceV1;
```

`schedule` invokes the callback after `delay_milliseconds`; the returned handle is bound to the generation, tasks that have not started are cancelled automatically on stop / reload, and you can also cancel one actively with `cancel`.

---

## `backlane.commands`

- **ID**: `"backlane.commands"` · **Version** 1 · **capability** `commands`

```c
typedef struct BacklaneCommandsServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *register_command)(void* user, BacklaneStringViewV1 name,
        BacklaneStringViewV1 description, BacklaneCommandCallbackV1 callback,
        void* callback_user, BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *unregister_command)(void* user, BacklaneGenerationHandleV1 handle);
    BacklaneStatusV1 (BACKLANE_CALL *invoke)(void* user, BacklaneStringViewV1 name,
        BacklaneStringViewV1 arguments, BacklaneMutableByteSpanV1 destination, size_t* inout_size);
} BacklaneCommandsServiceV1;
```

Register named commands; the command callback receives `arguments` and writes to `destination` (two-phase buffer); `invoke` calls a registered command.

---

## `backlane.notifications`

- **ID**: `"backlane.notifications"` · **Version** 1 · **capability** `notifications`

```c
typedef struct BacklaneNotificationsServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *post)(void* user, BacklaneNotificationSeverityV1 severity,
        BacklaneStringViewV1 title, BacklaneStringViewV1 body,
        uint32_t timeout_milliseconds, BacklaneGenerationHandleV1* handle);
    BacklaneStatusV1 (BACKLANE_CALL *dismiss)(void* user, BacklaneGenerationHandleV1 handle);
} BacklaneNotificationsServiceV1;
```

`post` publishes a notification (severity + title + body + timeout); the returned handle can be closed actively with `dismiss`.
