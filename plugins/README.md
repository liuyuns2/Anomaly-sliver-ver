# 内建插件

本目录拥有随 `GameRuntime` 组件发布的产品插件。当前适用游戏标识为 `sp`，面向用户的插件包括：

- `StatusBar`：系统与帧性能状态条

随运行包安装、仅在会话开发者模式启用时显示的调试插件：

- `DllLoader`
- `MemoryDump`
- `AesKeys`：Silver Palace 资源密钥采集、导出与缺失包列表

`ModManager` 保留完整源码、资源与构建 target，但标记为 `NO_RELEASE`，不进入运行包或平台预览；启动器模组入口及相关设置暂时隐藏。

`testplugins` 构建开关保留，当前未登记游戏专用测试插件。通用宿主、渲染和插件验证使用 `build.cmd fixtures` 构建。

SDK 教学插件属于 [`examples/`](../examples/README.md)，不安装进游戏运行时。上述开发者工具的 manifest 使用 `"audience": "developer"`，因此管理界面仅在会话开发者模式启用时展示它们。
