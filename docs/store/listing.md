# AshlarDisplay · Microsoft Store

Utilities & tools · [Support](https://github.com/sinhong2011/ashlardisplay/issues) · [Privacy policy](https://github.com/sinhong2011/ashlardisplay/blob/develop/docs/store/privacy.md)

## English (en-US)

**Short description**

Scroll over a tray icon to dim one monitor. Switch your displays, audio and lighting together with one click.

**Description**

Working on a bright screen next to a dim one? Give each display its own tray icon and scroll over the one you want to adjust. You can also control all your screens together.

Save your setup as a scene. For a movie, dim your screens and switch the sound to your TV. Bring back your work setup with a shortcut, when an app comes to the foreground, or at sunrise or sunset.

- Arrange displays and adjust resolution, refresh rate and HDR. Set SDR brightness separately where supported.
- Choose an output and volume for each app. Fine-tune playback with boost and a five-band equaliser.
- Pair a compatible LG webOS TV on your local network or control supported RAM lighting through OpenRGB.

Requires Windows 11. Monitor controls vary by hardware, connection and HDR mode. Hardware brightness and contrast require DDC/CI. RAM lighting requires a separate OpenRGB installation with its SDK server running. No account required.

**Keywords**

monitor brightness, DDC/CI, HDR, volume mixer, multi-monitor, scenes, RGB

## 繁體中文 (zh-Hant)

**簡短介紹**

在工作列圖示上捲動滑鼠滾輪，就能調整各台螢幕的亮度。用一個場景同步切換畫面、音效與燈光。

**商店介紹**

兩台螢幕亮度差太多？讓每台螢幕在通知區域各有一個圖示，想調哪台，就在那個圖示上捲動滾輪。也可以一次調整所有螢幕。

把常用設定儲存為場景。看電影時，按一下就能調暗螢幕，讓聲音從電視播放。回到工作時，可以用快捷鍵還原，也能依前景程式、日出或日落自動切換。

- 排列螢幕，調整解析度、更新率和 HDR。在 Windows 支援時，可獨立調整 SDR 內容亮度。
- 分別設定各程式的音量與輸出裝置，使用音量增強和五段等化器微調播放效果。
- 在區域網路配對相容的 LG webOS 電視，或透過 OpenRGB 控制支援的記憶體燈效。

需要 Windows 11，無須註冊帳號。可調項目依螢幕、接線方式及 HDR 模式而異。硬體亮度及對比需要 DDC/CI 支援。記憶體燈效須另行安裝 OpenRGB 並啟動 SDK 伺服器。

**關鍵字**

螢幕亮度、DDC/CI、HDR、音量混音器、多螢幕、場景、RGB

## 简体中文 (zh-Hans)

**简短介绍**

在任务栏图标上滚动鼠标滚轮，单独调节每台显示器的亮度。用一个场景同步切换画面、声音和灯光。

**商店介绍**

两台显示器亮度相差太大？给每台显示器分配一个通知区域图标，想调哪台，就在对应图标上滚动滚轮。也可以一次调节所有显示器。

把常用设置保存为场景。看电影时，单击即可调暗屏幕，让声音从电视播放。回到工作时，可以用快捷键还原，也可以根据前台应用、日出或日落自动切换。

- 排列显示器，调整分辨率、刷新率和 HDR。在 Windows 支持时，可单独调节 SDR 内容亮度。
- 分别设置每个应用的音量和输出设备，使用音量增强和五段均衡器微调播放效果。
- 在局域网配对兼容的 LG webOS 电视，或通过 OpenRGB 控制支持的内存灯效。

需要 Windows 11，无需注册账号。可用功能取决于显示器、连接方式和 HDR 模式。硬件亮度和对比度调节需要 DDC/CI 支持。内存灯效需要单独安装 OpenRGB 并启动 SDK 服务器。

**关键词**

显示器亮度、DDC/CI、HDR、音量混合器、多显示器、场景、RGB

## Screenshot captions

| PNG | English | 繁體中文 | 简体中文 |
| --- | --- | --- | --- |
| [1](screenshots/displays.png) | Adjust each display and its SDR brightness in HDR. | 在 HDR 模式下分別調整螢幕與 SDR 內容亮度。 | 在 HDR 模式下单独调节屏幕和 SDR 内容亮度。 |
| [2](screenshots/tray.png) | Choose which screen the tray wheel controls. | 選擇滾輪控制的螢幕。 | 选择滚轮控制的显示器。 |
| [3](screenshots/scenes.png) | Save a scene and set your city for sunrise and sunset. | 儲存場景，選擇計算日出與日落的城市。 | 保存场景，选择计算日出和日落的城市。 |
| [4](screenshots/effects.png) | Choose an effect for compatible RAM with OpenRGB. | 透過 OpenRGB 選擇記憶體燈效。 | 通过 OpenRGB 选择内存灯效。 |

## Certification notes for reviewers

No credentials are required. Launch on Windows 11, open Displays, then Settings and Scenes. Closing the window leaves the tray controls running. Choose Quit from the tray menu to exit. An external DDC/CI display, LG webOS TV and OpenRGB are optional.

The Win32 app needs runFullTrust for monitor control, audio sessions, tray controls and global shortcuts. CreateProcessW launches the same packaged executable as a separate UI process so closing the window releases its renderer. ShellExecuteW opens the bundled plugin folder in Explorer on user request. Microsoft Store handles servicing. The GitHub updater and plugin downloads are excluded.
