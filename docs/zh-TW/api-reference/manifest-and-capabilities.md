# Manifest 與 capability

對應 schema：[`schemas/plugin-manifest.schema.json`](../../../schemas/plugin-manifest.schema.json)，capability 策略源：`src/plugin/plugin_capability_policy.cpp`，流程見[插件開發](../developer-guide/plugin-development.md)

## Manifest v2

每個插件目錄包必須含 `manifest.json`（`schemaVersion` 固定為 `2`）

### 欄位

| 欄位 | 必填 | 說明 |
| --- | --- | --- |
| `schemaVersion` | ✅ | 常量 `2` |
| `id` | ✅ | 插件 ID：`<作者>.<插件名>`，固定兩段小寫 kebab 標籤（如 `b1ank.status-bar`、`backlane.memory-dump`），3–128 字元，第一段是作者命名空間，來源段 `local` / `builtin` / `plugin`、反域名前綴與任何第三段都被拒絕 |
| `name` | ✅ | 顯示名，1–128 字元 |
| `description` | 否 | 插件簡介，1–512 字元，宿主在插件詳情的「關於」區域顯示 |
| `version` | ✅ | SemVer 字串 |
| `entry` | ✅ | 入口 DLL 檔名，必須以 `.dll` 結尾 |
| `api` | ✅ | `{ "major", "minMinor", "maxMinor" }`，宣告支援的插件 API 版本範圍 |
| `games` | ✅ | 目標 game id 陣列（1–16 項，如 `["sp"]`） |
| `builds` | ✅ | build 相容性宣告（如 `["sp-*"]` 或精確 fingerprint），每個模式屬於一個已宣告 game |
| `loadPhase` | ✅ | 目前只允許 `"game-ready"` |
| `author` | — | 作者名 |
| `license` | — | 單個 SPDX license identifier（**公開分發時必填**） |
| `audience` | — | `"user"` 或 `"developer"` |
| `dependencies` | — | 插件相依陣列，見下 |
| `services` | — | 所需服務陣列，見下 |
| `capabilities` | — | 宣告的 capability 陣列（唯一，≤64 項） |

### 相依與服務

```jsonc
// dependencies[] 元素
{ "id": "<pluginId>", "version": "<range>", "optional": false }
// services[] 元素
{ "id": "<qualifiedId>", "minVersion": 1, "optional": false }
```

### 範例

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

## 載入規則

- 插件必須是**含 Manifest 的目錄包**，根級 DLL 與無 Manifest 的目錄不會被載入
- 載入時整個包被複製到不可變影子 generation，入口與資源路徑在開啟檔案 handle 後再次驗證仍位於包根目錄內
- 啟用前預檢 static / 受支援 delay-load import、private CRT / system DLL 與同名已載入模組，無法隔離的相依衝突會被拒絕

`DiscoverPluginCatalog` 只在呼叫方傳入 `PluginCompatibilityContext` 時才校驗 `games`、`builds`、API 範圍和服務版本，當前生產 Runtime 發現本機插件時沒有傳入該上下文，因此 `builds` 會被解析，但不會用來阻止載入，插件必須依靠服務可用性、簽章和布局校驗做實際降級

## Capability 強制校驗

capability 約束**服務可見性與資源歸屬**（不是 native 程式碼沙箱），校驗發生在 DLL 映射前，以下任一情況導致該插件的授權**不可強制執行 / 被拒絕**：

- 宣告了**未知 capability**
- 某個**非可選**、且非 `backlane.core` 的 required service 沒有對應 capability 映射
- 某個非可選 required service 有映射，但插件**沒有宣告**對應 capability
- `schemaVersion` 不是當前值（`2`）

執行時若查詢未授權的服務，回傳 `BACKLANE_STATUS_V1_PERMISSION_DENIED`（與尚未發布時的 `UNAVAILABLE` 區分）

> [!NOTE]
> 宣告為 `optional: true` 的 service 不參與上述強制映射檢查，其不可用也不會阻止插件載入——用於優雅降級

## Capability 映射

每個（非可選）required service 需要下表對應的 capability：

| Service ID | 所需 capability |
| --- | --- |
| `backlane.core` | （無需，`read_memory` / `write_memory` 另見下方記憶體 grant） |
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
| `backlane.ue5.streaming-source` | `ue5-streaming-source` |
| `backlane.ue5.assets` | `ue5-assets` |

### 獨立 grant（不繫結服務查詢）

| capability | 授予 |
| --- | --- |
| `memory-read` | `backlane.core` 的 `read_memory` |
| `memory-write` | `backlane.core` 的 `write_memory` |
| `ui-overlay` | 插件視窗被關閉或在插件列表裡隱藏後仍然每影格呼叫 `on_draw`，只用於繪製 `overlay_*` 疊加層（HUD、狀態列），此時 `begin_window` 回傳 0、不開啟任何視窗 |
| `entity-esp` | ABI v1 相容的 `backlane.ui` ESP 繪製呼叫（`draw_entity_bbox` / `draw_entity_box3d` / `draw_entity_label`），新插件應宣告 `ue5-ahud` 並訂閱 `backlane.ue5.ahud` |

以上四個 capability 是已知 capability，但不透過 service 映射自動衍生——插件按需在 `capabilities` 中顯式宣告

## 狀態碼

插件呼叫回傳 `BacklaneStatusV1`，`code` 取值見 [API 參考總覽 · 狀態碼](README.md#狀態碼-backlanestatuscodev1)，與授權相關的兩個常見碼：

- `BACKLANE_STATUS_V1_PERMISSION_DENIED` — 未宣告所需 capability / grant
- `BACKLANE_STATUS_V1_UNAVAILABLE` — 服務 / Feature 尚未發布或已降級

`backlane.mods` v1 需要 `mods` capability，執行緒與開關語意見[生命週期與 Core 服務](lifecycle-and-core.md)
