<div align="center">

![AshlarDisplay：螢幕與聲音，集中在一處](docs/media/hero.png)

# AshlarDisplay

螢幕與聲音，集中在一處。適用於 Windows。

[![CI](https://github.com/sinhong2011/ashlardisplay/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/sinhong2011/ashlardisplay/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/sinhong2011/ashlardisplay)](https://github.com/sinhong2011/ashlardisplay/releases/latest)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![Windows 11](https://img.shields.io/badge/Windows-11-0078D4)](#安裝)

[下載](https://github.com/sinhong2011/ashlardisplay/releases/latest) · [影片（28 秒）](docs/media/ashlardisplay.mp4) · [更新內容](docs/changelog/zh-Hant.md) · [參與開發](CONTRIBUTING.md) · [問題回報](https://github.com/sinhong2011/ashlardisplay/issues)

[English](README.md) · **繁體中文** · [简体中文](README.zh-Hans.md)

</div>

AshlarDisplay 以 [MIT 授權](LICENSE) 免費開源。它把亮度、顯示設定，以及每個應用程式的音量和輸出，放在同一個小視窗裡，常用控制則在系統匣面板。外掛可加入 LG TV 遙控和記憶體燈光。原始碼、發行檔與問題追蹤都在 [GitHub](https://github.com/sinhong2011/ashlardisplay)。

<p align="center"><a href="docs/media/ashlardisplay.mp4"><img src="docs/media/demo.gif" width="860" alt="預覽：把螢幕調到全黑、把應用程式送到耳機、LG TV 與記憶體燈光"></a></p>

## 目錄

- [功能](#功能)
- [安裝](#安裝)
- [隱私](#隱私)
- [使用須知](#使用須知)
- [自行建置](#自行建置)
- [參與開發](#參與開發)
- [授權](#授權)

## 功能

### 顯示器

![顯示器頁](docs/media/displays.png)

- **亮度可調到全黑。** 30% 以上時，滑桿調整螢幕本身，或在 HDR 下調整 Windows 的 SDR 亮度。再往下會繼續變暗，到 0% 時全黑。
- **顯示模式。** 解析度、更新率、縮放、旋轉、HDR、鏡像，以及開啟哪些螢幕。有風險的變更若未選擇保留，15 秒後會自行還原。
- **排列。** 拖動顯示器即可調整位置。
- **畫面。** 每個顯示器可調對比、色溫、gamma 和影像對比。

### 聲音

![聲音頁](docs/media/sound.png)

- **每個應用程式** 都有自己的音量、靜音和輸出裝置。
- **增強與等化器** 只套用在你選的應用程式：最高 300%、五段等化與現成設定。不必安裝驅動程式。
- **看見正在播放的項目。** 移動的長條標出目前正在發聲的應用程式與裝置。
- **裝置。** 選擇預設輸出與麥克風，並調整它們的音量。

### 情境

把一切調到喜歡的樣子，再存成「工作」或「電影」這樣的名稱。在情境頁或系統匣按一下，就能全部套用回來。

- **會記住的項目。** 開啟哪些螢幕、亮度、對比、HDR 與畫面；使用中的聲音輸出、音量與靜音；以及外掛提供的設定，例如電視電源和燈光顏色。
- **不會更動的項目。** 解析度、排列，以及單一應用程式的音量。每個情境也可以分別排除顯示器、聲音或外掛。

### 系統匣面板

![系統匣面板](docs/media/tray.png)

按一下系統匣圖示，即可使用情境、亮度、HDR、聲音、每個應用程式的音量與輸出、電視和燈光。按兩下則開啟完整視窗。

快速鍵可在設定中開啟：`Ctrl`+`Alt`+`Page Up` 或 `Page Down` 調整亮度，`Ctrl`+`Alt`+`M` 將聲音靜音。

### 外掛

![LG TV 與記憶體燈光外掛](docs/media/plugins.png)

| 外掛 | 提供 | 需要 |
|---|---|---|
| **LG TV** | 電源、音量、聲音輸出、輸入、應用程式、遙控按鍵與關閉螢幕。可隨電腦開關電視 | 家用網路上的 LG webOS 電視 |
| **記憶體燈光** | 開關、亮度與顏色 | 已啟動 SDK 伺服器的 [OpenRGB](https://openrgb.org/) |

在設定裡按一下即可安裝，也可在那裡開啟或關閉。若要移除，先關閉外掛，再刪除 `plugins` 資料夾中的 DLL。

### 語言

![程式的英文、繁體中文與簡體中文介面](docs/media/languages.png)

English、繁體中文和简体中文。除非你在設定中另選語言，程式會跟隨 Windows。對應的更新內容在 [CHANGELOG.md](CHANGELOG.md)、[docs/changelog/zh-Hant.md](docs/changelog/zh-Hant.md) 和 [docs/changelog/zh-Hans.md](docs/changelog/zh-Hans.md)。

## 安裝

需要 64 位元 Windows 11，包括 Windows on ARM。Windows 10 尚未測試。

**winget**

```powershell
winget install sinhong2011.AshlarDisplay
```

**Scoop**

```powershell
scoop bucket add sinhong2011 https://github.com/sinhong2011/scoop-bucket
scoop install ashlardisplay
```

**或直接下載檔案**

1. 從 [Releases](https://github.com/sinhong2011/ashlardisplay/releases/latest) 下載：64 位元 Intel 或 AMD 用 `AshlarDisplay-<version>-win-x64.exe`，Windows on ARM 用 `AshlarDisplay-<version>-win-arm64.exe`。`ashlardisplay.exe` 是同一個 x64 程式。
2. 放到專用資料夾後開啟。沒有安裝程式。之後加入的外掛會放在旁邊的 `plugins` 資料夾。在 ARM 上，設定會從該發行版安裝 ARM64 外掛。
3. 程式尚未簽署，因此第一次執行時 Windows SmartScreen 可能會警告。若要核對下載檔，請把它的雜湊值與同一發行版的 `SHA256SUMS.txt` 比較：

   ```powershell
   Get-FileHash .\AshlarDisplay-*-win-*.exe
   ```

Scoop 更新程式時會保留已安裝的外掛。winget 升級後，若外掛不見了，請再到設定裡安裝一次。

**若要更新，** 請使用當初安裝的方式（`winget upgrade sinhong2011.AshlarDisplay` 或 `scoop update ashlardisplay`），或開啟設定並選擇「立即檢查」。程式會下載新版本、核對、重新啟動；若新版本無法啟動，會回到舊版本。

**若要移除，** 先在設定關閉「隨 Windows 啟動」，結束程式，再用 winget 或 Scoop 解除安裝，或刪除資料夾。設定會留在 `%LOCALAPPDATA%\AshlarDisplay`，直到你一併刪除該資料夾。

## 隱私

程式沒有帳號，也沒有遙測。只有在你檢查更新、安裝更新或安裝外掛時，才會連線 GitHub；若開啟「每天檢查更新」，則每天一次，而這項預設是關閉的。外掛也會使用網路：LG TV 與家用網路上的電視通訊，記憶體燈光與這台電腦上的 OpenRGB 通訊。設定保存在 `%LOCALAPPDATA%\AshlarDisplay\settings.ini`，電視配對金鑰會以你的 Windows 使用者加密。

## 使用須知

- 有些螢幕在控制項被鎖定時，仍回傳上一次的讀值，因此 `display.c` 在顯示或寫入前會交叉核對每一次 DDC/CI 讀取。
- 亮度低於 30% 時，由可點穿的黑色視窗負責調暗。它無法蓋住獨佔全螢幕的遊戲或滑鼠指標。
- 變更解析度、更新率、旋轉、主顯示器、鏡像或開啟哪些螢幕後，若未選擇保留，15 秒後會還原。結束程式也會還原。
- 情境若要開啟或關閉螢幕，也會問同一個問題。它會先開啟需要的螢幕，再關閉其他螢幕，並最多等待 45 秒，讓需要喚醒的電視跟上。
- 色溫、gamma 與影像對比使用顯示卡的 gamma ramp。結束時會還原原本的設定。
- 設定預設聲音裝置、應用程式自己的輸出，以及 SDR 亮度，使用的是 Windows 的私人介面，因為沒有公開介面。
- LG TV 外掛：配對時會釘選電視的憑證。配對金鑰以你的 Windows 使用者加密，存在 `%LOCALAPPDATA%\AshlarDisplay\settings.ini`。
- 目前的 LG 韌體會擋下舊開源遙控所附的公開測試憑證，因此配對未簽署。未簽署的應用程式可以讀取 OLED 亮度，但不能更改它或畫面模式。
- 視窗使用 Mica。視窗在背景時，Windows 會關閉色調。
- 顏色接近實色，因為 Windows 在 HDR 螢幕上混合透明圖層的方式不同。請在實際螢幕上確認外觀，不要只看截圖。
- 聲音輸出會跟同名的顯示器一起顯示。若兩個顯示器同名，或沒有相符項目，它會留在聲音頁。
- 增強與等化器：應用程式自己的聲音會降到 -60 dB，由 AshlarDisplay 擷取、處理後再播放，因此聽起來會稍晚。若 AshlarDisplay 被強制結束，經過處理的應用程式會幾乎無聲，直到 AshlarDisplay 再次啟動。
- LG TV：遙控按鍵與電視本身的應用程式清單，需要比第一版更多的權限。請在該頁重新配對以取得這些權限。

## 自行建置

你需要 [Blood](https://blood-lang.org/) 0.0.22、Clang，以及含 Windows SDK 的 Visual Studio C++ 工具。請使用 Developer prompt，或在使用者環境變數 `INCLUDE` 與 `LIB` 設定它們的路徑。ARM64 建置還需要 Visual Studio 的 ARM64 C++ 工具。

```powershell
git clone https://github.com/sinhong2011/ashlardisplay.git
cd ashlardisplay
blood pkg fetch
blood test
blood build ashlardisplay.main -o ashlardisplay.exe
plugins\lgtv\build.cmd
plugins\ram\build.cmd
```

預設複製的是 `develop`。已發行的版本在 `main` 與 [Releases](https://github.com/sinhong2011/ashlardisplay/releases)。

`tools\package.ps1` 會建置全部檔案，並把發行檔放到 `dist\`。`tools\package.ps1 -Arch arm64` 會把 ARM64 檔放到 `dist-arm64\`。請先關閉 AshlarDisplay：執行中的程式會鎖住 `ashlardisplay.exe`。

### 檔案位置

| 檔案 | 內容 |
|---|---|
| `main.blood` | 狀態、更新與視窗迴圈 |
| `widgets.blood` | 色盤、動態、圖示與共用控制項 |
| `view.blood` | 各頁面 |
| `scenes.blood`、`news.blood` | 情境頁與更新內容頁 |
| `native.blood` | 連到 C 層的繫結；數字與 `native/ash.h` 一致 |
| `app_tests.blood` | 無介面測試 |
| `native/display.c` | 模式、HDR、SDR 亮度、DDC/CI 亮度與對比 |
| `native/audio.c` | 輸出、麥克風、應用程式音量與應用程式輸出（Core Audio） |
| `native/picture.c` | 混音器中各應用程式的圖示 |
| `native/update.c` | 從 GitHub Releases 更新與下載外掛 |
| `native/scene.c` | 保存情境，並逐步套用 |
| `native/plugin.c` | 尋找、載入與卸載外掛 |
| `native/ash_plugin.h` | 外掛要實作的介面 |
| `plugins/lgtv/` | LG TV 外掛：webOS 探索、配對、控制與 Wake-on-LAN |
| `plugins/ram/` | 記憶體燈光外掛：透過本機 OpenRGB 伺服器控制燈光 |
| `native/panel.c` | 從系統匣圖示開啟的面板，以及圖示 |
| `native/tray.c` | 系統匣圖示、快速鍵、電源事件、隨 Windows 啟動、視窗的 Mica 材質 |
| `packaging/scoop/`、`packaging/winget/` | 目前發行版的 Scoop 與 winget 資訊清單 |

每個原生模組都有自己的工作執行緒和上鎖的快照。介面每秒讀取兩次快照，從不等待硬體。

### 撰寫外掛

外掛是 `plugins` 資料夾中的 DLL。它匯出 `ash_plugin`，並以項目清單描述控制項；程式會把它畫在自己的頁面，需要時也畫在系統匣面板。標了 `ASH_SCENE` 的項目會被情境記住。[`native/ash_plugin.h`](native/ash_plugin.h) 就是完整介面，[`plugins/ram/ram.c`](plugins/ram/ram.c) 是小型範例。

外掛在程式內以相同權限執行，因此只加入你信任的外掛。更換 DLL 前，請先關閉該外掛。

### 翻譯

文字在 `lang.blood`（視窗）、`native/lang.c`（系統匣）、`plugins/lgtv/tv_text.h` 和 `plugins/ram/ram_text.h`。中文使用微軟正黑體 UI 或微軟雅黑 UI，字母與數字使用 Segoe UI（`native/font.c`）。若更改發行說明或本頁內容，請一併更新 [CHANGELOG.md](CHANGELOG.md)、`docs/changelog/` 裡的兩個檔案、[README.md](README.md)、[README.zh-Hant.md](README.zh-Hant.md) 和 [README.zh-Hans.md](README.zh-Hans.md)。

## 參與開發

歡迎回報錯誤、修正、翻譯與外掛。

1. 開新問題前，先搜尋 [現有問題](https://github.com/sinhong2011/ashlardisplay/issues)。請寫明你使用的版本、預期結果與實際情況。附上截圖會有幫助。
2. 從 `develop` 開分支。[CONTRIBUTING.md](CONTRIBUTING.md) 說明 Git Flow、CI 與發行流程。
3. 開 pull request 前先執行 `blood check` 與 `blood test`。GitHub 也會檢查、測試並建置每一個 pull request。

請把使用者看得到的說明寫進三份更新內容，建置或發行工作不要寫進去。

## 授權

[MIT](LICENSE)。你可以在保留著作權聲明與授權文字的前提下，使用、複製、修改與散布原始碼，也可用於閉源作品。圖片顯示真實介面，裝置為虛構。產品名稱與應用程式圖示屬於其各自所有者。
