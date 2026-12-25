# AshlarDisplay

A Windows app for your screens and sound, with plugins such as an LG TV remote and RAM lighting. Written in [Blood](https://blood-lang.org/) with a small C layer for Windows APIs.

## Build

```powershell
blood test
blood build ashlardisplay.main -o ashlardisplay.exe
plugins\lgtv\build.cmd
plugins\ram\build.cmd
```

Clang needs the MSVC and Windows SDK paths in the `INCLUDE` and `LIB` user environment variables, or a Developer prompt.

## Layout

| File | Holds |
|---|---|
| `main.blood` | State, updates and the window loop |
| `widgets.blood` | Palette, motion, icons and shared controls |
| `view.blood` | The pages |
| `native.blood` | Bindings to the C layer; its numbers match `native/ash.h` |
| `app_tests.blood` | Headless tests |
| `native/display.c` | Modes, HDR, SDR brightness, DDC/CI brightness and contrast |
| `native/audio.c` | Outputs, microphones, app volumes and app outputs (Core Audio) |
| `native/plugin.c` | Finds, loads and unloads plugins |
| `native/ash_plugin.h` | The interface a plugin implements |
| `plugins/lgtv/` | The LG TV plugin: webOS discovery, pairing, control and Wake-on-LAN |
| `plugins/ram/` | The RAM lights plugin: RAM lighting through a local OpenRGB server |
| `native/panel.c` | The panel that opens from the tray icon, and the icons |
| `native/tray.c` | Tray icon, shortcuts, power events, Start with Windows, the window's Mica material |

Each native module has a worker thread and a locked snapshot. The UI reads the snapshot twice a second and never waits on hardware.

## Plugins

A plugin is a DLL in the `plugins` folder beside `ashlardisplay.exe`. It exports `ash_plugin` and describes its controls as a list of items; the app draws them on a page of their own and, when asked, in the tray panel. `native/ash_plugin.h` is the whole interface and `plugins/lgtv/lgtv.c` is an example.

- Settings, Plugins turns each one on or off without restarting the app. Turn a plugin off before replacing its DLL.
- Without `LG TV.dll` the app has no TV page, tray card or network code for it; the same goes for `RAM lights.dll`.
- Languages: English, Traditional Chinese and Simplified Chinese, following Windows unless chosen in Settings. The text is
  in `lang.blood` (window), `native/lang.c` (tray) and `plugins/lgtv/tv_text.h` (LG TV) and `plugins/ram/ram_text.h` (RAM lights).
  Chinese is drawn in Microsoft JhengHei UI or Microsoft YaHei UI, letters and digits in Segoe UI (`native/font.c`).
- LG TV: remote buttons and the TV's own app list need more permissions than the first version asked for. Pair again on its page to get them.
- Boost and equaliser (Sound page) are off until you turn them on for an app. No driver is used: the app's own sound
  is turned down to -60 dB, captured, processed and played by AshlarDisplay, so it is heard a little later. If
  AshlarDisplay is killed, a processed app stays nearly silent until AshlarDisplay starts again.
- A plugin runs inside the app with the same rights, so add only ones you trust.

## Things to know

- Some monitors answer a locked control with their previous reply, so `display.c` cross-checks every DDC/CI reading before showing or writing it.
- Brightness above 30% moves the hardware: the monitor's own control, or Windows' SDR brightness in HDR. Below 30% a click-through black window dims further, to black at 0%. It cannot cover exclusive full-screen games or the mouse pointer.
- A change to resolution, refresh rate, rotation, main display, mirroring or which screens are on goes back after 15 seconds unless you keep it. Quitting also goes back.
- Warmth, gamma and image contrast use the graphics card's gamma ramp. The original is restored on exit.
- Setting the default sound device, an app's own output and SDR brightness uses private Windows interfaces, because there are no public ones.
- LG TV plugin: the TV's certificate is pinned when you pair. The pairing key is encrypted for your Windows user in `%LOCALAPPDATA%\AshlarDisplay\settings.ini`.
- Current LG firmware blocks the public test certificate that older open-source remotes attach, so pairing is unsigned. Unsigned apps can read OLED light but cannot change it or the picture mode.
- The window shows Mica. Windows turns the tint off while the window is in the background.
- Colours are close to solid because Windows blends see-through layers differently on HDR screens. Check looks on the real screen, not in a screenshot.
- A sound output shows with the display of the same name. If two displays share a name, or none matches, it stays on the Sound page.
