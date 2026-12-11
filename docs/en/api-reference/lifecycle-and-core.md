# Lifecycle and Core services

Related headers: `plugin.h`, `services/core.h`, `services/plugin_state.h`, `services/localization.h`. For common conventions see [API reference overview](README.md).

## Plugin entry

A plugin DLL exports a function named `BacklanePluginEntryV1` (= `BACKLANE_PLUGIN_V1_ENTRY_NAME`); the host calls it to fill in the descriptor:

```c
typedef BacklaneStatusV1 (BACKLANE_CALL *BacklanePluginEntryV1Fn)(
    BacklanePluginDescriptorV1* descriptor);
```

The entry should first verify that `descriptor->struct_size` covers the base fields and `on_draw`, then
populate those fields. Optional V1 tail fields may be written only when the host-provided `struct_size`
covers their position, preserving compatibility with older hosts.

### `BacklanePluginDescriptorV1`

```c
typedef struct BacklanePluginDescriptorV1 {
    uint32_t struct_size; uint16_t api_major; uint16_t api_minor;
    BacklaneStringViewV1 id; BacklaneStringViewV1 name;
    BacklaneStringViewV1 author; BacklaneStringViewV1 version;
    BacklaneStatusV1 (BACKLANE_CALL *on_load)(const BacklaneHostApiV1* host, void** plugin_context);
    BacklaneStatusV1 (BACKLANE_CALL *on_start)(void* plugin_context);
    BacklaneStatusV1 (BACKLANE_CALL *on_stop)(void* plugin_context, uint32_t deadline_milliseconds);
    void (BACKLANE_CALL *on_unload)(void* plugin_context);
    void (BACKLANE_CALL *on_update)(void* plugin_context, double delta_seconds);
    void (BACKLANE_CALL *on_draw)(void* plugin_context, const BacklaneUiServiceV1* ui);
    void (BACKLANE_CALL *on_overlay)(void* plugin_context, const BacklaneUiServiceV1* ui);
} BacklanePluginDescriptorV1;
```

| Field | Description |
| --- | --- |
| `api_major` / `api_minor` | Set to `BACKLANE_PLUGIN_API_V1_MAJOR` / `_MINOR` |
| `id` / `name` / `author` / `version` | Plugin metadata (must match the manifest) |
| `on_load` | Query services and register resources; return your own context pointer through `plugin_context` |
| `on_start` | Activate |
| `on_stop` | Stop and commit state within `deadline_milliseconds` |
| `on_unload` | Clean up before unload |
| `on_update` | Per-tick logic update (Game domain); may be `NULL` |
| `on_draw` | Per-frame drawing (Render domain); may be `NULL` |
| `on_overlay` | Runs every render frame in the Render domain even while the plugin window is closed; use it only for persistent world overlays such as `draw_screen_primitives`; may be `NULL` |

On stop or hot reload, the host first freezes ordinary callback sources and waits for callbacks that
are already running. It then calls `on_stop`; the plugin can still release its hooks and other scoped
resources there. The host revokes any leftovers as a fallback. If that fallback cannot drain safely,
the plugin generation is quarantined and its DLL is not unmapped immediately.

`on_overlay` is an optional tail field in the V1 descriptor. The host calls it only when `struct_size`
covers the field and the callback is non-null. Plugins that need to run against older hosts can keep a
fallback drawing path in `on_draw`.

For callback thread domains see [Plugin development · lifecycle](../developer-guide/plugin-development.md#3-lifecycle-and-entry-point).

### `BacklaneHostApiV1`

`on_load` receives the host API:

```c
typedef struct BacklaneHostApiV1 {
    uint32_t struct_size; uint16_t api_major; uint16_t api_minor; void* host_context;
    BacklaneAllocatorV1 allocator;
    BacklaneStatusV1 (BACKLANE_CALL *query_service)(void* host_context,
        BacklaneStringViewV1 service_id, uint32_t minimum_version, const void** service);
} BacklaneHostApiV1;
```

`query_service` is the only entry point for obtaining any service table. The C++ wrapper `backlane::sdk::Host(host).Query<T>(id, version)` is safer.

---

## `backlane.core`

- **ID**: `BACKLANE_CORE_SERVICE_V1_ID` = `"backlane.core"`
- **Version**: `BACKLANE_CORE_SERVICE_V1_VERSION` = 1
- **capability**: none required (but `read_memory` / `write_memory` require the `memory-read` / `memory-write` grant respectively)

```c
typedef struct BacklaneCoreServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    void (BACKLANE_CALL *log)(void* user, uint32_t level, BacklaneStringViewV1 message);
    BacklaneStatusV1 (BACKLANE_CALL *read_memory)(void* user, uintptr_t address, BacklaneMutableByteSpanV1 destination);
    BacklaneStatusV1 (BACKLANE_CALL *write_memory)(void* user, uintptr_t address, BacklaneByteSpanV1 source);
    BacklaneStatusV1 (BACKLANE_CALL *plugin_directory)(void* user, char* destination, size_t* inout_size);
} BacklaneCoreServiceV1;
```

| Function | Description |
| --- | --- |
| `log(level, message)` | Write a log entry; `level` is described below |
| `read_memory(address, destination)` | Read process memory into `destination`; requires `memory-read`, otherwise `PERMISSION_DENIED` |
| `write_memory(address, source)` | Write process memory; requires `memory-write`, otherwise `PERMISSION_DENIED` |
| `plugin_directory(destination, inout_size)` | Get this plugin's package directory (two-phase buffer protocol) |

Log levels `BacklaneCoreLogLevelV1`: `TRACE=0`, `INFO=1`, `WARNING=2`, `ERROR=3`.

> [!NOTE]

---

## `backlane.plugin-state`

- **ID**: `"backlane.plugin-state"` · **Version** 1 · **capability** `configuration`

```c
typedef struct BacklanePluginStateServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *directory)(void* user, char* destination, size_t* inout_size);
} BacklanePluginStateServiceV1;
```

`directory` returns the plugin's private state directory (two-phase buffer protocol). For persisted structured settings, prefer [`backlane.config`](platform-services.md#backlaneconfig).

---

## `backlane.mods`

Version 1, capability `mods`; see `backlane/sdk/services/mods.h`. `synchronize` runs on Worker and
verifies container selection without clearing resident UObjects.
Hot mode returns `CONFLICT` when original-game script definitions remain or a selection awaits world reload.

The optional V1 tail adds `prepare_world_reload`, `commit_world_reload` and `finish_world_reload`.
Check `struct_size` through `finish_world_reload` before reading these fields. Worker preparation
freezes a selection, pins its input generation and synchronously visits the package referencer closure;
a zero visitor result cancels it. Commit runs on Game only after the requested old world has ended
actors and the caller has retired affected package names. It mounts original mod containers without
schema-retention overlays. Finish releases an unused/completed transaction on any thread. Tokens
belong to the calling plugin generation and are revoked with its Scope.

After commit, further changes are staged for another world reload. The caller must verify old object
serials after the new world is ready; container mounting alone does not prove resource replacement.
Preparation persists the original selection and verified conversions for the next process-start bootstrap
to apply in hot mode. Startup classes and retained objects require at most a game restart, without any
compatibility-mode fallback. Legacy pak package paths seed the game IoStore referencer closure; failed
dependency inspection preserves active mounts and saves the selection for the next process startup.
A failed native commit must not be reported as an applied mod.

## `backlane.localization`

- **ID**: `"backlane.localization"` · **Version** 1 · **capability** `ui`

```c
typedef struct BacklaneLocalizationServiceV1 {
    uint32_t struct_size; uint32_t service_version; void* user;
    BacklaneStatusV1 (BACKLANE_CALL *locale)(void* user, char* destination, size_t* inout_size);
    BacklaneStatusV1 (BACKLANE_CALL *translate)(void* user,
        BacklaneStringViewV1 key, BacklaneStringViewV1 english_fallback,
        const BacklaneStringViewV1* arguments, size_t argument_count,
        char* destination, size_t* inout_size);
} BacklaneLocalizationServiceV1;
```

| Function | Description |
| --- | --- |
| `locale(destination, inout_size)` | Current locale (for example `zh-CN`), two-phase buffer protocol |
| `translate(key, english_fallback, arguments, argument_count, destination, inout_size)` | Translate by `key`, falling back to `english_fallback` when the key is missing; `arguments` is an array of positional arguments (at most 8). With `destination = NULL` it follows the two-phase buffer protocol and only reports the required byte count (including the trailing NUL), with status `OK` or `BUFFER_TOO_SMALL` |

> [!NOTE]
> `backlane.localization` and `backlane.ui` share the `ui` capability.

### Message catalog

A plugin supplies its translations in `locales/<locale>.json` inside its own package directory (next to `manifest.json`; the file name is the locale name):

```json
{
  "schemaVersion": 1,
  "locale": "zh-CN",
  "messages": {
    "window.title": "我的插件",
    "plugin.description": "展示当前玩家与会话诊断。",
    "status.cached": "已缓存 {0} 条"
  }
}
```

| Constraint | Description |
| --- | --- |
| `schemaVersion` | Must be `1` |
| `locale` | Must equal the requested locale name |
| key | Only `[a-z0-9._-]`, at most 255 bytes |
| message | A non-empty string |
| placeholders | Only `{0}`..`{7}`; escape literal braces as `{{` / `}}`. **A localized message must declare exactly the placeholders of its English fallback**, otherwise that entry silently falls back to English |
| size | File at most 1 MiB, at most 4096 entries |

**The catalog is all-or-nothing**: one invalid entry (illegal key, empty message, unescaped brace, malformed placeholder) invalidates the whole file, so every `translate` of that plugin serves English and a single `plugin localization fallback` line is logged. Validate the file as a whole after adding entries instead of expecting per-entry tolerance.

The host also reads two fixed keys from the same file for the management UI: `window.title` as the display name and `plugin.description` as the blurb, falling back to the manifest `name` / `description` only when they are missing. Keep those two manifest fields English and put the Chinese in the catalog.

The active language is fixed for the lifetime of the process and changing it requires a game restart, so text can be resolved wherever it is produced instead of at draw time.

On the C++ side use the SDK's `backlane::sdk::Localizer` (`include/backlane/sdk/localization.hpp`); it wraps `Text` / `Format` / `Label` and the two-phase retry for long messages. `Locale()` reads the active language from the same retained service table for web `lang` attributes and date/number formatting. See [Plugin development · Localized text](../developer-guide/plugin-development.md#localized-text).

## `backlane.game-lifecycle`

Version 1 provides scope-owned `register_stop_cleanup` and `unregister_stop_cleanup` callbacks for restoring game state before Stop/Unload. Register during Load/Start; the callback user must remain valid until unregister succeeds or Unload. Game state is accessed only on Game.

The host freezes and drains ordinary callbacks, then invokes cleanups in reverse registration order on the Game dispatcher under a lifecycle lease. Cleanup must not perform file or network I/O. Failure or timeout quarantines the generation and retains its context and DLL until process teardown. A callback may still be finishing after a dispatcher timeout.
