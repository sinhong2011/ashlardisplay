# AshlarDisplay and Dracula

The desktop workspace uses Blood 0.0.30 and vendors Dracula 0.6.0 in [pkg/dracula](../pkg/dracula). The [framework lock](../dracula.lock) records the source hashes and [package.lock](../package.lock) pins the Blood dependencies. The Windows resident process still owns display and audio devices, settings, plugins and the tray. The Blood window shares presentation, polling, control behaviour and transitions with other Dracula apps.

## What changed

- [main.blood](../main.blood) uses `Pump.present` and `Pump.poll` with a 500 ms idle limit. Live sliders and monitor dragging still suspend snapshot updates. Changing pages clears interaction state, including when a control disappears before its drag ends.
- [widgets.blood](../widgets.blood) uses [percent_slider, segmented and hover_style](../pkg/dracula/adjust.blood) and [toggle](../pkg/dracula/controls.blood). Only volume tracks consume wheel input. Brightness keeps the app's minimum and sync rules. The shared native reader validates signed byte counts for snapshot labels and restored drafts.
- The display layout confirmation and text field styling now have single implementations. Location updates use the same city lookup in tests and in the window. Keyboard captions use the ASCII and function key ranges.
- [tools/build-app.ps1](../tools/build-app.ps1) resolves the verified cache from `blood pkg info ui --json`. It stages Dracula and the locked dependencies together before integrating the compact renderer. The original cache stays untouched.

## Languages

The language picker keeps the Windows preference IDs for Follow Windows, English, Traditional Chinese and Simplified Chinese. [lang.blood](../lang.blood) converts the resolved language to `dracula.Locale` and selects captions with `dracula.tr`. Numbered placeholders go through `dracula.format_text` once so braces in display and scene names remain literal.

For a new native tray caption, add the English key to `tray_keys` and the translations to the same catalogue as the window. A native `%s` or `%d` corresponds to `{0}` in the catalogue. Before starting the tray, [native/lang.c](../native/lang.c) copies both translations into native storage and checks that format arguments agree. The tray can then follow a changed preference with the renderer closed. Device and scene names go straight to the painter.

## Motion

The first restored frame is immediately usable. Displays, sound, scenes, plugin pages, settings and release notes enter in 220 ms. Cards, menus and expanding sections use 160 ms transitions. Hover, selection and level changes also use Blood springs. Text fields and menus can accept input on their first frame. The outgoing page stops receiving input immediately. Live dragging bypasses easing. Windows animation preferences apply to the main window and the native tray panel.

The panel keeps its own reveal and live meter timing. Wheel and keyboard updates can arm the animation timer directly. The compact renderer accounts for fractional text positions, clipping, opacity and scaled atlas sampling.

## Source counts at the initial Dracula migration

Compared with commit `6c8bacb7257934ac90aafe6ea77667b4646f8358`. App-owned Blood counts include blank lines and comments in the same seven production files. Tests, manifests, build tools, vendored sources and plugins are excluded.

| File | Before | After | Fewer lines |
| --- | ---: | ---: | ---: |
| widgets.blood | 467 | 374 | 93 |
| view.blood | 818 | 798 | 20 |
| main.blood | 465 | 449 | 16 |
| scenes.blood | 294 | 285 | 9 |
| native.blood | 358 | 354 | 4 |
| news.blood | 113 | 113 | 0 |
| lang.blood | 252 | 252 | 0 |
| **Total** | **2,767** | **2,625** | **142 (5.13%)** |

Without blank lines and full-line comments the totals are 2,550 and 2,405. A second check looked for exact runs of at least three successive lines after trimming and excluding blank lines, full-line comments and lines containing only closing delimiters. Three repeated blocks disappeared, covering the layout confirmation, native text decoding and city updates. This test cannot identify equivalent behaviour written with different names or control flow.

The three modified Windows C and header files grew by 77 lines, so the combined app-owned production change is 65 fewer lines. Compared with the prior MeerLingo snapshot the shared Dracula production core grew from 1,027 to 1,187 lines. A standalone checkout also includes this core and its tests. The reduction measures work maintained inside the app, not the total size of a checkout.

## Local slider change

AshlarDisplay retains the SDR cancellation change from 0.8.2 in the vendored `adjust.blood` and `adjust_tests.blood`. A cancelled drag must discard the preview without changing the monitor brightness. When updating Dracula, keep `PercentChange.Cancel` separate from a completed drag until upstream provides an equivalent event. Check the two local hashes in `dracula.lock` and run the SDR tests after the update.

## Initial migration results

- Original Blood 0.0.22 tests passed 49/49 on both Windows x64 and Apple M1 Pro. On Blood 0.0.26 both ran 90/90 native tests, including 53 app and 37 core tests. The separate Dracula workspace passed 43 on Windows and 42 on macOS, with the Windows tray test skipped there. App lint went from six findings to five advisory findings. Dracula lint was clean.
- [Motion tests](../motion_tests.blood) cover interrupted navigation, Chinese input on entry, switching to instant mode, and releasing drag locks. The original audio test now verifies the volume track before and after clicking the sidebar.
- Each platform rendered 16 synthetic states offscreen in instant mode and another 384 frames at 30 fps with motion. Each of the 15 transitions had 5 to 14 distinct frames. All settled frames matched instant mode on the same platform. Against the pre-integration Blood 0.0.26 compatibility build, differences were confined to toggle shadows, affecting 3,895 pixels on Windows and 3,791 on macOS across 12,779,520 pixels each.
- Windows also passed standalone C tests for compact rendering, panel timers and easing, brightness, scenes and the local RAM lighting simulator. The x64 executable and both plugin DLLs were built using the release packaging script in an isolated directory.
- macOS ran the Blood tests and native offscreen renderer with sample data. The application remains Windows-only. macOS lacks Segoe Fluent Icons and MDL2, so some private-use icons appear as missing glyphs in those test images. The headless captures use the stock Blood surface. The compact strip renderer and Win32 panel were tested separately, without opening the live app, changing devices or contacting a TV.

## Reproduce

Run from the repository root with Blood 0.0.30. Windows needs an x64 Visual Studio developer shell and Clang. On macOS, Xcode Command Line Tools can run the portable tests with sample data. The resident app and compact renderer require Windows.

```sh
blood pkg fetch
blood check --frozen
blood test --engine native --frozen
blood lint --frozen
```

For Windows builds, use PowerShell 7 and an unused output path to preserve an existing installation. Use the same path on the next build. The first command checks staging with small fixtures and needs no compiler.

```powershell
./tools/test-build-stage.ps1
./tools/build-app.ps1 -Dev -Profile -Output ./AshlarDisplay-preview.exe
```

The default is a release build. `-Dev` selects Blood's development profile. `-Profile` prints a separate summary for dependency checks, staging and the Blood process alongside Blood's `--self-profile-json` output. The summary starts inside the script, after PowerShell launches. Blood embeds the multi-resolution icon from `native/app.ico` at link time using the Windows settings in `package.blood`.

When investigating slow builds, check the `link` stage even if `emit.compiled` is low. Blood includes native compilation in that stage. Keep the shared plugin interface limited to declarations it needs. In particular, `<stddef.h>` provides `wchar_t` without pulling in Windows intrinsic headers that prevent Blood 0.0.26 from reusing the app's C objects. Include the headers for individual I/O functions in the source files that call them.

The compact renderer uses a persistent workspace at `.blood/compact-v1-x64` or `.blood/compact-v1-arm64` in this checkout. The build compares source bytes, preserves unchanged files and removes obsolete inputs from its previous inventory. Edit the original sources. Changes to staged copies will be overwritten. The script stops if another build holds the lock or the workspace contains unrecognized files or links. Blood manages the compiler store under its normal cache root, including when you set `BLOOD_CACHE_DIR` to an absolute directory outside the checkout.

The hardware-independent Windows tests are in [CI](../.github/workflows/ci.yml). The commands for the new panel test are also in [tools/test-panel-motion.c](../tools/test-panel-motion.c).

To update the shared package, install the desired Dracula CLI release and run `dracula update` from the AshlarDisplay root. Review `dracula.lock` and the vendored files. If dependencies changed, run `blood pkg lock` and review `package.lock` before running the frozen checks above.
