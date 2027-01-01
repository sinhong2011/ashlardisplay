<div align="center">

![AshlarDisplay：屏幕与声音，集中在一处](docs/media/hero.png)

# AshlarDisplay

屏幕与声音，集中在一处。适用于 Windows。

[![CI](https://github.com/sinhong2011/ashlardisplay/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/sinhong2011/ashlardisplay/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/sinhong2011/ashlardisplay)](https://github.com/sinhong2011/ashlardisplay/releases/latest)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![Windows 11](https://img.shields.io/badge/Windows-11-0078D4)](#安装)

[![下载 Windows 版 (x64)](docs/media/download-windows.zh-Hans.svg)](https://github.com/sinhong2011/ashlardisplay/releases/latest/download/ashlardisplay.exe)

[ARM64 和校验码](https://github.com/sinhong2011/ashlardisplay/releases/latest) · [视频（28 秒）](docs/media/ashlardisplay.mp4) · [更新内容](docs/changelog/zh-Hans.md) · [参与开发](CONTRIBUTING.md) · [问题反馈](https://github.com/sinhong2011/ashlardisplay/issues)

[English](README.md) · [繁體中文](README.zh-Hant.md) · **简体中文**

</div>

AshlarDisplay 以 [MIT 许可证](LICENSE) 免费开源。它把亮度、显示设置，以及每个应用的音量和输出，放在同一个小窗口里，常用控制则在系统托盘面板。插件可加入 LG TV 遥控和内存灯光。源代码、发行文件与问题跟踪都在 [GitHub](https://github.com/sinhong2011/ashlardisplay)。

<p align="center"><a href="docs/media/ashlardisplay.mp4"><img src="docs/media/demo.gif" width="960" alt="完整系统托盘面板、各显示器控制、声音、情景与 RGB 灯效"></a></p>

<sub>演示画面使用示例应用程序和情景。</sub>

## 目录

- [功能](#功能)
- [安装](#安装)
- [隐私](#隐私)
- [使用须知](#使用须知)
- [自行构建](#自行构建)
- [参与开发](#参与开发)
- [许可证](#许可证)

## 功能

### 显示器

![显示器页](docs/media/displays.png)

点击“识别”可在每台启用的屏幕上显示编号和名称三秒钟。用“重命名”设置本地名称，清空并保存即可恢复型号。

- **亮度。** 默认最低为 1%。在设置中开启“允许将亮度调至 0%”，即可调到全黑，并启用一键全黑按钮。
- **亮度模式。** 每台显示器默认使用“混合”。“原生”直接调整 DDC/CI 亮度，跳过曲线。如果显示器未提供亮度控制，会改用桌面调光。“软件”只调暗桌面，100% 时保留当前的背光亮度。
- **显示器原生控制 (DDC/CI)。** SDR 和 HDR 下会分别显示显示器支持的亮度和对比度。拖动结束后会核对显示器读数，部分预设会锁定这些控件。HDR 下可用“SDR 内容亮度”单独调整 Windows 的 SDR 白点。
- **托盘亮度优先级。** 在设置中选择跟随各显示器设置，或为面板滑块、图标滚轮和亮度快捷键指定模式。图标和屏幕提示会显示对应的百分比。
- **显示模式。** 分辨率、刷新率、缩放、旋转、HDR、镜像，以及打开哪些屏幕。有风险的更改若未选择保留，15 秒后会自行还原。
- **排列。** 拖动显示器即可调整位置。
- **画面。** 每个显示器可调对比度、色温、gamma 和图像对比度。

- **亮度曲线。** 混合模式下，可在“画面”为每台屏幕设置中间亮度。滑块在 50% 时可对应 30% 到 70% 的输出，按“重置”恢复线性。程序会先计算同步比例，再应用曲线。切换情景时保留校准。

### 声音

![声音页](docs/media/sound.png)

点击应用音量行上的“EQ”可调整增强与五段均衡器。折叠后仍会应用设置。声音页会列出所有 Windows 输出设备，包括 HDMI。

- **每个应用** 都有自己的音量、静音和输出设备。
- **增强与均衡器** 只用于你选择的应用：最高 300%、五段均衡和现成设置。不必安装驱动程序。
- **看见正在播放的项目。** 移动的条标出当前正在发声的应用与设备。
- **设备。** 选择默认输出与麦克风，并调整它们的音量。

### 情景

![情景与日出日落设置](docs/media/scenes.png)

把一切调到喜欢的样子，再存成“工作”或“电影”这样的名称。在情景页或系统托盘点一下，就能全部应用回来。

- **会记住的项目。** 打开哪些屏幕、亮度、对比度、HDR、SDR 内容亮度与画面，还有正在使用的声音输出、音量、静音和插件提供的设置，例如电视电源和灯光颜色。
- **不会改动的项目。** 分辨率、排列，以及单个应用的音量。每个情景也可以分别排除显示器、声音或插件。

在情景编辑器输入程序文件名（例如 `vlc.exe`）并保存。程序停在前台半秒后触发一次，每个情景可绑定一个不重复的文件名。清空并保存即可解除。切换到未绑定的程序会保留当前设置，文件名只在本机比对。

保存程序规则后，可开启“应用退出时恢复设置”。切换窗口时情景会保留。如果同时使用多个临时情景，关闭最近的应用会回到上一个仍在运行的应用情景。手动或定时应用其他情景会取消恢复。请让 AshlarDisplay 在托盘中保持运行。

### 系统托盘面板

![系统托盘面板](docs/media/tray.png)

在“设置 → 托盘面板”用箭头排序、隐藏区域或设置默认折叠。点击区域标题即可暂时展开。在滑块外滚动可查看其他控件。“显示屏幕提示”可控制用快捷键或托盘图标滚轮调节时的亮度与音量提示。

点一下系统托盘图标，即可使用情景、亮度、HDR、声音、每个应用的音量与输出、电视和灯光。点两下则打开完整窗口。
在面板的亮度或 SDR 内容亮度滑块上滚动鼠标滚轮，每格微调 1 个百分点。

![四种托盘滚轮控制模式](docs/media/wheel.png)

快捷键可在设置中打开：`Ctrl`+`Alt`+`Page Up` 或 `Page Down` 调整亮度，`Ctrl`+`Alt`+`M` 将声音静音。

在设置的“系统托盘控制模式”选择主屏幕、指定屏幕、所有显示器或每台屏幕独立图标。鼠标悬停在图标上可查看屏幕名称，滚轮每格调整 1 个百分点。所有显示器模式显示平均亮度，各台从自己的亮度增减。系统托盘控制不受同步亮度设置影响，指定的屏幕离线时暂停滚轮控制。若 Windows 将新图标放进隐藏区，可展开箭头并将图标拖到任务栏。

也可使用 `ashlardisplay.exe tray-mode primary`、`tray-mode ID`（用 `list` 查屏幕 ID）、`tray-mode all` 或 `tray-mode each` 切换。

### 命令行

请先启动同一份可执行文件，并将以下文件名改成实际名称。`--tray` 会等到需要时才加载主窗口。启动时加上 `--portable` 可将 settings.ini 保存在可执行文件旁，文件夹需可写入。

```powershell
Start-Process .\AshlarDisplay.exe -ArgumentList "--tray" -WindowStyle Hidden
```

```powershell
.\AshlarDisplay.exe list | Out-Host
.\AshlarDisplay.exe brightness +5 primary
.\AshlarDisplay.exe brightness 60 all
.\AshlarDisplay.exe sdr 45 primary
.\AshlarDisplay.exe scenes | Out-Host
.\AshlarDisplay.exe scene "Movie"
```

使用 `--help` 查看所有命令。启动后可指定 `primary`（默认）、`all` 或 `list` 列出的数字 ID。指定目标会跳过同步。百分比可用绝对值或带正负号的增减值。`volume` 控制屏幕扬声器，`curve` 范围为 0–100，50 为线性。`input` 接受单台屏幕支持的十进制输入源代码。`scene '#2'` 以 ID 应用情景。`show` 和 `hide` 控制主窗口。退出码 0 表示已接受，2 表示参数错误，3 表示未启动或无响应，4 表示目标不明或不支持。硬件会在后台应用更改。

同一个可执行文件会以独立进程显示主窗口，隐藏时结束该进程，释放绘图和系统图标资源。系统托盘持续管理硬件与音频。测量工具会汇总开窗时两个进程的工作集，共享页面可能重复计入，隐藏后则确认只剩系统托盘。程序不主动要求 Windows 回收工作集。

在 PowerShell 7 运行 `./tools/measure.ps1 -Exe .\AshlarDisplay.exe -Runs 3 -Seconds 5 -CheckWindow -Cycles 5 -AfterSeconds 65 -MaxAfterHideMiB 30`，可用独立设置、无插件的副本测量。启动时间计至托盘线程能响应消息。待机采样后，工具会打开并隐藏主窗口五次，确认每次窗口都实际显示、隐藏后已释放，且系统托盘仍能响应。每次隐藏 3 秒后记录工作集和私有内存，最后一轮再采样 65 秒。可选的 30 MiB 阈值只检查隐藏后采样的工作集。

加上 `-MinReleasedPrivateMiB 50` 可要求每次隐藏后的私有提交内存至少减少 50 MiB。`-MaxFinalPrivateMiB 30` 可检查最后一次待机采样是否低于 30 MiB。两项检查都独立于工作集回收。`WindowSamples` 包含每次隐藏前后的私有提交内存、工作集、GDI 和 USER 对象数量。

### 插件

![OpenRGB 内存灯效菜单](docs/media/effects.png)

| 插件 | 提供 | 需要 |
|---|---|---|
| **LG TV** | 电源、音量、声音输出、输入、应用、遥控按键与关闭屏幕。可随电脑开关电视 | 家庭网络上的 LG webOS 电视 |
| **内存灯光** | 开关、亮度与颜色 | 已启动 SDK 服务器的 [OpenRGB](https://openrgb.org/) |

在设置里点一下即可安装，也可在那里打开或关闭。若要移除，先关闭插件，再删除 `plugins` 文件夹中的 DLL。

### 语言

![程序的英文、繁体中文与简体中文界面](docs/media/languages.png)

在“设置 → 常规 → 语言”中可选 English、繁體中文、简体中文或“跟随 Windows”。程序会记住选择，窗口、系统托盘面板和通知会立即应用。对应的更新内容在 [CHANGELOG.md](CHANGELOG.md)、[docs/changelog/zh-Hant.md](docs/changelog/zh-Hant.md) 和 [docs/changelog/zh-Hans.md](docs/changelog/zh-Hans.md)。

## 安装

需要 64 位 Windows 11，包括 Windows on ARM。Windows 10 尚未测试。

**winget**

```powershell
winget install sinhong2011.AshlarDisplay
```

**Scoop**

```powershell
scoop bucket add sinhong2011 https://github.com/sinhong2011/scoop-bucket
scoop install ashlardisplay
```

**或直接下载文件**

1. 从 [Releases](https://github.com/sinhong2011/ashlardisplay/releases/latest) 下载：64 位 Intel 或 AMD 用 `AshlarDisplay-<version>-win-x64.exe`，Windows on ARM 用 `AshlarDisplay-<version>-win-arm64.exe`。`ashlardisplay.exe` 是同一个 x64 程序。
2. 放到专用文件夹后打开。没有安装程序。之后加入的插件会放在旁边的 `plugins` 文件夹。在 ARM 上，设置会从该发行版安装 ARM64 插件。
3. 程序尚未签名，因此第一次运行时 Windows SmartScreen 可能会警告。若要核对下载文件，请把它的哈希值与同一发行版的 `SHA256SUMS.txt` 比较：

   ```powershell
   Get-FileHash .\ashlardisplay*.exe -Algorithm SHA256
   ```

Scoop 更新程序时会保留已安装的插件。winget 升级后，若插件不见了，请再到设置里安装一次。

**若要更新，** 请使用当初安装的方式（`winget upgrade sinhong2011.AshlarDisplay` 或 `scoop update ashlardisplay`），或打开设置并选择“立即检查”。程序会下载新版本、核对、重新启动；若新版本无法启动，会回到旧版本。

**若要移除，** 先在设置关闭“随 Windows 启动”，退出程序，再用 winget 或 Scoop 卸载，或删除文件夹。设置会留在 `%LOCALAPPDATA%\AshlarDisplay`，直到你一并删除该文件夹。

## 隐私

程序没有账号，也没有遥测。只有在你检查更新、安装更新或安装插件时，才会连接 GitHub；若打开“每天检查更新”，则每天一次，而这项默认是关闭的。插件也会使用网络：LG TV 与家庭网络上的电视通信，内存灯光与这台电脑上的 OpenRGB 通信。设置保存在 `%LOCALAPPDATA%\AshlarDisplay\settings.ini`，电视配对密钥会以你的 Windows 用户加密。

## 使用须知

- 有些屏幕在控件被锁定时，仍返回上一次的读数，因此 `display.c` 在显示或写入前会交叉核对每一次 DDC/CI 读取。
- 混合模式下，关闭 HDR 时，主滑块在 30% 以上调整屏幕本身，低于 30% 时由可点穿的黑色窗口调暗。开启 HDR 或没有 DDC/CI 时，全程使用这个窗口。它无法盖住独占全屏的游戏或鼠标指针。
- 更改分辨率、刷新率、旋转、主显示器、镜像或打开哪些屏幕后，若未选择保留，15 秒后会还原。退出程序也会还原。
- 情景若要打开或关闭屏幕，也会问同一个问题。它会先打开需要的屏幕，再关闭其他屏幕，并最多等待 45 秒，让需要唤醒的电视跟上。
- 色温、gamma 与图像对比度使用显卡的 gamma ramp。退出时会还原原来的设置。
- 设置默认声音设备、应用自己的输出，以及 SDR 亮度，使用的是 Windows 的内部接口，因为没有公开接口。
- LG TV 插件：配对时会固定电视的证书。配对密钥以你的 Windows 用户加密，存在 `%LOCALAPPDATA%\AshlarDisplay\settings.ini`。
- 目前的 LG 固件会拦截旧开源遥控所附的公开测试证书，因此配对未签名。未签名的应用可以读取 OLED 亮度，但不能更改它或画面模式。
- 窗口使用 Mica。窗口在后台时，Windows 会关闭色调。
- 颜色接近实色，因为 Windows 在 HDR 屏幕上混合透明图层的方式不同。请在实际屏幕上确认外观，不要只看截图。
- 声音输出会跟同名的显示器一起显示。若两个显示器同名，或没有相符项目，它会留在声音页。
- 增强与均衡器：应用自己的声音会降到 -60 dB，由 AshlarDisplay 捕获、处理后播放，因此听起来会稍晚。若 AshlarDisplay 被强制结束，经过处理的应用会几乎无声，直到 AshlarDisplay 再次启动。
- LG TV：遥控按键与电视本身的应用列表，需要比第一版更多的权限。请在该页重新配对以取得这些权限。

## 自行构建

仓库已包含 [Dracula 0.6.0](docs/DRACULA.md)。你需要 [Blood](https://blood-lang.org/) 0.0.30、Clang，以及含 Windows SDK 的 Visual Studio C++ 工具。请使用 Developer prompt，或在用户环境变量 `INCLUDE` 与 `LIB` 设置它们的路径。ARM64 构建还需要 Visual Studio 的 ARM64 C++ 工具。

```powershell
git clone https://github.com/sinhong2011/ashlardisplay.git
cd ashlardisplay
blood pkg fetch
blood test --engine native
blood build ashlardisplay.main -o ashlardisplay.exe
plugins\lgtv\build.cmd
plugins\ram\build.cmd
```

默认克隆的是 `develop`。已发行的版本在 `main` 与 [Releases](https://github.com/sinhong2011/ashlardisplay/releases)。

`tools\package.ps1` 会构建全部文件，并把发行文件放到 `dist\`。`tools\package.ps1 -Arch arm64` 会把 ARM64 文件放到 `dist-arm64\`。请先关闭 AshlarDisplay：正在运行的程序会锁住 `ashlardisplay.exe`。

### 文件位置

| 文件 | 内容 |
|---|---|
| `main.blood` | 状态、更新与窗口循环 |
| `widgets.blood` | 色板、动态、图标与共用控件 |
| `view.blood` | 各页面 |
| `scenes.blood`、`news.blood` | 情景页与更新内容页 |
| `native.blood` | 连到 C 层的绑定；数字与 `native/ash.h` 一致 |
| `app_tests.blood` | 无界面测试 |
| `native/display.c` | 模式、HDR、SDR 亮度、DDC/CI 亮度与对比度 |
| `native/audio.c` | 输出、麦克风、应用音量与应用输出（Core Audio） |
| `native/picture.c` | 混音器中各应用的图标 |
| `native/update.c` | 从 GitHub Releases 更新与下载插件 |
| `native/scene.c` | 保存情景，并逐步应用 |
| `native/plugin.c` | 查找、加载与卸载插件 |
| `native/ash_plugin.h` | 插件要实现的接口 |
| `plugins/lgtv/` | LG TV 插件：webOS 发现、配对、控制与 Wake-on-LAN |
| `plugins/ram/` | 内存灯光插件：通过本机 OpenRGB 服务器控制灯光 |
| `native/panel.c` | 从系统托盘图标打开的面板，以及图标 |
| `native/tray.c` | 系统托盘图标、快捷键、电源事件、随 Windows 启动、窗口的 Mica 材质 |
| `native/window.c` | 主窗口进程的启动、退出与系统托盘通信 |
| `packaging/scoop/`、`packaging/winget/` | 当前发行版的 Scoop 与 winget 清单 |

每个原生模块都有自己的工作线程和加锁的快照。窗口空闲时每半秒检查数据是否改变，收到输入就唤醒。只有声音页或托盘面板显示时才采样音量。主窗口默认使用 WARP 软件渲染，可在 `[app]` 设置 `software_rendering=0`，下次打开窗口时优先使用硬件加速。

运行 `./tools/measure-idle.ps1` 可比较当前程序打开和隐藏窗口时的空闲 CPU、GPU 引擎使用率总和、工作集和私有提交内存。测试包含已启用的插件，结束后程序会留在系统托盘。

### 编写插件

插件是 `plugins` 文件夹中的 DLL。它导出 `ash_plugin`，并以项目列表描述控件；程序会把它画在自己的页面，需要时也画在系统托盘面板。标了 `ASH_SCENE` 的项目会被情景记住。[`native/ash_plugin.h`](native/ash_plugin.h) 就是完整接口，[`plugins/ram/ram.c`](plugins/ram/ram.c) 是小型示例。

插件在程序内以相同权限运行，因此只加入你信任的插件。更换 DLL 前，请先关闭该插件。

### 翻译

窗口和系统托盘共用 `lang.blood` 中的 Dracula 译文。`native/lang.c` 在常驻进程保留副本，关闭窗口后仍能显示翻译。插件的文字在 `plugins/lgtv/tv_text.h` 和 `plugins/ram/ram_text.h`。中文使用微软正黑体 UI 或微软雅黑 UI，字母与数字使用 Segoe UI（`native/font.c`）。若更改发行说明或本页内容，请一并更新 [CHANGELOG.md](CHANGELOG.md)、`docs/changelog/` 里的两个文件、[README.md](README.md)、[README.zh-Hant.md](README.zh-Hant.md) 和 [README.zh-Hans.md](README.zh-Hans.md)。

## 参与开发

欢迎反馈错误、修正、翻译与插件。

1. 开新问题前，先搜索 [现有问题](https://github.com/sinhong2011/ashlardisplay/issues)。请写明你使用的版本、预期结果与实际情况。附上截图会有帮助。
2. 从 `develop` 开分支。[CONTRIBUTING.md](CONTRIBUTING.md) 说明 Git Flow、CI 与发行流程。
3. 开 pull request 前先运行 `blood check` 与 `blood test`。GitHub 也会检查、测试并构建每一个 pull request。

请把用户看得到的说明写进三份更新内容，构建或发行工作不要写进去。

## 许可证

[MIT](LICENSE)。你可以在保留版权声明与许可证文本的前提下，使用、复制、修改与分发源代码，也可用于闭源作品。图片显示真实界面，设备为虚构。产品名称与应用图标属于其各自所有者。
