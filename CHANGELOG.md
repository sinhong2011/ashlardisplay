# Changelog

## 0.9.0 - 2027-01-01

### Highlights

- **Choose how each display adjusts brightness.** Hybrid keeps the existing behavior. Native controls the monitor directly through DDC/CI. Software dims the desktop without changing the backlight. If the monitor reports no brightness control, Native falls back to desktop dimming.
- **Set a separate brightness mode for the tray.** Follow each display or choose a mode in Settings for the tray slider, icon wheel and brightness shortcuts. The icon and on-screen percentage follow that choice.
- **Adjust monitor brightness and contrast independently.** Native monitor controls show each available setting in SDR and HDR. AshlarDisplay checks the result after you finish dragging and warns if the monitor does not confirm the change.

### Fixes

- **Monitor controls return after switching HDR on or off.** AshlarDisplay gives the display time to settle and retries missing controls automatically.
- **Lower idle CPU use.** The tray repaints only the active meter areas. The Sound page updates playback levels without reloading the entire mixer.

## 0.8.2 - 2026-12-30

### Fixes

- **Less desktop stutter when dragging the SDR brightness slider.** With HDR on, the main window and tray panel now preview the percentage as you drag. Windows applies the brightness once when you release the slider. Cancelling the drag or returning to the starting value leaves brightness unchanged.

## 0.8.1 - 2026-12-30

### Highlights

- **Lower CPU use while the tray panel is open.** The panel skips redraws when nothing changes. The mixer uses Windows notifications for playback and volume changes. Opening the Scenes menu stops meter sampling unless the main Sound page still needs it.
- **See what the brightness slider controls.** Picture explains when the slider uses DDC/CI or dims the desktop. A warning appears if a monitor rejects a brightness change or its reported HDR brightness doesn’t match the request.
- **Identify more threads in a process monitor.** The tray panel, main window, updater, plugin discovery and EQ streams now have descriptive names.

### Fixes

- **Keep and Go back stay visible after rotating a display.** The confirmation stays at the top of the main window while you scroll or switch pages. Select Keep within 15 seconds to save the layout.
- **Small Chinese labels are easier to read in the tray.** Microphone and Show less now use the same Chinese font selection as other labels.

## 0.8.0 - 2026-12-30

### Highlights

- **Brightness sliders feel more responsive.** The main window and tray panel redraw less while you drag. Rapid changes share a single pending dimming update, even with multiple displays.
- **Identify and rename your displays.** Select Identify to show a number and name on each screen for three seconds. Give matching monitors distinct names or clear a name to restore the model label.
- **Customize the tray panel.** Reorder sections, hide them or start them collapsed. You can also turn off on-screen feedback for brightness and volume shortcuts.
- **Return to your previous setup when an app closes.** Save an app rule for a scene and enable Restore when the app closes. Switching windows keeps the scene active. Leave AshlarDisplay running in the tray for automatic restoration.
- **Adjust EQ from an app’s volume row.** Sound now lists all Windows outputs, including HDMI. Closing the EQ controls keeps your settings active.

### Fixes

- **HDR status is more accurate.** On supported versions of Windows, a display using wide color gamut in SDR no longer appears to have HDR enabled.
- **The tray keeps the final brightness when you release the slider.** A fast drag now uses the pointer’s release position, even if the last movement event was missed.

## 0.7.5 - 2026-12-30

### Highlights

- **Pages and menus open more smoothly.** The main window and tray panel follow the Windows animation setting. Brightness and volume sliders still follow your pointer directly.
- **The window and tray share translations.** Choose English, Traditional Chinese or Simplified Chinese in Settings. The tray keeps your choice when the main window is closed.

### Fixes

- **Switching pages clears unfinished drags.** A slider you left behind can no longer keep the controls on the next page from updating.

## 0.7.4 - 2026-12-28

### Highlights

- **AshlarDisplay wakes up less often in the tray.** Display, audio and scene controls now wait for more changes to be reported by Windows. Active EQ and scheduled scenes still run when needed.
- **RAM lights and LG TV do less work when idle.** RAM lights listens for OpenRGB changes while the lights are off or showing a static color. An idle LG TV connection no longer wakes a Windows worker every four seconds. The built-in updater updates both plugins if you have them installed.

## 0.7.3 - 2026-12-27

### Fixes

- **The mouse wheel now works on volume sliders.** Hover over a volume slider in the main window or tray panel and scroll to adjust it by one percentage point per notch. This works for output devices, apps, microphones and supported monitor speakers. Scrolling elsewhere on the page still scrolls the page.

## 0.7.2 - 2026-12-27

### Highlights

- **The main window uses less memory and does less GPU work.** It now draws only the areas that change and reuses a small drawing buffer, even when maximized. Hiding it still closes the window process and leaves the tray running.
- **Hovering and reopening from the tray are lighter.** Buttons highlight immediately and the window skips its opening animation.

### Fixes

- **Audio can start sooner with per-app EQ or boost enabled.** AshlarDisplay sends the first audio packet straight to the output and avoids restarting capture for unrelated audio sessions. Timing still depends on the player and output device.

## 0.7.1 - 2026-12-27

### Fixes

- **Update checks work again with more Windows proxy settings.** AshlarDisplay now handles loopback addresses and comma-separated proxy exceptions that could prevent it from reaching GitHub. If 0.7.0 cannot check for updates, quit it and replace the executable manually once. Keep your settings and plugins in place.

## 0.7.0 - 2026-12-27

### Highlights

- **Control brightness from the tray.** Choose the primary display, a specific display, all displays or one icon per display. Scroll in 1% steps. Windows may put extra icons under the hidden icons arrow.
- **Animate your RAM lights.** Pair four effects with six palettes in the RAM lights plugin. Adjust speed and reverse moving effects. Requires the OpenRGB SDK server.
- **Calibrate each display.** Set a separate brightness curve under Picture. Reset restores a linear response.
- **Switch scenes by app.** Enter an executable name in a scene to apply it when that app gains focus.
- **Control displays from scripts.** Use `--help` to list commands for brightness, SDR content, contrast, monitor volume, input source, calibration and scenes.

- **Separate SDR brightness in HDR.** Adjust Windows' SDR content in Displays or in the tray panel, and save the value in scenes. Scroll over either brightness slider in the panel for 1% steps.
- **Brightness stops at 1% by default.** Enable *Allow 0% brightness* in Settings to bring back the blackout button and dim to black.

### Fixes

- **Use fewer resources while idle.** Start with `--tray` to load the window on demand. Hiding it releases the renderer. Reopening restores your position, page and unfinished edits.

- **HDR dimming continues above 30%.** The main slider now dims the desktop across its full range even when the monitor locks its backlight. Hardware brightness is under Picture when the monitor reports it.

## 0.6.0 - 2026-12-25

### Highlights

- **Native Windows on ARM.** On a Windows on ARM PC, download `AshlarDisplay-0.6.0-win-arm64.exe`. Settings installs the ARM64 LG TV and RAM lights plugins from the same release.

## 0.5.0 - 2026-12-25

### Highlights

- **Auto-schedule scenes.** Switch scenes automatically at a set time, at sunrise or sunset (with optional offset), when a display connects, or when the PC wakes up.

- **Custom global shortcuts.** Pick your own key combinations and step sizes for brightness, volume and mute, and assign shortcuts to switch scenes directly.

- **Switch monitor input sources.** Change between DisplayPort, HDMI, USB-C and other inputs right from the Displays page on monitors that support DDC/CI.

- **Per-display ratios for synced brightness.** When screens differ in maximum brightness, give each display its own brightness ratio (50%–150%) while syncing them together.

- **Hardware monitor speaker volume.** Adjust and mute a monitor's built-in speakers directly over DDC/CI.

- **RAM lights original mode & tray polish.** Restore memory sticks back to their built-in lighting effect via OpenRGB, switch scenes from a compact sub-panel list in the tray, and switch monitor input sources right from the tray.

## 0.4.0 - 2026-12-25

### Highlights

- **Bring back a whole setup with one click.** Set your screens, sound, TV and lights the way you like them and keep that as a scene, such as *Work* or *Movie*. Use it again from the new *Scenes* page or the tray.

- **Choose what a scene changes.** Displays, sound and plugins can each be left out, so a scene can change the lights and nothing else.

## 0.3.0 - 2026-12-25

### Highlights

- **Closing the window keeps AshlarDisplay running.** The close button now hides it to the tray, so dimming, shortcuts and app sound settings keep working. Turn this off with *Keep running in the tray* in Settings.

- **See what changed, inside the app.** Settings has a *What's new* page in your language. It works offline, and shows what an update brings before you install it.

## 0.2.1 - 2026-12-25

### Fixes

- **No more black window.** A console window used to open beside AshlarDisplay when you double-clicked it or it started with Windows.

## 0.2.0 - 2026-12-25

### Highlights

- **Update from inside the app.** Check, install and restart from Settings. Every file is compared with its published checksum, and the old version comes back if the new one does not start.

- **Install plugins with one click.** LG TV and RAM lights are now separate downloads from GitHub. Add only the ones you use, from Settings.

- **One file to download.** To move up from 0.1.0, quit it from the tray and put the new `ashlardisplay.exe` in place of the old one. Your settings stay.

## 0.1.0 - 2026-12-25

The first version.

### Highlights

- **Control every screen.** Brightness down to black, resolution, refresh rate, rotation, HDR, arrangement, warmth and contrast.

- **Set the sound of each app.** Volume, output, boost and equaliser for every app, plus outputs and microphones.

- **Everyday controls in the tray.** Click the tray icon for a small panel.

- **Plugins for LG TV and RAM lights.** A remote for the TV, and one colour for your memory sticks.

- **Three languages.** English, Traditional Chinese and Simplified Chinese.
