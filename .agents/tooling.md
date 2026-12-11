# 构建、测试与工具规则

## 主仓库标准构建

前置条件：Windows x64、Visual Studio 2022 C++ Build Tools、Windows SDK、CMake 3.22+，以及
PowerShell 7+（`pwsh`，供测试和脚本使用）。共享构建树固定为 `.build/windows-vs2022`，禁止新建
竞争性的主构建树。`build.cmd` 是下面序列的便捷包装，产物布局与 CI 一致；CI 为支持 sccache
专门使用 Ninja Multi-Config，本机继续使用 VS2022 preset：

```powershell
cmake --preset windows-vs2022
cmake --build --preset windows-relwithdebinfo --parallel
cmake --install .build\windows-vs2022 --config RelWithDebInfo `
  --prefix .build\windows-vs2022\game-package --component GameRuntime
```

默认构建只产出 Runtime、Tools、SDK 三个发布组件所需的 target。开发夹具（`fixtures`）、
开发者测试插件包（`testplugins`）与 PDB（`symbols`）都不属于任何发布组件，默认
不构建，只在需要时显式开启：`build.cmd fixtures|testplugins|symbols`，或在 configure
阶段传入 `BACKLANE_BUILD_TEST_FIXTURES=ON`、
`BACKLANE_BUILD_TEST_PLUGINS=ON`、`BACKLANE_BUILD_SYMBOLS=ON`。已移除 NTE 测试插件包，通用宿主与渲染验证继续通过 fixtures 开关构建。
`build.cmd package` 额外把 Tools、SDK（开启 symbols 时含 Symbols）暂存到
`.build\windows-vs2022\package`。

日常二进制位于 `.build/windows-vs2022/bin/RelWithDebInfo`，可部署 Runtime 位于
`.build/windows-vs2022/game-package`。

## 验证范围

验证应沿改动的 target、模块归属和依赖关系收敛：先构建直接受影响的 target，再运行对应的独立
契约、fixture 或集成验证。跨共享模块边界、构建图、公开 ABI 或发布打包的改动需要扩大到受影响的
依赖方和合同，但不因目录或模块名称自动升级为完整验证。

| 改动类型 | 最低验证 |
| --- | --- |
| 仅 Markdown | `git diff --check`，并检查链接和路径 |
| 单个实现单元或模块内行为 | 构建直接受影响的 target，并运行对应的独立验证程序或 fixture |
| 插件文案或本地化目录 | 构建该插件 target，运行 `pwsh -NoProfile -File tools/check_plugin_i18n.ps1 -Plugin <名字>` 与相关 fixture |
| 跨共享模块边界或公共合同 | 构建受影响模块及直接依赖方，运行两侧相关契约与集成验证 |
| CMake 或构建图 | 重新 configure，构建受影响 target，并运行受影响验证；仅在影响无法界定时扩大范围 |
| 公开 SDK/ABI | 构建 SDK 直接依赖方，运行 ABI、外部消费者及相关集成验证 |
| 内存安全、解析器、重载、所有权或停止 | 完成上述相关验证，并增加对应的定向 fixture、契约与降级路径验证 |
| 发布包 | 构建发布所需 target、运行相关合同/集成验证，再使用标准构建树运行 `tools/package_release.ps1` |

环境限制导致命令无法执行时，运行可执行的最强子集，并在完成说明中记录未执行命令及原因。
不能因为某个构建目录存在，就宣称发布包或真实游戏 Smoke 已验证。

## 项目工具

| 工具 | 用途 | 边界 |
| --- | --- | --- |
| `backlane-profile` | 离线诊断 fingerprint 和 Profile 校验 | fingerprint 只用于诊断/证据/cache，不作为 Profile 激活条件 |
| `backlane-plugin` | 校验或打包本地插件包 | 只处理受控目录；真实热重载前必须先校验 |
| `backlane-test-host` | 无游戏进程的插件生命周期测试 | 真实游戏进程之前的首选验证方式 |
| `backlane-inject` | 把 Runtime Core 手工映射进已经在运行的目标（`--list`、`--pid`、`--delivery`） | 目标只能是自有进程或玩家自己启动的本机游戏；失败不重启、不结束目标进程 |
| `backlane-cli` 只读命令 | `status`、`modules`、`sections`、`regions`、`scan`、`ue`、`read`、`chain`、`snapshot` | 目标只能是自有进程；snapshot 和日志可能含敏感路径/数据 |
| `backlane-cli` 修改命令 | `write`、`patch`、`protect`、`alloc`、`free` | 需要用户明确授权和自有测试目标；不得作为常规诊断手段 |
| `collect_diagnostics.ps1` | 生成脱敏诊断包 | 用 `pwsh -NoProfile -File` 启动；检查输入 Runtime 和输出路径，dump 必须人工审查 |
| `package_release.ps1` | staging Runtime、Tools、SDK 三个组件，并覆盖发布输出 | 用 `pwsh -NoProfile -File` 启动；仅在干净标准构建后，且指定明确版本/输出目录时运行 |
| `check_plugin_i18n.ps1` | 校验插件本地化：key 覆盖（含 `ScopedLabel`/`TextLocalized`/`LocalizedStatus` 等 helper 调用与 `window.`/`settings.` 等命名空间字面量）、`{N}` 占位符掩码与英文回退一致、残留中文字面量、manifest 回退语言与 `backlane.localization` 声明 | 只读；`-Plugin A,B` 指定插件，省略则检查 `plugins/` 下全部插件 |

所有工具脚本默认使用 `.build/windows-vs2022` 和其中的 `RelWithDebInfo` 二进制。只在有意使用
其他 artifact 时传入明确的工具路径；不要重新引入阶段命名或临时构建目录默认值。

## Git 操作

日常循环使用 `git status --short --branch`、`git diff --check`、`git diff --staged` 与
`git add <明确路径>`。仅在用户或任务流程明确要求提交时，创建原子、Conventional Commit 风格的提交。禁止暂存
`.build/`、`data/`、`runtime/`、日志、dump 或其他任务的未跟踪文件。

本机研究源码和研究插件放在 `.local/`，不接入默认构建、安装、平台预览或发布组件。
临时脚本、fixture、test、smoke、日志和研究构建产物统一放在 `.temp/`；两个目录都不提交。
本机通用契约验证读取 `.temp/fixtures/ue5-contract.profile.json`，夹具不进入源码发布或运行包
