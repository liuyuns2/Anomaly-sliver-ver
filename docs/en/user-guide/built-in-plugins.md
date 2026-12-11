# Built-in plugins

The runtime ships the following packages; all use game id `sp`.

| Package | Purpose |
| --- | --- |
| `DllLoader` | Developer DLL loading tool |
| `MemoryDump` | Module dump diagnostic tool |
| `StatusBar` | System and frame performance overlay |
| `AesKeys` | Resource key diagnostics, visible in developer mode |

`ModManager` is temporarily excluded from releases. Launcher also hides the Mods entry and its settings. Complete plugin source, resources and the build target remain available for development.

## Status Bar

`Status Bar` (`b1ank.status-bar`) displays frame rate, 1% low, time, memory load,
and supported CPU/GPU load, frequency, power and GPU temperature in a liquid glass
overlay. Each metric can be toggled independently, with six screen positions and
adjustable spacing.

Closing the settings window keeps the overlay visible. Reopen the window from
the plugin list to change settings. Disabling the plugin stops the overlay and
background sampler. Settings are stored in the plugin's private state directory
as `settings.txt`.

Sensors are sampled in the background once per second; unavailable metrics show
`--`. GPU frequency, temperature and power currently use NVIDIA NVML. Other
metrics remain available without supported hardware. The plugin does not require
a game Profile.

### DLL Loader

| | |
| --- | --- |
| **ID** | `backlane.dll-loader` |
| **Purpose** | Load the configured native DLL when the plugin is enabled or reloaded, and release the DLL's load reference when the plugin is disabled or reloaded. |
| **Required services** | `backlane.config`, `backlane.ui` |
| **Requires Profile** | No |

The default target is `dumper-7.dll`. Put the target DLL into `Backlane\plugins\DllLoader\` and enable the plugin to load it; you can also enter a package-relative or absolute path in the plugin window. A path change is only kept in memory during the render callback, so reload the plugin from the **Plugins** page afterwards, and the lifecycle saves the settings, releases the old DLL and then loads the new path. Clearing the path and reloading disables DLL loading.
