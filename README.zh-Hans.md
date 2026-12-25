<div align="center">

![AshlarDisplay：屏幕与声音，集中在一处](docs/media/hero.png)

# AshlarDisplay

屏幕与声音，集中在一处。适用于 Windows。

[![CI](https://github.com/sinhong2011/ashlardisplay/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/sinhong2011/ashlardisplay/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/sinhong2011/ashlardisplay)](https://github.com/sinhong2011/ashlardisplay/releases/latest)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![Windows 11](https://img.shields.io/badge/Windows-11-0078D4)](#安装)

[下载](https://github.com/sinhong2011/ashlardisplay/releases/latest) · [视频（28 秒）](docs/media/ashlardisplay.mp4) · [更新内容](docs/changelog/zh-Hans.md) · [参与开发](CONTRIBUTING.md) · [问题反馈](https://github.com/sinhong2011/ashlardisplay/issues)

[English](README.md) · [繁體中文](README.zh-Hant.md) · **简体中文**

</div>

AshlarDisplay 以 [MIT 许可证](LICENSE) 免费开源。它把亮度、显示设置，以及每个应用的音量和输出，放在同一个小窗口里，常用控制则在系统托盘面板。插件可加入 LG TV 遥控和内存灯光。源代码、发行文件与问题跟踪都在 [GitHub](https://github.com/sinhong2011/ashlardisplay)。

<p align="center"><a href="docs/media/ashlardisplay.mp4"><img src="docs/media/demo.gif" width="860" alt="预览：把屏幕调到全黑、把应用送到耳机、LG TV 与内存灯光"></a></p>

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

- **亮度可调到全黑。** 30% 以上时，滑块调整屏幕本身，或在 HDR 下调整 Windows 的 SDR 亮度。再往下会继续变暗，到 0% 时全黑。
- **显示模式。** 分辨率、刷新率、缩放、旋转、HDR、镜像，以及打开哪些屏幕。有风险的更改若未选择保留，15 秒后会自行还原。
- **排列。** 拖动显示器即可调整位置。
- **画面。** 每个显示器可调对比度、色温、gamma 和图像对比度。

### 声音

![声音页](docs/media/sound.png)

- **每个应用** 都有自己的音量、静音和输出设备。
- **增强与均衡器** 只用于你选择的应用：最高 300%、五段均衡和现成设置。不必安装驱动程序。
- **看见正在播放的项目。** 移动的条标出当前正在发声的应用与设备。
- **设备。** 选择默认输出与麦克风，并调整它们的音量。

### 情景

把一切调到喜欢的样子，再存成“工作”或“电影”这样的名称。在情景页或系统托盘点一下，就能全部应用回来。

- **会记住的项目。** 打开哪些屏幕、亮度、对比度、HDR 与画面；正在使用的声音输出、音量与静音；以及插件提供的设置，例如电视电源和灯光颜色。
- **不会改动的项目。** 分辨率、排列，以及单个应用的音量。每个情景也可以分别排除显示器、声音或插件。

### 系统托盘面板

![系统托盘面板](docs/media/tray.png)

点一下系统托盘图标，即可使用情景、亮度、HDR、声音、每个应用的音量与输出、电视和灯光。点两下则打开完整窗口。

快捷键可在设置中打开：`Ctrl`+`Alt`+`Page Up` 或 `Page Down` 调整亮度，`Ctrl`+`Alt`+`M` 将声音静音。

### 插件

![LG TV 与内存灯光插件](docs/media/plugins.png)

| 插件 | 提供 | 需要 |
|---|---|---|
| **LG TV** | 电源、音量、声音输出、输入、应用、遥控按键与关闭屏幕。可随电脑开关电视 | 家庭网络上的 LG webOS 电视 |
| **内存灯光** | 开关、亮度与颜色 | 已启动 SDK 服务器的 [OpenRGB](https://openrgb.org/) |

在设置里点一下即可安装，也可在那里打开或关闭。若要移除，先关闭插件，再删除 `plugins` 文件夹中的 DLL。

### 语言

![程序的英文、繁体中文与简体中文界面](docs/media/languages.png)

English、繁體中文和简体中文。除非你在设置中另选语言，程序会跟随 Windows。对应的更新内容在 [CHANGELOG.md](CHANGELOG.md)、[docs/changelog/zh-Hant.md](docs/changelog/zh-Hant.md) 和 [docs/changelog/zh-Hans.md](docs/changelog/zh-Hans.md)。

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
   Get-FileHash .\AshlarDisplay-*-win-*.exe
   ```

Scoop 更新程序时会保留已安装的插件。winget 升级后，若插件不见了，请再到设置里安装一次。

**若要更新，** 请使用当初安装的方式（`winget upgrade sinhong2011.AshlarDisplay` 或 `scoop update ashlardisplay`），或打开设置并选择“立即检查”。程序会下载新版本、核对、重新启动；若新版本无法启动，会回到旧版本。

**若要移除，** 先在设置关闭“随 Windows 启动”，退出程序，再用 winget 或 Scoop 卸载，或删除文件夹。设置会留在 `%LOCALAPPDATA%\AshlarDisplay`，直到你一并删除该文件夹。

## 隐私

程序没有账号，也没有遥测。只有在你检查更新、安装更新或安装插件时，才会连接 GitHub；若打开“每天检查更新”，则每天一次，而这项默认是关闭的。插件也会使用网络：LG TV 与家庭网络上的电视通信，内存灯光与这台电脑上的 OpenRGB 通信。设置保存在 `%LOCALAPPDATA%\AshlarDisplay\settings.ini`，电视配对密钥会以你的 Windows 用户加密。

## 使用须知

- 有些屏幕在控件被锁定时，仍返回上一次的读数，因此 `display.c` 在显示或写入前会交叉核对每一次 DDC/CI 读取。
- 亮度低于 30% 时，由可点穿的黑色窗口负责调暗。它无法盖住独占全屏的游戏或鼠标指针。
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

你需要 [Blood](https://blood-lang.org/) 0.0.22、Clang，以及含 Windows SDK 的 Visual Studio C++ 工具。请使用 Developer prompt，或在用户环境变量 `INCLUDE` 与 `LIB` 设置它们的路径。ARM64 构建还需要 Visual Studio 的 ARM64 C++ 工具。

```powershell
git clone https://github.com/sinhong2011/ashlardisplay.git
cd ashlardisplay
blood pkg fetch
blood test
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
| `packaging/scoop/`、`packaging/winget/` | 当前发行版的 Scoop 与 winget 清单 |

每个原生模块都有自己的工作线程和加锁的快照。界面每秒读取两次快照，从不等待硬件。

### 编写插件

插件是 `plugins` 文件夹中的 DLL。它导出 `ash_plugin`，并以项目列表描述控件；程序会把它画在自己的页面，需要时也画在系统托盘面板。标了 `ASH_SCENE` 的项目会被情景记住。[`native/ash_plugin.h`](native/ash_plugin.h) 就是完整接口，[`plugins/ram/ram.c`](plugins/ram/ram.c) 是小型示例。

插件在程序内以相同权限运行，因此只加入你信任的插件。更换 DLL 前，请先关闭该插件。

### 翻译

文字在 `lang.blood`（窗口）、`native/lang.c`（系统托盘）、`plugins/lgtv/tv_text.h` 和 `plugins/ram/ram_text.h`。中文使用微软正黑体 UI 或微软雅黑 UI，字母与数字使用 Segoe UI（`native/font.c`）。若更改发行说明或本页内容，请一并更新 [CHANGELOG.md](CHANGELOG.md)、`docs/changelog/` 里的两个文件、[README.md](README.md)、[README.zh-Hant.md](README.zh-Hant.md) 和 [README.zh-Hans.md](README.zh-Hans.md)。

## 参与开发

欢迎反馈错误、修正、翻译与插件。

1. 开新问题前，先搜索 [现有问题](https://github.com/sinhong2011/ashlardisplay/issues)。请写明你使用的版本、预期结果与实际情况。附上截图会有帮助。
2. 从 `develop` 开分支。[CONTRIBUTING.md](CONTRIBUTING.md) 说明 Git Flow、CI 与发行流程。
3. 开 pull request 前先运行 `blood check` 与 `blood test`。GitHub 也会检查、测试并构建每一个 pull request。

请把用户看得到的说明写进三份更新内容，构建或发行工作不要写进去。

## 许可证

[MIT](LICENSE)。你可以在保留版权声明与许可证文本的前提下，使用、复制、修改与分发源代码，也可用于闭源作品。图片显示真实界面，设备为虚构。产品名称与应用图标属于其各自所有者。
