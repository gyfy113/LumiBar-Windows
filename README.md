# LumiBar 1.1.0

在 Windows 任务栏查看鼠标、键盘、耳机和手柄电量。把指针移到电量上滚动，就能切换设备。点击可查看充电记录和续航趋势。

在「设置 → 桌面图标布局保护」中，先为每种屏幕组合手动保存一次。登录、解锁或切屏后的自动恢复默认关闭。开启后，桌面和显示配置连续稳定 2 秒才尝试恢复，最长等待 20 秒。自动排列开启、无档案或身份不明确时不会强行移动图标。保存会保留上一版，恢复前另存一次快照供撤销。

命令行支持只读查询 `--desktop-layout-status`、保存 `--desktop-layout-save`、恢复 `--desktop-layout-restore` 和撤销 `--desktop-layout-undo`。本地 `%LOCALAPPDATA%\LumiBar\desktop_layouts.json` 包含图标名称和路径，请勿公开分享。诊断日志 `desktop-layout.log` 仅记录时间和操作结果。

1.0.2 修复了登录时通知区域窗口尺寸为零，导致透明任务栏、白字和电量条都不显示的问题。

1.0.1 修复了多屏环境下副屏任务栏偶尔不透明的问题，会补扫遗漏的任务栏背景。

[下载 Windows x64 便携版](https://github.com/gyfy113/LumiBar-Windows/releases/latest) · [反馈问题](https://github.com/gyfy113/LumiBar-Windows/issues) · [来源与许可](NOTICE.md)

## 开始使用

1. 下载便携包，完整解压到独立目录。程序未签名，请先确认来源并核对发布页的 SHA-256。使用 BatteryHub 的用户请先退出旧程序。
2. 运行 `LumiBar.exe`。左键查看详情，右键打开快捷菜单，Shift 加右键打开完整菜单。也可运行 `LumiBar.exe --dashboard` 直接打开概览。
3. 在「设置 → 设备管理」调整顺序、隐藏休眠设备或设置提醒。默认显示两格，滚轮切换后移开指针 8 秒恢复排序。
4. 如需登录即启动，在「设置 → 常规 → 开机启动」启用当前用户的 `\LumiBarLogon` 计划任务。它以普通权限运行，无人为延迟，首次启动不会自行开启。

## 界面与任务栏

- **中文浅色界面**随窗口宽度切换为一至三列。支持低电量与充满提醒，可查看 24 小时、7 天和 30 天的历史。续航估算需要连续放电样本，设备只报告档位时保留原档位。
- **Windows 11 原生任务栏**同时参考通知区域窗口和 XAML 图标边界，避开托盘展开箭头。临时图标收起时，若旧边界挡住组件，就唤醒后台测量，完成后立即重新定位。
- **透明任务栏与白字**默认关闭。在「设置 → 任务栏显示」启用后，时钟和输入法指示字随主题调整，控件重建或变色后会尝试恢复。高对比度或 TranslucentTB 正在运行时让出控制。此功能依赖 Windows XAML 诊断接口，系统更新可能影响效果。关闭开关或退出程序可请求恢复原样。

## 设备支持

沿用 BatteryHub 的通用 HID、蓝牙、BLE、XInput 和厂商接收器驱动。能否读取取决于具体型号、固件和连接方式。已知的多连接设备会合并显示，接上线缆本身不会被当作充电证据。

| 实测设备 | 读取方式与限制 |
| --- | --- |
| ROG Harpe Ace Aim Lab Edition | 合并接收器与 USB 数据线，优先使用有效的有线读数 |
| Redmi Buds 6 青春版 | 分项显示左右耳与有效仓电量。开盖且有耳机入仓时可读到仓值，过期后隐藏。见 [Redmi 指南](docs/Redmi.md) |
| IROK MG68 MAX | 2.4 GHz 接收器可报告电量和插拔线充电状态 |
| iKF-V11 MAX | 接收器在线时被动读取 BLE 广播，需要开启电脑蓝牙，无需另行配对。电量来自耳机广播，未确认的充电标志不显示 |
| 炽壳魔术师 | 仅在个人可选构建中验证过四格电量与 USB 充电。公开版不含专用解码器，详见 [设备说明](docs/Devices.md) |

## 升级、备份与回退

LumiBar 不自动检查或安装 BatteryHub 更新。请从本项目发布页下载新版，保留旧目录，在旧版运行时将新版解压到另一目录，打开新版「版本管理.cmd」。也可在新版目录执行以下命令。

```powershell
powershell.exe -NoProfile -File .\VersionSwitch.ps1 -Action Menu
```

- 选 1 检查当前版本和启动路径，选 2 单独备份，选 3 从解压目录升级，选 5 复制到 `%LOCALAPPDATA%\Programs\LumiBar\versions` 后升级。确认前请核对目标路径。
- 工具会核对 `runtime.json`，备份配置和历史，并同步已有的登录启动路径。两个任务栏组件的哈希分别相同时，兼容版本可尝试交接控制器。请保留原目录，程序不会自动重启资源管理器。
- 选 4 回退到有成功升级记录且文件校验通过的上一版。回退保留最新数据。备份位于 `%LOCALAPPDATA%\LumiBarBackups`，可能包含设备标识和路径，请勿直接公开。

便携版在 `HKCU\Software\LumiBar` 与 `%LOCALAPPDATA%\LumiBar` 保存设置和历史。首次启动可能从旧 WirelessBattery 配置复制已有数据，保留目标目录中的同名文件。详见 [隐私说明](PRIVACY.md)。

## 从源码构建

在 Windows x64 上使用 w64devkit 2.12.1，将其 `bin` 放在 PATH 首位。另需 Windows PowerShell、Python 3 和 Node.js。请使用干净的源码目录，在仓库根目录运行以下命令。

```powershell
make -j6 lumibar-preview VERSION=1.1.0 CHANNEL=dev
make test-taskbar test-lumibar
python tests/lumi_zh_test.py
node --check prototype/app.js
```

主程序、任务栏 EXE 和 DLL、诊断工具与清单位于根目录。请按 [构建工作流](.github/workflows/build.yml) 的文件清单打包。保留 `dev` 渠道以关闭上游官方更新标记。GitHub Actions 仅生成便携版 artifact，不自动发布。上游 Linux、安装器和商店打包文件不用于此 Windows 版本。

## 来源与许可

LumiBar 基于 [BatteryHub v1.1.4](https://github.com/krisgfx9/Wireless-Device-Battery-Monitor/tree/v1.1.4)，按 [GNU GPL v3](LICENSE) 分发。中文译文参考 [fuyue521](https://github.com/fuyue521/Wireless-Device-Battery-Monitor-CN)，任务栏接口参考 [TranslucentTB](https://github.com/TranslucentTB/TranslucentTB)。原作者与贡献者署名见 [上游说明](README.upstream.md) 和 [许可说明](NOTICE.md)。

公开源码和便携包不捆绑闭源或与 GPL 不兼容的组件。可选的 `third_party/chike.h` 仅供个人本地构建，未随仓库或公开 Release 提供。含此依赖的二进制不得公开分发。
