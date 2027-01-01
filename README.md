<div align="center">

![AshlarDisplay: your screens and sound, in one place](docs/media/hero.png)

# AshlarDisplay

Your screens and sound, in one place. For Windows.

[![CI](https://github.com/sinhong2011/ashlardisplay/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/sinhong2011/ashlardisplay/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/sinhong2011/ashlardisplay)](https://github.com/sinhong2011/ashlardisplay/releases/latest)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![Windows 11](https://img.shields.io/badge/Windows-11-0078D4)](#install)

[![Download for Windows (x64)](docs/media/download-windows.svg)](https://github.com/sinhong2011/ashlardisplay/releases/latest/download/ashlardisplay.exe)

[ARM64 &amp; checksums](https://github.com/sinhong2011/ashlardisplay/releases/latest) · [Film (28 s)](docs/media/ashlardisplay.mp4) · [What's new](CHANGELOG.md) · [Contribute](CONTRIBUTING.md) · [Issues](https://github.com/sinhong2011/ashlardisplay/issues)

**English** · [繁體中文](README.zh-Hant.md) · [简体中文](README.zh-Hans.md)

</div>

AshlarDisplay is free and open source under the [MIT license](LICENSE). It puts brightness, display settings, and the volume and output of every app in one small window, with the everyday controls in a tray panel. Plugins add an LG TV remote and RAM lighting. The source, releases and issue tracker live on [GitHub](https://github.com/sinhong2011/ashlardisplay).

<p align="center"><a href="docs/media/ashlardisplay.mp4"><img src="docs/media/demo.gif" width="960" alt="Full tray panel, per-display controls, sound, scenes and RGB lighting"></a></p>

<sub>The demo uses sample apps and scenes.</sub>

## Contents

- [What it does](#what-it-does)
- [Install](#install)
- [Privacy](#privacy)
- [Things to know](#things-to-know)
- [Build it yourself](#build-it-yourself)
- [Contributing](#contributing)
- [License](#license)

## What it does

### Displays

![Displays page](docs/media/displays.png)

Use **Identify** to show matching numbers and names on each active display for three seconds. **Rename** gives a display a local name. Clear the field and save to use the original model again.

- **Brightness.** The minimum is 1%. Turn on *Allow 0% brightness* in Settings to dim to black and enable the blackout button.
- **Brightness mode.** Each display starts in *Hybrid*. *Native* sets DDC/CI brightness directly, bypassing the curve. If the monitor reports no brightness control, AshlarDisplay uses desktop dimming. *Software* adjusts desktop dimming alone, with 100% leaving the current backlight unobscured.
- **Native monitor controls (DDC/CI).** In SDR and HDR, brightness and contrast appear independently when supported. After a drag, the app checks the monitor's response. Some presets lock these controls. *SDR brightness* adjusts Windows' SDR white level separately in HDR.
- **Tray brightness priority.** In Settings, follow each display's mode or override it for the tray slider, icon wheel and brightness shortcuts. The icon and on-screen feedback use that same scale.
- **Modes.** Resolution, refresh rate, scale, rotation, HDR, mirroring, and which screens are on. A risky change goes back by itself after 15 seconds unless you keep it.
- **Arrangement.** Drag the displays into place.
- **Picture.** Contrast, warmth, gamma and image contrast for each display.

- **Brightness curve.** In Hybrid mode, open Picture and choose how bright each monitor should look at the slider midpoint. A 50% input maps to 30–70% output. Reset returns to a straight line. The curve applies after sync ratios and stays with the monitor when scenes change.

### Sound

![Sound page](docs/media/sound.png)

Select **EQ** in the app’s volume row to adjust boost and the five bands. Closing the controls leaves processing on. The Sound page lists all Windows outputs, including HDMI.

- **Each app** has its own volume, mute and output device.
- **Boost and equaliser** for the apps you choose: up to 300%, five bands and ready-made settings. No driver to install.
- **See what is playing.** Moving bars mark the apps and devices making sound now.
- **Devices.** Choose the default output and microphone, and set their volume.

### Scenes

![Scenes and sunrise settings](docs/media/scenes.png)

Set everything the way you like it and keep it under a name, such as *Work* or *Movie*. One click on the Scenes page or in the tray brings it all back.

- **What it remembers.** Which screens are on, brightness, SDR brightness in HDR, contrast and picture settings, plus the sound output, volume, mute and plugin settings such as TV power and light colours.
- **What it leaves alone.** Resolution, arrangement and the volume of single apps. You can also leave out displays, sound or plugins for each scene.

Enter a filename such as `vlc.exe` in the scene editor and save. After half a second in the foreground the app triggers its scene once. Each scene takes one unique filename. Clear the field and save to remove the rule. Other apps leave the current settings in place. Only the executable name is matched, locally.

To return to the previous setup, turn on **Restore when the app closes** after saving an app rule. Switching windows keeps the scene. If several temporary scenes overlap, closing the latest app returns to the last one still running. A manual or scheduled scene takes precedence. Leave AshlarDisplay running in the tray for automatic restoration.

### Tray panel

![Tray panel](docs/media/tray.png)

In **Settings → Tray panel**, reorder sections with the arrows, hide them, or set them to start collapsed. Click a collapsed heading to expand it for this visit. Scroll outside sliders to reach more controls. **Show on-screen controls** toggles the brief feedback for brightness and volume shortcuts and the tray icon wheel.

Click the tray icon for scenes, brightness, HDR, sound, each app's volume and output, the TV and the lights. Double-click it for the full window.
Scroll over either brightness slider in the panel to adjust it by one percentage point per notch.

![Four tray wheel targeting modes](docs/media/wheel.png)

Shortcuts can be turned on in Settings: `Ctrl`+`Alt`+`Page Up` or `Page Down` changes brightness, and `Ctrl`+`Alt`+`M` mutes sound.

In Settings, choose the primary display, a specific display, all displays, or one tray icon per active display. Hover to see the name and scroll one percentage point per notch. All displays shows the rounded average and adjusts each display relative to its own brightness. Tray targeting is independent of brightness sync. An unavailable target pauses wheel control until it reconnects. Windows may put additional icons under the hidden icons arrow. Drag them onto the taskbar to keep them visible.

The same modes are available with `ashlardisplay.exe tray-mode primary`, `tray-mode ID` (use a display ID from `list`), `tray-mode all` and `tray-mode each`.

### Command line

Start the same executable once. Replace the filename below with your copy's name. `--tray` loads the full window only when requested. Add `--portable` at startup to keep settings.ini next to the executable in a writable folder.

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

Use `--help` for all commands. After startup, address `primary` (default), `all`, or a numeric ID from `list`. Explicit targets ignore sync. Percentages accept absolute or signed relative values. `volume` adjusts monitor speakers. `curve` takes 0–100 with 50 for linear. `input` takes a supported decimal code on one monitor. Use `scene '#2'` for a scene by ID. `show` and `hide` control the window. Exit codes are 0 for accepted, 2 for invalid arguments, 3 for no running instance or reply, and 4 for a missing, ambiguous or unsupported target. Hardware changes are asynchronous.

The same executable runs the main window in a separate process. Hiding the window ends that process, releasing the renderer and Shell image providers. The tray keeps the hardware and audio sessions alive. The measurement adds the working sets of both processes while open, including shared pages in each, and checks that only the tray remains after hiding. No working-set trimming is requested.

Run `./tools/measure.ps1 -Exe .\AshlarDisplay.exe -Runs 3 -Seconds 5 -CheckWindow -Cycles 5 -AfterSeconds 65 -MaxAfterHideMiB 30` in PowerShell 7 to measure an isolated copy without plugins. Startup ends when the tray thread answers a message. After the idle sample, the script opens and hides the window five times. It verifies that each window is visible, then released, and that the tray stays responsive. It reports working set and private bytes three seconds after each hide, then samples for 65 more seconds. The optional 30 MiB limit applies to the sampled working set after hiding.

Use `-MinReleasedPrivateMiB 50` to require a drop of at least 50 MiB in private commit on **every** hide and `-MaxFinalPrivateMiB 30` to check the final idle sample. These checks are independent of working-set trimming. `WindowSamples` includes private commit, working set and GDI and USER object counts before and after each hide.

### Plugins

![RAM lighting effects in OpenRGB](docs/media/effects.png)

| Plugin | Gives you | Needs |
|---|---|---|
| **LG TV** | Power, volume, sound output, input, apps, remote buttons and screen off. Can turn the TV on and off with the PC | An LG webOS TV on your home network |
| **RAM lights** | On and off, brightness and colour | [OpenRGB](https://openrgb.org/) with its SDK server running |

Install them from Settings with one click, and turn them on or off there. To remove one, turn it off and delete its DLL from the `plugins` folder.

### Languages

![The app in English, Traditional Chinese and Simplified Chinese](docs/media/languages.png)

Choose English, 繁體中文, 简体中文 or Follow Windows in **Settings → General → Language**. The app remembers the choice and immediately applies it to the window, tray panel and notifications. The matching change logs are in [CHANGELOG.md](CHANGELOG.md), [docs/changelog/zh-Hant.md](docs/changelog/zh-Hant.md) and [docs/changelog/zh-Hans.md](docs/changelog/zh-Hans.md).

## Install

You need 64-bit Windows 11, including Windows on ARM. Windows 10 has not been tested.

**winget**

```powershell
winget install sinhong2011.AshlarDisplay
```

**Scoop**

```powershell
scoop bucket add sinhong2011 https://github.com/sinhong2011/scoop-bucket
scoop install ashlardisplay
```

**Or download the file**

1. From [Releases](https://github.com/sinhong2011/ashlardisplay/releases/latest), download `AshlarDisplay-<version>-win-x64.exe` on 64-bit Intel or AMD, or `AshlarDisplay-<version>-win-arm64.exe` on Windows on ARM. `ashlardisplay.exe` is the same x64 program.
2. Put it in a folder of its own and open it. There is no installer. Plugins you add go into a `plugins` folder beside it. On ARM, Settings installs the ARM64 plugins from that release.
3. The program is not code-signed, so Windows SmartScreen may warn the first time. To check the download, compare its hash with `SHA256SUMS.txt` from the same release:

   ```powershell
   Get-FileHash .\ashlardisplay*.exe -Algorithm SHA256
   ```

Scoop keeps installed plugins when it updates the app. After a winget upgrade, install a missing plugin again from Settings.

**To update,** use the same manager you installed with (`winget upgrade sinhong2011.AshlarDisplay` or `scoop update ashlardisplay`), or open Settings and choose *Check now*. The app downloads the new version, checks it, restarts, and goes back to the old one if the new one does not start.

**To remove,** turn off *Start with Windows* in Settings, quit, then uninstall with winget or Scoop, or delete the folder. Settings stay in `%LOCALAPPDATA%\AshlarDisplay` until you delete that folder too.

## Privacy

The app has no account and no telemetry. It contacts GitHub only when you check for updates, install one or install a plugin, or once a day if you turn on *Check every day*, which is off at first. The plugins use the network too: LG TV talks to the TV on your home network, and RAM lights talks to OpenRGB on this PC. Settings stay in `%LOCALAPPDATA%\AshlarDisplay\settings.ini`, with the TV's pairing key encrypted for your Windows user.

## Things to know

- Some monitors answer a locked control with their previous reply, so `display.c` cross-checks every DDC/CI reading before showing or writing it.
- In Hybrid mode with HDR off, the main slider uses monitor brightness above 30% and a click-through overlay below it. In HDR or without DDC/CI, the overlay covers the full range. It cannot cover exclusive full-screen games or the mouse pointer.
- A change to resolution, refresh rate, rotation, main display, mirroring or which screens are on goes back after 15 seconds unless you keep it. Quitting also goes back.
- A scene that turns a screen on or off asks the same question. It turns on the screens it needs before it turns others off, and waits up to 45 seconds for a TV that has to wake up.
- Warmth, gamma and image contrast use the graphics card's gamma ramp. The original is restored on exit.
- Setting the default sound device, an app's own output and SDR brightness uses private Windows interfaces, because there are no public ones.
- LG TV plugin: the TV's certificate is pinned when you pair. The pairing key is encrypted for your Windows user in `%LOCALAPPDATA%\AshlarDisplay\settings.ini`.
- Current LG firmware blocks the public test certificate that older open-source remotes attach, so pairing is unsigned. Unsigned apps can read OLED light but cannot change it or the picture mode.
- The window shows Mica. Windows turns the tint off while the window is in the background.
- Colours are close to solid because Windows blends see-through layers differently on HDR screens. Check looks on the real screen, not in a screenshot.
- A sound output shows with the display of the same name. If two displays share a name, or none matches, it stays on the Sound page.
- Boost and equaliser: the app's own sound is turned down to -60 dB, captured, processed and played by AshlarDisplay, so it is heard a little later. If AshlarDisplay is killed, a processed app stays nearly silent until AshlarDisplay starts again.
- LG TV: remote buttons and the TV's own app list need more permissions than the first version asked for. Pair again on its page to get them.

## Build it yourself

This checkout includes [Dracula 0.6.0](docs/DRACULA.md). You need [Blood](https://blood-lang.org/) 0.0.30, Clang, and the Visual Studio C++ tools with a Windows SDK. Use a Developer prompt, or set their paths in the `INCLUDE` and `LIB` user environment variables. An ARM64 build also needs the Visual Studio ARM64 C++ tools.

```powershell
git clone https://github.com/sinhong2011/ashlardisplay.git
cd ashlardisplay
blood pkg fetch
blood test --engine native
./tools/build-app.ps1
plugins\lgtv\build.cmd
plugins\ram\build.cmd
```

The default clone is `develop`. Released versions are on `main` and in [Releases](https://github.com/sinhong2011/ashlardisplay/releases).

`tools\package.ps1` builds everything and puts the files of a release into `dist\`. `tools\package.ps1 -Arch arm64` does the same for ARM64 into `dist-arm64\`. Close AshlarDisplay first: a running copy locks `ashlardisplay.exe`.

### Where things are

| File | Holds |
|---|---|
| `main.blood` | State, updates and the window loop |
| `widgets.blood` | Palette, motion, icons and shared controls |
| `view.blood` | The pages |
| `scenes.blood`, `news.blood` | The Scenes and What's new pages |
| `native.blood` | Bindings to the C layer; its numbers match `native/ash.h` |
| `app_tests.blood` | Headless tests |
| `native/display.c` | Modes, HDR, SDR brightness, DDC/CI brightness and contrast |
| `native/audio.c` | Outputs, microphones, app volumes and app outputs (Core Audio) |
| `native/picture.c` | The icons of the apps in the mixer |
| `native/update.c` | Updates and plugin downloads from GitHub Releases |
| `native/scene.c` | Keeps scenes and applies them step by step |
| `native/plugin.c` | Finds, loads and unloads plugins |
| `native/ash_plugin.h` | The interface a plugin implements |
| `plugins/lgtv/` | The LG TV plugin: webOS discovery, pairing, control and Wake-on-LAN |
| `plugins/ram/` | The RAM lights plugin: RAM lighting through a local OpenRGB server |
| `native/panel.c` | The panel that opens from the tray icon, and the icons |
| `native/tray.c` | Tray icon, shortcuts, power events, Start with Windows, the window's Mica material |
| `native/window.c` | Window process lifetime and communication with the resident tray |
| `packaging/scoop/`, `packaging/winget/` | The Scoop and winget manifests for the current release |

Each native module has a worker thread and a locked snapshot. The idle window checks for changes every half second and wakes on input. Audio meters run only while the Sound page or tray panel is visible.

`tools/build-app.ps1` stages a local Blood workspace from the locked packages to include the compact Windows renderer. It keeps Blood's layout, input and DirectWrite text engine, repaints changed regions and reuses a strip of pixels up to 384 rows high. The shared package cache stays unchanged. A direct `blood build` uses Blood's stock renderer.

For compatibility, set `software_rendering=0` under `[app]` to select Direct3D 12 or `software_rendering=1` for WARP. Remove that key to restore the compact renderer on the next open. Hiding the window releases the renderer in all modes.

Run `./tools/measure-idle.ps1` against the running app to compare idle CPU, summed GPU engine counters, working set and private commit with the window open and hidden. This includes enabled plugins and leaves the app in the tray.

### Write a plugin

A plugin is a DLL in the `plugins` folder. It exports `ash_plugin` and describes its controls as a list of items; the app draws them on a page of their own and, when asked, in the tray panel. Items marked `ASH_SCENE` are remembered by scenes. [`native/ash_plugin.h`](native/ash_plugin.h) is the whole interface, and [`plugins/ram/ram.c`](plugins/ram/ram.c) is a small example.

A plugin runs inside the app with the same rights, so add only ones you trust. Turn a plugin off before replacing its DLL.

### Translate

The window and tray use the same Dracula translations in `lang.blood`. The tray process keeps a native copy via `native/lang.c` so the panel still works when the window closes. Plugins use `plugins/lgtv/tv_text.h` and `plugins/ram/ram_text.h`. Chinese is drawn in Microsoft JhengHei UI or Microsoft YaHei UI, letters and digits in Segoe UI (`native/font.c`). Keep [CHANGELOG.md](CHANGELOG.md), both files in `docs/changelog/`, [README.zh-Hant.md](README.zh-Hant.md) and [README.zh-Hans.md](README.zh-Hans.md) in step when you change what a release or this page says.

## Contributing

Bug reports, fixes, translations and plugins are welcome.

1. Search [existing issues](https://github.com/sinhong2011/ashlardisplay/issues) before opening a new one. Say which version you run, what you expected, and what happened. A screenshot helps.
2. Start a branch from `develop`. [CONTRIBUTING.md](CONTRIBUTING.md) covers Git Flow, CI and releases.
3. Run `blood check` and `blood test` before you open a pull request. GitHub also checks, tests and builds every pull request.

Please keep user-facing notes in the three change logs, and leave build or release work out of them.

## License

[MIT](LICENSE). You may use, copy, change and share the source, including in closed-source work, as long as you keep the copyright notice and the license text. The pictures show the real interface with made-up devices. Product names and app icons belong to their owners.
