# API reference

> 🌐 English · [简体中文](../../api-reference/README.md)

This is the complete reference for the Backlane plugin **pure C ABI v1**. The authoritative definition is always the headers under `include/backlane/sdk/`; this reference mirrors them and adds semantic notes.

For a workflow-oriented walkthrough, see [Plugin development](../developer-guide/plugin-development.md).

## Pages

| Page | Contents |
| --- | --- |
| [Lifecycle and Core services](lifecycle-and-core.md) | Plugin entry, Host API, descriptors, `backlane.core`, `plugin-state`, `localization` |
| [Platform scoped services](platform-services.md) | `config`, `storage`, `runtime-info`, `diagnostics`, `scheduler`, `commands`, `notifications` |
| [Interop and memory](interop-and-memory.md) | `interop.signature`, `interop.hook`, `interop.patch`, memory grants |
| [Inter-plugin IPC](ipc.md) | `backlane.ipc` |
| [WebSocket broadcast](websocket.md) | `backlane.websocket` |
| [Loopback web applications](web.md) | `backlane.web` |
| [UI services](ui-services.md) | `backlane.ui`, `window`, `font`, `texture`, `input` |
| [UE5 services](ue5-services.md) | `ue5.build`, `ahud`, `framework`, `process-event`, `names`, `objects`, `world` |
| [Manifest and capabilities](manifest-and-capabilities.md) | Manifest v2 schema, capability mapping, status codes |

## ABI conventions

- The headers are pure C (`extern "C"`) and compile from both C and C++. C++ may additionally include `<backlane/sdk/cpp.hpp>`.
- The calling convention macro `BACKLANE_CALL` is `__cdecl` on Win32.
- The plugin export macro `BACKLANE_SDK_EXPORT` (`__declspec(dllexport)`).
- Never pass STL types, exceptions, RTTI objects, raw UE objects or `ImGuiContext*` across the DLL boundary.

### Version constants (`version.h`)

| Constant | Value |
| --- | --- |
| `BACKLANE_SDK_VERSION_STRING` | The configured release version (official tag builds match the tag, for example `"1.0.1"`) |
| `BACKLANE_PLUGIN_API_V1_MAJOR` | `1` |
| `BACKLANE_PLUGIN_API_V1_MINOR` | `0` |
| `BACKLANE_PLUGIN_V1_ENTRY_NAME` | `"BacklanePluginEntryV1"` |

## Base types (`base.h`)

```c
typedef struct BacklaneStringViewV1 { const char* data; size_t size; } BacklaneStringViewV1;
typedef struct BacklaneByteSpanV1 { const uint8_t* data; size_t size; } BacklaneByteSpanV1;
typedef struct BacklaneMutableByteSpanV1 { uint8_t* data; size_t size; } BacklaneMutableByteSpanV1;
typedef struct BacklaneGenerationHandleV1 { uint64_t id; uint64_t generation; } BacklaneGenerationHandleV1;
```

### Status codes `BacklaneStatusCodeV1`

```c
typedef struct BacklaneStatusV1 { uint32_t code; uint32_t reserved; BacklaneStringViewV1 message; } BacklaneStatusV1;
```

| Value | Name | Meaning |
| --- | --- | --- |
| 0 | `BACKLANE_STATUS_V1_OK` | Success |
| 1 | `BACKLANE_STATUS_V1_INVALID_ARGUMENT` | Invalid argument |
| 2 | `BACKLANE_STATUS_V1_UNAVAILABLE` | The service / Feature is not published yet or has degraded |
| 3 | `BACKLANE_STATUS_V1_NOT_FOUND` | The target does not exist (for example no saved document, stale cursor) |
| 4 | `BACKLANE_STATUS_V1_BUFFER_TOO_SMALL` | Buffer too small (used with the two-phase buffer protocol) |
| 5 | `BACKLANE_STATUS_V1_FAILED` | Generic failure |
| 6 | `BACKLANE_STATUS_V1_TIMEOUT` | Timeout |
| 7 | `BACKLANE_STATUS_V1_PERMISSION_DENIED` | Not authorized (missing capability / grant) |
| 8 | `BACKLANE_STATUS_V1_CONFLICT` | Conflict |
| 9 | `BACKLANE_STATUS_V1_CANCELLED` | Cancelled |

C++ helpers: `backlane::sdk::Ok()`, `Succeeded(status)`.

### Feature state `BacklaneFeatureStateV1`

`BACKLANE_FEATURE_V1_UNAVAILABLE = 0`, `BACKLANE_FEATURE_V1_AVAILABLE = 1`. Used for `feature_state(feature_id)` queries.

### Allocator `BacklaneAllocatorV1`

The host exposes `allocate` / `reallocate` / `release` through `BacklaneHostApiV1::allocator`. **Memory allocated by the host is released by the host allocator.**

## Service query model

The host `BacklaneHostApiV1::query_service(host_context, service_id, minimum_version, &table)` returns an opaque service table pointer. Every service table begins with the same three-field prefix:

```c
uint32_t struct_size;      // actual size of this table
uint32_t service_version;  // version of this table
void*    user;             // passed back as the first argument to every function call
```

**Before calling a field**, verify that `struct_size` covers it and `service_version` meets the requested minimum_version. The C++ wrapper `backlane::sdk::Host::Query<Service>(id, 1)` checks the Host API, common service prefix, and minimum version, returning an empty `ServiceRef<Service>` on failure. It does not guarantee appended fields exist; check `struct_size` separately before using extensions such as `invoke`. The ABI does not provide old service tables or version aliases.

> [!IMPORTANT]
> A service table belongs to **one Host lifecycle generation**. A cached table from a stopped or replaced generation can only return `UNAVAILABLE` (scalar queries return 0), and it does not recover on a later Start generation. Query again after every lifecycle.

## Two-phase buffer protocol

Many functions that return variable-length data use a signature of the form `(..., char* destination, size_t* inout_size)` or `MutableByteSpan + size_t*`:

1. Call first with `destination = NULL` and `*inout_size = 0` → returns the required byte count (written to `*inout_size`), and the status is usually `OK` or `BUFFER_TOO_SMALL`.
2. Call again after allocating a buffer → the data is written and `*inout_size` is updated to the actual written length.

## Generation handle

`BacklaneGenerationHandleV1 { id, generation }` identifies a host resource or object snapshot. Every handle created by Platform / Interop / IPC is bound to a plugin generation; a stale handle is rejected instead of resolving to a later object identity. For resource lifetimes see [Architecture overview · Ownership and lifecycle](../developer-guide/architecture.md#ownership-and-lifecycle).

## Service index

| Service ID | Current version | Required capability | Reference |
| --- | --- | --- | --- |
| `backlane.core` | 1 | (memory operations also require `memory-read` / `memory-write`) | [Core](lifecycle-and-core.md#backlanecore) |
| `backlane.plugin-state` | 1 | `configuration` | [plugin-state](lifecycle-and-core.md#backlaneplugin-state) |
| `backlane.localization` | 1 | `ui` | [localization](lifecycle-and-core.md#backlanelocalization) |
| `backlane.config` | 1 | `configuration` | [config](platform-services.md#backlaneconfig) |
| `backlane.storage` | 1 | `storage` | [storage](platform-services.md#backlanestorage) |
| `backlane.json` | 1 | `json` | [json](platform-services.md#backlanejson) |
| `backlane.profile` | 1 | `json` | [profile](platform-services.md#backlaneprofile) |
| `backlane.runtime-info` | 1 | `runtime-info` | [runtime-info](platform-services.md#backlaneruntime-info) |
| `backlane.diagnostics` | 1 | `diagnostics` | [diagnostics](platform-services.md#backlanediagnostics) |
| `backlane.scheduler` | 1 | `scheduler` | [scheduler](platform-services.md#backlanescheduler) |
| `backlane.commands` | 1 | `commands` | [commands](platform-services.md#backlanecommands) |
| `backlane.notifications` | 1 | `notifications` | [notifications](platform-services.md#backlanenotifications) |
| `backlane.interop.signature` | 1 / 2 / 3 | `interop-signature` | [signature](interop-and-memory.md#backlaneinteropsignature) |
| `backlane.interop.hook` | 1 | `interop-hook` | [hook](interop-and-memory.md#backlaneinterophook) |
| `backlane.interop.patch` | 1 | `interop-patch` | [patch](interop-and-memory.md#backlaneinteroppatch) |
| `backlane.mcp` | 1 | `mcp` | [mcp](../../../include/backlane/sdk/services/mcp.h) |
| `backlane.game-lifecycle` | 1 | `game-events` | [game-lifecycle](../../../include/backlane/sdk/services/game_lifecycle.h) |
| `backlane.mods` | 1 | `mods` | [mods](../../../include/backlane/sdk/services/mods.h) |
| `backlane.ipc` | 1 | `ipc` | [ipc](ipc.md) |
| `backlane.websocket` | 1 | `websocket` | [websocket](websocket.md) |
| `backlane.web` | 1 | `web` | [web](web.md) |
| `backlane.ui` | 1 | `ui` | [ui](ui-services.md#backlaneui) |
| `backlane.window` | 1 | `ui-window` | [window](ui-services.md#backlanewindow) |
| `backlane.font` | 1 | `ui-font` | [font](ui-services.md#backlanefont) |
| `backlane.texture` | 1 | `ui-texture` | [texture](ui-services.md#backlanetexture) |
| `backlane.texture.gpu` | 1 | `ui-texture` | [texture.gpu](ui-services.md#backlanetexturegpu) |
| `backlane.input` | 1 | `input` | [input](ui-services.md#backlaneinput) |
| `backlane.ue5.build` | 1 | `ue5-build` | [ue5.build](ue5-services.md#backlaneue5build) |
| `backlane.ue5.ahud` | 1 | `ue5-ahud` | [ue5.ahud](ue5-services.md#backlaneue5ahud) |
| `backlane.ue5.framework` | 1 | `game-events` | [ue5.framework](ue5-services.md#backlaneue5framework) |
| `backlane.ue5.process-event` | 1 | `game-events` | [ue5.process-event](ue5-services.md#backlaneue5process-event) |
| `backlane.ue5.names` | 2 | `ue5-names` | [ue5.names](ue5-services.md#backlaneue5names) |
| `backlane.ue5.objects` | 1 | `ue5-objects` | [ue5.objects](ue5-services.md#backlaneue5objects) |
| `backlane.ue5.world` | 1 | `ue5-world` | [ue5.world](ue5-services.md#backlaneue5world) |
| `backlane.ue5.assets` | 1 | `ue5-assets` | [ue5.assets](ue5-services.md#backlaneue5assets) |
| `backlane.ue5.streaming-source` | 1 | `ue5-streaming-source` | [ue5.streaming-source](ue5-services.md#backlaneue5streaming-source) |

Services are versioned independently: `backlane.ue5.names` currently uses version 2, `backlane.interop.signature` supports versions 1 / 2 / 3, and the other listed services currently use version 1. An optional service may still be unavailable because of capabilities, the active Profile or a Feature gate, and plugins must degrade per service.
