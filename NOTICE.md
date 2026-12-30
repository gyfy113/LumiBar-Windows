# 来源与许可

LumiBar 是基于 [BatteryHub v1.1.4](https://github.com/krisgfx9/Wireless-Device-Battery-Monitor/tree/v1.1.4) 的独立 Windows 修改版，沿用 GPL v3，详见 LICENSE。原作者和贡献者保留原有权利。原版说明见 README.upstream.md。

中文以原项目主分支 2c90c5c 为基础，选取并校订了 [fuyue521 中文版](https://github.com/fuyue521/Wireless-Device-Battery-Monitor-CN) 的 lang/zh-CN.txt 部分译文。设备图形保留上游源文件的标注，包括 src/widget.cpp 中的 SVG Repo 耳机图形。系统字体由 Windows 提供。

2026-12-19 本地预览加入 Windows 独立命名、配置及历史复制、更新限制、原创 A 至 D 图标与模拟展示页。未包含 TranslucentTB 二进制或代码，未代表上游发布。

2026-12-19 的 0.3.0 任务栏实验使用 Windows XAML Diagnostics 和 Windows.UI.Xaml。接口和控件名称参考 [TranslucentTB](https://github.com/TranslucentTB/TranslucentTB) 及 [Windows 11 taskbar styling guide](https://github.com/ramensoftware/windows-11-taskbar-styling-guide)。未捆绑 Windhawk 或 TranslucentTB。

2026-12-21 的 0.7.1 炽壳魔术师本地构建支持通过 `scripts/chike_codec.py` 在本机可选生成 `third_party/chike.h`（已加入 `.gitignore`，不随源码仓库提供）。因外部 `keylinker-local-codec.js` 未附带 GPL 兼容许可证，该生成文件及含该模块的二进制仅供个人本机使用，不得公开发布。

2026-12-30，LumiBar 1.0.0（gyfy113/LumiBar-Windows）更新托盘定位、测试样例和公开构建流程。保留上游版权与 GPL v3 许可。公开构建排除炽壳可选解码器和 BatteryHub 更新模块。
