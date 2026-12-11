# Manifest and capabilities

Schema: [`schemas/plugin-manifest.schema.json`](../../../schemas/plugin-manifest.schema.json); capability policy source: `src/plugin/plugin_capability_policy.cpp`. For the workflow, see [Plugin development](../developer-guide/plugin-development.md).

## Manifest v2

Every plugin directory package must contain `manifest.json` (`schemaVersion` is always `2`).

### Fields

| Field | Required | Description |
| --- | --- | --- |
| `schemaVersion` | ✅ | Constant `2` |
| `id` | ✅ | Plugin ID: `<author>.<plugin>`, exactly two lowercase kebab labels (for example `b1ank.status-bar`, `backlane.memory-dump`), 3–128 characters; the first segment is the author namespace, and source-tracking prefixes (`local`, `builtin`, `plugin`), reverse-domain names and any third segment are rejected |
| `name` | ✅ | Display name, 1–128 characters |
| `description` | No | Plugin summary, 1–512 characters; the host shows it in the "About" section of the plugin details |
| `version` | ✅ | SemVer string |
| `entry` | ✅ | Entry DLL file name; must end with `.dll` |
| `api` | ✅ | `{ "major", "minMinor", "maxMinor" }`, declares the supported plugin API version range |
| `games` | ✅ | Array of target game ids (1–16 entries, for example `["sp"]`) |
| `builds` | ✅ | Build compatibility declaration (for example `["sp-*"]` or an exact fingerprint); each pattern belongs to a declared game |
| `loadPhase` | ✅ | Currently only `"game-ready"` is allowed |
| `author` | — | Author name |
| `license` | — | A single SPDX license identifier (**required for public distribution**) |
| `audience` | — | `"user"` or `"developer"` |
| `dependencies` | — | Array of plugin dependencies, see below |
| `services` | — | Array of required services, see below |
| `capabilities` | — | Array of declared capabilities (unique, ≤64 entries) |

### Dependencies and services

```jsonc
// dependencies[] element
{ "id": "<pluginId>", "version": "<range>", "optional": false }
// services[] element
{ "id": "<qualifiedId>", "minVersion": 1, "optional": false }
```

### Example

```json
{
  "schemaVersion": 2,
  "id": "example.my-plugin",
  "name": "My Plugin",
  "description": "Shows current object diagnostics.",
  "author": "Me",
  "license": "MIT",
  "version": "1.0.0",
  "entry": "plugin.dll",
  "api": {"major": 1, "minMinor": 0, "maxMinor": 0},
  "games": ["sp"],
  "builds": ["sp-*"],
  "loadPhase": "game-ready",
  "services": [
    {"id": "backlane.ui", "minVersion": 1},
    {"id": "backlane.ue5.objects", "minVersion": 1, "optional": true}
  ],
  "capabilities": ["ui", "ue5-objects"]
}
```

## Loading rules

- A plugin must be a **directory package that contains a manifest**; a root-level DLL and a directory without a manifest are not loaded.
- During loading the whole package is copied into an immutable shadow generation; after the file handle is opened, the entry and resource paths are validated once more and must still resolve inside the package root.
- Before activation, static and supported delay-load imports, private CRT and system DLLs, and already-loaded modules with the same name are pre-checked; dependency conflicts that resist isolation are rejected.

`DiscoverPluginCatalog` validates `games`, `builds`, the API range and service versions only when the caller passes a `PluginCompatibilityContext`. The current production Runtime does not pass that context when it discovers local plugins, so `builds` is parsed but never used to block loading. Plugins must rely on service availability, signature checks and layout validation for actual degradation.

## Capability enforcement

Capabilities constrain **service visibility and resource ownership** (they are not a native code sandbox). Validation happens before the DLL is mapped. Any of the following makes the plugin's authorization **unenforceable / rejected**:

- The plugin declares an **unknown capability**.
- A required service that is **not optional** and is not `backlane.core` has no corresponding capability mapping.
- A required non-optional service has a mapping, but the plugin **does not declare** the corresponding capability.
- `schemaVersion` is not the current value (`2`).

If the plugin queries a service it is not authorized for at runtime, the call returns `BACKLANE_STATUS_V1_PERMISSION_DENIED` (distinct from `UNAVAILABLE`, which means the service is not published yet).

> [!NOTE]
> A service declared with `optional: true` does not take part in the enforcement mapping checks above, and its unavailability does not block plugin loading — this is how graceful degradation works.

## Capability mapping

Every required (non-optional) service needs the capability listed in the table below:

| Service ID | Required capability |
| --- | --- |
| `backlane.core` | (none; for `read_memory` / `write_memory` see the memory grants below) |
| `backlane.plugin-state` | `configuration` |
| `backlane.config` | `configuration` |
| `backlane.storage` | `storage` |
| `backlane.json` | `json` |
| `backlane.profile` | `json` |
| `backlane.runtime-info` | `runtime-info` |
| `backlane.diagnostics` | `diagnostics` |
| `backlane.scheduler` | `scheduler` |
| `backlane.mcp` | `mcp` |
| `backlane.mods` | `mods` |
| `backlane.game-lifecycle` | `game-events` |
| `backlane.texture.gpu` | `ui-texture` |
| `backlane.ipc` | `ipc` |
| `backlane.websocket` | `websocket` |
| `backlane.web` | `web` |
| `backlane.commands` | `commands` |
| `backlane.notifications` | `notifications` |
| `backlane.interop.signature` | `interop-signature` |
| `backlane.interop.hook` | `interop-hook` |
| `backlane.interop.patch` | `interop-patch` |
| `backlane.ui` | `ui` |
| `backlane.localization` | `ui` |
| `backlane.window` | `ui-window` |
| `backlane.font` | `ui-font` |
| `backlane.texture` | `ui-texture` |
| `backlane.input` | `input` |
| `backlane.ue5.build` | `ue5-build` |
| `backlane.ue5.ahud` | `ue5-ahud` |
| `backlane.ue5.framework` | `game-events` |
| `backlane.ue5.process-event` | `game-events` |
| `backlane.ue5.names` | `ue5-names` |
| `backlane.ue5.objects` | `ue5-objects` |
| `backlane.ue5.world` | `ue5-world` |
| `backlane.ue5.assets` | `ue5-assets` |
| `backlane.ue5.streaming-source` | `ue5-streaming-source` |

### Standalone grants (not bound to service queries)

| capability | Grants |
| --- | --- |
| `memory-read` | `read_memory` on `backlane.core` |
| `memory-write` | `write_memory` on `backlane.core` |
| `entity-esp` | ABI v1 compatible `backlane.ui` ESP draw calls (`draw_entity_bbox` / `draw_entity_box3d` / `draw_entity_label`); new plugins should declare `ue5-ahud` and subscribe to `backlane.ue5.ahud` |

These three capabilities are known capabilities, but they are not derived automatically from the service mapping — a plugin declares them explicitly in `capabilities` when it needs them.

## Status codes

Plugin calls return `BacklaneStatusV1`; for the `code` values see [API reference overview · Status codes](README.md#status-codes-backlanestatuscodev1). Two common codes related to authorization:

- `BACKLANE_STATUS_V1_PERMISSION_DENIED` — the required capability / grant is not declared.
- `BACKLANE_STATUS_V1_UNAVAILABLE` — the service / Feature is not published yet or has degraded.
