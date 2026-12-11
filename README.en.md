<div align="center">

<img src="logo.png" alt="Backlane" width="256" height="256" />

# Backlane

**A stable, flexible, and open plugin platform for Silver Palace**

<a href="https://discord.gg/tfeh8QQ9Vy"><img src="https://img.shields.io/badge/Discord-Join%20the%20community-5865F2?style=for-the-badge&logo=discord&logoColor=white" alt="Join the Backlane Discord" /></a>

<p align="center">
  <a href="README.md">繁體中文</a> · <a href="README.zh-CN.md">简体中文</a> · <strong>English</strong>
</p>

<p align="center">
  <a href="docs/en/user-guide/README.md">User guide</a> ·
  <a href="docs/en/user-guide/third-party-plugins.md">Third-party plugins</a> ·
  <a href="docs/en/developer-guide/README.md">Developer guide</a> ·
  <a href="docs/en/api-reference/README.md">API reference</a> ·
  <a href="docs/en/user-guide/quickstart.md">Quickstart</a>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/platform-Windows%20x64-0078D6?logo=windows" alt="Platform" />
  <img src="https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus" alt="C++20" />
  <img src="https://img.shields.io/badge/plugin%20ABI-v1-success" alt="Plugin ABI v1" />
  <a href="LICENSE"><img src="https://img.shields.io/badge/License-AGPL--3.0--only-blue" alt="License" /></a>
</p>

</div>

---

## ⚠️ Disclaimer and risk notice

> [!NOTE]
> Backlane is a tool **for research, diagnostics, and plugin development**, and it must not be used for cheating.
> Memory reads and writes, hooks, patches, and entity scans modify or read the runtime state of other processes, which may crash the game, corrupt data, or get an account banned.
> Logs, crash dumps, Profile data, and diagnostic bundles **may contain sensitive information**; review and redact them before sharing.

> [!CAUTION]
>
> According to the [Silver Palace Fair Play Statement](https://silverpalace.elementagames.com/en-us/newsDetail?id=161):
>
> 1. The use of third-party tools or software for automation, including unattended gameplay, simulated inputs or data modification, is strictly prohibited.
>
> 2. Exploiting game glitches or bugs to gain virtual items, currency or character progression benefits is prohibited. Please report any bugs through official channels.
>
> 3. Creating, distributing or selling cheats, hacks or cheating software, or assisting others in doing so, is strictly prohibited.
>
> **You should fully understand and voluntarily accept all risks that may arise from using this tool.**

## 🧾 Open-source license

This project is distributed under the [**GNU Affero General Public License v3.0 (AGPL-3.0-only)**](LICENSE). Third-party components and their respective licenses are listed in [`NOTICE`](NOTICE) and `third_party/licenses/`.

## ☕ Support us

If Backlane is useful to you, you can support the project's continued maintenance:

<p>
  <a href="https://afdian.com/a/bananachicken"><img height="40" style="height:40px;border:0;" src="https://pic1.afdiancdn.com/static/img/welcome/button-sponsorme.png" alt="Support me on Afdian"></a>
  <a href='https://ko-fi.com/L1F621P7S2' target='_blank'><img height='40' style='border:0;height:40px;' src='https://storage.ko-fi.com/cdn/kofi6.png?v=6' alt='Buy Me a Coffee at ko-fi.com' /></a>
</p>

## ✨ Features

- 🚀 **Installation and updates**: extract the runtime package and attach the launcher to the game with inject mode, which writes nothing into the game directory; proxy mode is still available, and later versions update from inside the launcher.
- 🪟 **In-game management UI**: press `Insert` to open the Chinese or English UI and manage plugin enablement, disabling, reload, and settings in one place.
- 🌐 **Third-party plugin downloads**: browse and install community plugins under **Plugins > Available**, upgrade them under **Updates**, and add trusted plugin sources yourself.
- 🔌 **Practical built-in plugins**: the package ships 4 plugins covering system and frame performance monitoring, DLL loading, module dumps, and resource key diagnostics — all disabled by default and enabled on demand.
- 🧩 **Open plugin framework**: a pure C ABI v1 SDK and unified V1 services, so a plugin project needs neither the runtime source nor the C++ ABI.
- 🔍 **Memory analysis and developer tools**: inspect process modules, PE sections, and memory regions, with a byte signature scan, an offline TestHost, and other developer tools.

### 🔌 Built-in plugins

The runtime package ships **4** built-in plugins, all disabled by default and enabled on demand. Each plugin is described in detail under [built-in plugins](docs/en/user-guide/built-in-plugins.md).

**UI and information**

| Plugin | Purpose |
| --- | --- |
| **Status Bar** | Liquid-glass status bar: frame rate, 1% low, time, CPU/memory/GPU load, clocks, temperature, and power |

**Developer tools**

| Plugin | Purpose |
| --- | --- |
| **DLL Loader** | Loads a configured native DLL and releases its loading reference with the plugin lifecycle; visible only in developer mode |
| **Memory Dump** | Exports the game module's memory image and metadata; visible only in developer mode |
| **AES Keys** | Collects and exports resource encryption keys, and checks local containers for missing keys; visible only in developer mode |

### 🌐 Third-party plugins

Press `Insert` to open **Plugins**, and you can handle day-to-day third-party plugin management:

| Page | What it is for |
| --- | --- |
| **Available** | Search for plugins and download and install them |
| **Updates** | See new versions of installed plugins |
| **Installed** | Enable, disable, reload, or uninstall plugins |
| **Third-party plugins** | Add, disable, or remove plugin sources |

The runtime package ships no plugin sources by default; the configuration file is `Backlane\plugin-repositories.json`. You can add your own trusted HTTPS plugin sources with `sp` support in the UI. See [third-party plugins](docs/en/user-guide/third-party-plugins.md) for the full steps.

> [!WARNING]
> Third-party plugins are native DLLs that run inside the game process, not sandboxed scripts. The plugin catalog and plugin packages currently carry no publisher signature; Backlane validates the download address, ZIP paths, Manifest, version, and game and API match, but these checks cannot prove that a plugin is safe. Install only plugins from sources and authors you trust.

## 🚀 Quickstart

> [!NOTE]
> Regular users do not need to build from source. Download `Backlane-<version>-runtime.zip`, extract it completely, run the bundled `BacklaneLauncher.exe`, then confirm the paths on the **Launch** page and attach to the game with **Inject mode** — the default recommendation, which writes nothing into the game directory.

1. Download and **fully extract** the runtime package (do not run it from inside the archive, and do not take only `BacklaneLauncher.exe`); see [installation and updates](docs/en/user-guide/installation.md).
2. On the launcher's **Launch** page, confirm the two paths at the top: **Launcher directory** points at the official `Launcher.exe`, and **Game directory** points at the folder that directly contains `SilverPalaceClient-Win64-Shipping.exe`. Use the button on the right to repick either one.
3. Keep the default **Inject mode** and pick the button that matches the game's current state:
   - Game not running: click **Launch and attach**; the launcher starts the official launcher, waits for the `SilverPalaceClient-Win64-Shipping.exe` it just created, then maps the core in.
   - Game already running: click **Inject into running process**, which maps the core only and does not restart the game.
   - Want the proxy inside the game directory so a shortcut always brings Backlane along: switch to **Proxy mode** and click **Install**. The two modes are exclusive — while the proxy is enabled the inject actions are disabled, so disable it on the proxy page first.
4. Start the game as usual and press `Insert` to open the management UI.
5. Plugins: enable built-in plugins under **Plugins > Installed**; install community plugins from **Plugins > Available** and enable them under **Installed**; upgrade under **Plugins > Updates**.


Building from source (developers):

```powershell
.\build.cmd
```

`build.cmd` is a thin wrapper around the only supported build path (CMake preset `windows-vs2022` plus `windows-relwithdebinfo`); configuring then building produces a directly deployable runtime package. By default it builds only Runtime, Tools, and SDK; enable developer fixtures and PDBs on demand with `build.cmd fixtures|symbols`. See [building from source](docs/en/developer-guide/building.md) for details.

## 📚 Documentation

| Documentation set | Audience | Contents |
| --- | --- | --- |
| [📘 User guide](docs/en/user-guide/README.md) | Users | Installation, built-in and third-party plugins, updates, configuration, and troubleshooting |
| [🛠️ Developer guide](docs/en/developer-guide/README.md) | Plugin authors and framework contributors | Plugin development and distribution, building from source, architecture, and the contribution workflow |
| [📑 API reference](docs/en/api-reference/README.md) | Plugin authors | The complete pure C ABI v1: lifecycle, all service tables, Manifest, and capability |

Project-level references: [architecture overview](docs/en/developer-guide/architecture.md) (module boundaries and dependency direction) and [`AGENTS.md`](AGENTS.md) (collaboration conventions).

## ❓ FAQ

> [!TIP]
> For more questions, see [troubleshooting and FAQ](docs/en/user-guide/troubleshooting.md).

- **`Insert` does nothing?** Change the main window hotkey under the launcher's **Settings → Startup settings** by pressing a key; you can also edit `[Platform] ToggleKey` in `backlane.ini` (a Win32 virtual-key code, default `45` = `VK_INSERT`).
- **Inject mode buttons stay disabled?** The inject actions are disabled while the proxy is enabled: go to **Launch → Proxy mode**, click **Disable**, and exit the game first. **Launch and attach** only works when no `SilverPalaceClient-Win64-Shipping.exe` is running; if the game is already running, use **Inject into running process**.
- **No plugins under Available?** Go to **Plugins > Third-party plugins** and add a plugin source with `sp` support, then confirm that both the master switch and the plugin source are enabled, then return to **Available** and click refresh. See [third-party plugins](docs/en/user-guide/third-party-plugins.md) for details.
- **Third-party plugin installation failed?** The usual causes are an unavailable download address, a wrong ZIP structure, or a plugin ID, version, game, or API that does not match the catalog. The UI shows the failure reason, and the detailed record is in `Backlane\backlane-platform.log`.
- **Plugin failed to load?** Confirm that it is a directory package containing `manifest.json`; root-level DLLs and directories without a Manifest are not loaded.
- **A game-dependent feature shows as unavailable?** This usually means the active Profile lacks the required signature, or symbol or layout validation did not pass. See [UE5 Profile](docs/en/user-guide/ue5-profiles.md).

## 💬 Community

**Discord:** [https://discord.gg/tfeh8QQ9Vy](https://discord.gg/tfeh8QQ9Vy)

The Discord server is where releases land first and where install problems actually get solved, usually faster than a GitHub issue because someone can read your log in real time.

> [!TIP]
> When you ask for help, post the runtime version, the plugin (or "built-in"), your UE5 Profile, and the relevant log lines. A report with the log attached usually gets an answer in one round instead of five.

## 💡 Notes

- Only **Windows x64** is supported. Running plugins needs only the installed SDK, not the runtime source.
- Real-time process tools (`write` / `patch` / `protect` / `alloc` / `free`) modify the target process and are not part of normal use; use them **only on your own test processes**.
- The main repository has exactly **one** supported build path; do not create temporary CMake / NMake build trees.

## 💻 Development guide

- [Building from source](docs/en/developer-guide/building.md) — environment, `build.cmd`, validation, and release packaging
- [Architecture overview](docs/en/developer-guide/architecture.md) — thread domains, ServiceGraph, ownership, and the ABI boundary
- [Plugin development](docs/en/developer-guide/plugin-development.md) — SDK, Manifest, capability, lifecycle, and hot reload
- [Distributing third-party plugins](docs/en/developer-guide/plugin-distribution.md) — packaging a ZIP, configuring the online plugin source JSON, publishing, and validation
- [Contributing guide](docs/en/developer-guide/contributing.md) — workflow, commit conventions, code boundaries, and validation gates

To start a standalone plugin repository, use one of the three standalone SDK examples in [`examples/`](examples/README.md).

## ❤️ Credits

Backlane uses the following open-source components at runtime or in its distribution packages (full license texts in [`NOTICE`](NOTICE) and `third_party/licenses/`):

**Runtime and UI**

- [Dear ImGui](https://github.com/ocornut/imgui) — embedded graphical UI
- [MinHook](https://github.com/TsudaKageyu/minhook), including Hacker Disassembler Engine 32/64 — function hooking and instruction-length decoding
- [nlohmann/json](https://github.com/nlohmann/json) and [JSON schema validator](https://github.com/pboettch/json-schema-validator) — JSON parsing and Profile / Manifest Schema validation
- [BLAKE3](https://github.com/BLAKE3-team/BLAKE3) — content hashing for mod compatibility containers and mod fingerprints
- [miniz](https://github.com/richgel999/miniz) — plugin package ZIP parsing
- [Noto Sans CJK](https://github.com/notofonts/noto-cjk) — Chinese and English UI font

**Launcher**

- [libarchive](https://github.com/libarchive/libarchive), [XZ Utils liblzma](https://github.com/tukaani-project/xz), and [zlib](https://zlib.net/) — mod and plugin archive extraction

**Inspiration**

- [Dalamud](https://github.com/goatcorp/Dalamud) — source of inspiration
