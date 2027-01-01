<div align="center">

![AshlarDisplay：螢幕與聲音，集中在一處](docs/media/hero.png)

# AshlarDisplay

螢幕與聲音，集中在一處。適用於 Windows。

[![CI](https://github.com/sinhong2011/ashlardisplay/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/sinhong2011/ashlardisplay/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/sinhong2011/ashlardisplay)](https://github.com/sinhong2011/ashlardisplay/releases/latest)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![Windows 11](https://img.shields.io/badge/Windows-11-0078D4)](#安裝)

[![下載 Windows 版 (x64)](docs/media/download-windows.zh-Hant.svg)](https://github.com/sinhong2011/ashlardisplay/releases/latest/download/ashlardisplay.exe)

[ARM64 與校驗碼](https://github.com/sinhong2011/ashlardisplay/releases/latest) · [影片（28 秒）](docs/media/ashlardisplay.mp4) · [更新內容](docs/changelog/zh-Hant.md) · [參與開發](CONTRIBUTING.md) · [問題回報](https://github.com/sinhong2011/ashlardisplay/issues)

[English](README.md) · **繁體中文** · [简体中文](README.zh-Hans.md)

</div>

AshlarDisplay 以 [MIT 授權](LICENSE) 免費開源。它把亮度、顯示設定，以及每個應用程式的音量和輸出，放在同一個小視窗裡，常用控制則在系統匣面板。外掛可加入 LG TV 遙控和記憶體燈光。原始碼、發行檔與問題追蹤都在 [GitHub](https://github.com/sinhong2011/ashlardisplay)。

<p align="center"><a href="docs/media/ashlardisplay.mp4"><img src="docs/media/demo.gif" width="960" alt="完整系統匣面板、各螢幕控制、聲音、情境與 RGB 燈效"></a></p>

<sub>示範畫面使用範例應用程式與情境。</sub>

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

按「識別」可在每台啟用的螢幕上顯示編號和名稱三秒鐘。用「重新命名」設定本機名稱，清空並儲存即可還原型號。

- **亮度。** 預設最低為 1%。在設定開啟「允許將亮度調至 0%」，即可調到全黑，並啟用一鍵全黑按鈕。
- **亮度模式。** 每台螢幕預設使用「混合」。「原生」直接調整 DDC/CI 亮度，略過曲線。若螢幕未提供亮度控制，會改用桌面調光。「軟體」只調暗桌面，100% 時保留目前的背光亮度。
- **螢幕原生控制 (DDC/CI)。** SDR 和 HDR 下會分別顯示螢幕支援的亮度與對比。拖曳結束後會核對螢幕讀值，部分預設會鎖定這些控制項。HDR 下可用「SDR 內容亮度」單獨調整 Windows 的 SDR 白點。
- **系統匣亮度優先順序。** 在設定中選擇跟隨各螢幕設定，或為面板滑桿、圖示滾輪和亮度快捷鍵指定模式。圖示與螢幕提示會顯示對應的百分比。
- **顯示模式。** 解析度、更新率、縮放、旋轉、HDR、鏡像，以及開啟哪些螢幕。有風險的變更若未選擇保留，15 秒後會自行還原。
- **排列。** 拖動顯示器即可調整位置。
- **畫面。** 每個顯示器可調對比、色溫、gamma 和影像對比。

- **亮度曲線。** 混合模式下，可在「畫面」為每台螢幕設定中間亮度。滑桿在 50% 時可對應 30% 到 70% 的輸出，按「重設」恢復線性。程式會先計算同步比例，再套用曲線。切換情境時保留校準。

### 聲音

![聲音頁](docs/media/sound.png)

按應用程式音量列上的「EQ」可調整增強與五段等化器。收合後仍會套用設定。聲音頁會列出所有 Windows 輸出裝置，包含 HDMI。

- **每個應用程式** 都有自己的音量、靜音和輸出裝置。
- **增強與等化器** 只套用在你選的應用程式：最高 300%、五段等化與現成設定。不必安裝驅動程式。
- **看見正在播放的項目。** 移動的長條標出目前正在發聲的應用程式與裝置。
- **裝置。** 選擇預設輸出與麥克風，並調整它們的音量。

### 情境

![情境與日出日落設定](docs/media/scenes.png)

把一切調到喜歡的樣子，再存成「工作」或「電影」這樣的名稱。在情境頁或系統匣按一下，就能全部套用回來。

- **會記住的項目。** 開啟哪些螢幕、亮度、對比、HDR、SDR 內容亮度與畫面，還有使用中的聲音輸出、音量、靜音和外掛提供的設定，例如電視電源和燈光顏色。
- **不會更動的項目。** 解析度、排列，以及單一應用程式的音量。每個情境也可以分別排除顯示器、聲音或外掛。

在情境編輯器輸入程式檔名（例如 `vlc.exe`）並儲存。程式停在前景半秒後觸發一次，每個情境可綁定一個不重複的檔名。清空並儲存即可解除。切換到未綁定的程式會保留目前設定，檔名只在本機比對。

儲存程式規則後，可開啟「程式結束時還原設定」。切換視窗時情境會保留。如果同時使用多個暫時情境，關閉最近的程式會回到前一個仍在執行的程式情境。手動或排程套用其他情境會取消還原。請讓 AshlarDisplay 留在系統匣執行。

### 系統匣面板

![系統匣面板](docs/media/tray.png)

在「設定 → 系統匣面板」用箭頭排序、隱藏區塊或設定預設收合。按一下區塊標題即可暫時展開。在滑桿外捲動可查看其餘控制項。「顯示螢幕提示」可控制用快捷鍵或系統匣圖示滾輪調整時的亮度與音量提示。

按一下系統匣圖示，即可使用情境、亮度、HDR、聲音、每個應用程式的音量與輸出、電視和燈光。按兩下則開啟完整視窗。
在面板的亮度或 SDR 內容亮度滑桿上滾動滑鼠滾輪，每格微調 1 個百分點。

![四種系統匣滾輪控制模式](docs/media/wheel.png)

快速鍵可在設定中開啟：`Ctrl`+`Alt`+`Page Up` 或 `Page Down` 調整亮度，`Ctrl`+`Alt`+`M` 將聲音靜音。

在設定的「系統匣控制模式」選擇主螢幕、指定螢幕、所有顯示器或每台螢幕獨立圖示。游標停在圖示上可看螢幕名稱，滾輪每格調整 1 個百分點。所有顯示器模式會顯示平均亮度，各台從自己的亮度增減。系統匣控制不受同步亮度設定影響，指定的螢幕離線時會暫停滾輪控制。若 Windows 將新圖示放進隱藏區，可展開箭頭並將圖示拖到工作列。

也可使用 `ashlardisplay.exe tray-mode primary`、`tray-mode ID`（用 `list` 查螢幕 ID）、`tray-mode all` 或 `tray-mode each` 切換。

### 命令列

請先啟動同一份執行檔，並將以下檔名改成實際名稱。`--tray` 會等到需要時才載入主視窗。啟動時加上 `--portable` 可將 settings.ini 存在執行檔旁，資料夾需可寫入。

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

使用 `--help` 查看所有指令。啟動後可指定 `primary`（預設）、`all` 或 `list` 列出的數字 ID。指定目標會略過同步。百分比可用絕對值或帶正負號的增減值。`volume` 控制螢幕喇叭，`curve` 範圍為 0–100，50 為線性。`input` 接受單台螢幕支援的十進位輸入源代碼。`scene '#2'` 以 ID 套用情境。`show` 和 `hide` 控制主視窗。結束碼 0 表示已接受，2 表示參數錯誤，3 表示未啟動或無回應，4 表示目標不明或不支援。硬體會在背景套用變更。

同一個執行檔會以獨立程序顯示主視窗，隱藏時結束該程序，釋放繪圖與系統圖示資源。系統匣持續管理硬體與音訊。量測工具會加總開窗時兩個程序的工作集，共用頁面可能重複計入，隱藏後則確認只剩系統匣。程式不主動要求 Windows 回收工作集。

在 PowerShell 7 執行 `./tools/measure.ps1 -Exe .\AshlarDisplay.exe -Runs 3 -Seconds 5 -CheckWindow -Cycles 5 -AfterSeconds 65 -MaxAfterHideMiB 30`，可用獨立設定、無外掛的副本量測。啟動時間計至系統匣執行緒能回應訊息。待機取樣後，工具會開啟和隱藏主視窗五次，確認每次視窗都實際顯示、隱藏後已釋放，且系統匣仍能回應。每次隱藏 3 秒後記錄工作集和私有記憶體，最後一輪再取樣 65 秒。選用的 30 MiB 門檻只檢查隱藏後取樣的工作集。

加上 `-MinReleasedPrivateMiB 50` 可要求每次隱藏後的私有認可記憶體至少減少 50 MiB。`-MaxFinalPrivateMiB 30` 可檢查最後一次待機取樣是否低於 30 MiB。兩項檢查都獨立於工作集回收。`WindowSamples` 包含每次隱藏前後的私有認可記憶體、工作集、GDI 和 USER 物件數量。

### 外掛

![OpenRGB 記憶體燈效選單](docs/media/effects.png)

| 外掛 | 提供 | 需要 |
|---|---|---|
| **LG TV** | 電源、音量、聲音輸出、輸入、應用程式、遙控按鍵與關閉螢幕。可隨電腦開關電視 | 家用網路上的 LG webOS 電視 |
| **記憶體燈光** | 開關、亮度與顏色 | 已啟動 SDK 伺服器的 [OpenRGB](https://openrgb.org/) |

在設定裡按一下即可安裝，也可在那裡開啟或關閉。若要移除，先關閉外掛，再刪除 `plugins` 資料夾中的 DLL。

### 語言

![程式的英文、繁體中文與簡體中文介面](docs/media/languages.png)

在「設定 → 一般 → 語言」可選 English、繁體中文、简体中文或「跟隨 Windows」。程式會記住選擇，視窗、系統匣面板和通知會立即套用。對應的更新內容在 [CHANGELOG.md](CHANGELOG.md)、[docs/changelog/zh-Hant.md](docs/changelog/zh-Hant.md) 和 [docs/changelog/zh-Hans.md](docs/changelog/zh-Hans.md)。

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
   Get-FileHash .\ashlardisplay*.exe -Algorithm SHA256
   ```

Scoop 更新程式時會保留已安裝的外掛。winget 升級後，若外掛不見了，請再到設定裡安裝一次。

**若要更新，** 請使用當初安裝的方式（`winget upgrade sinhong2011.AshlarDisplay` 或 `scoop update ashlardisplay`），或開啟設定並選擇「立即檢查」。程式會下載新版本、核對、重新啟動；若新版本無法啟動，會回到舊版本。

**若要移除，** 先在設定關閉「隨 Windows 啟動」，結束程式，再用 winget 或 Scoop 解除安裝，或刪除資料夾。設定會留在 `%LOCALAPPDATA%\AshlarDisplay`，直到你一併刪除該資料夾。

## 隱私

程式沒有帳號，也沒有遙測。只有在你檢查更新、安裝更新或安裝外掛時，才會連線 GitHub；若開啟「每天檢查更新」，則每天一次，而這項預設是關閉的。外掛也會使用網路：LG TV 與家用網路上的電視通訊，記憶體燈光與這台電腦上的 OpenRGB 通訊。設定保存在 `%LOCALAPPDATA%\AshlarDisplay\settings.ini`，電視配對金鑰會以你的 Windows 使用者加密。

## 使用須知

- 有些螢幕在控制項被鎖定時，仍回傳上一次的讀值，因此 `display.c` 在顯示或寫入前會交叉核對每一次 DDC/CI 讀取。
- 混合模式下，關閉 HDR 時，主滑桿在 30% 以上調整螢幕本身，低於 30% 時由可點穿的黑色視窗調暗。開啟 HDR 或沒有 DDC/CI 時，全程使用這個視窗。它無法蓋住獨佔全螢幕的遊戲或滑鼠指標。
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

專案已包含 [Dracula 0.6.0](docs/DRACULA.md)。你需要 [Blood](https://blood-lang.org/) 0.0.30、Clang，以及含 Windows SDK 的 Visual Studio C++ 工具。請使用 Developer prompt，或在使用者環境變數 `INCLUDE` 與 `LIB` 設定它們的路徑。ARM64 建置還需要 Visual Studio 的 ARM64 C++ 工具。

```powershell
git clone https://github.com/sinhong2011/ashlardisplay.git
cd ashlardisplay
blood pkg fetch
blood test --engine native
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
| `native/window.c` | 主視窗程序的啟動、結束與系統匣通訊 |
| `packaging/scoop/`、`packaging/winget/` | 目前發行版的 Scoop 與 winget 資訊清單 |

每個原生模組都有自己的工作執行緒和上鎖的快照。視窗閒置時每半秒檢查資料是否改變，收到輸入就喚醒。只有音效頁或系統匣面板顯示時才取樣音量。主視窗預設使用 WARP 軟體繪圖，可在 `[app]` 設定 `software_rendering=0`，下次開窗時優先使用硬體加速。

執行 `./tools/measure-idle.ps1` 可比較目前程式開窗與隱藏時的閒置 CPU、GPU 引擎使用率總和、工作集和私人提交記憶體。測試包含已啟用的外掛，結束後程式會留在系統匣。

### 撰寫外掛

外掛是 `plugins` 資料夾中的 DLL。它匯出 `ash_plugin`，並以項目清單描述控制項；程式會把它畫在自己的頁面，需要時也畫在系統匣面板。標了 `ASH_SCENE` 的項目會被情境記住。[`native/ash_plugin.h`](native/ash_plugin.h) 就是完整介面，[`plugins/ram/ram.c`](plugins/ram/ram.c) 是小型範例。

外掛在程式內以相同權限執行，因此只加入你信任的外掛。更換 DLL 前，請先關閉該外掛。

### 翻譯

視窗和系統匣共用 `lang.blood` 中的 Dracula 譯文。`native/lang.c` 在常駐程序保留副本，關閉視窗後仍能顯示翻譯。外掛的文字在 `plugins/lgtv/tv_text.h` 和 `plugins/ram/ram_text.h`。中文使用微軟正黑體 UI 或微軟雅黑 UI，字母與數字使用 Segoe UI（`native/font.c`）。若更改發行說明或本頁內容，請一併更新 [CHANGELOG.md](CHANGELOG.md)、`docs/changelog/` 裡的兩個檔案、[README.md](README.md)、[README.zh-Hant.md](README.zh-Hant.md) 和 [README.zh-Hans.md](README.zh-Hans.md)。

## 參與開發

歡迎回報錯誤、修正、翻譯與外掛。

1. 開新問題前，先搜尋 [現有問題](https://github.com/sinhong2011/ashlardisplay/issues)。請寫明你使用的版本、預期結果與實際情況。附上截圖會有幫助。
2. 從 `develop` 開分支。[CONTRIBUTING.md](CONTRIBUTING.md) 說明 Git Flow、CI 與發行流程。
3. 開 pull request 前先執行 `blood check` 與 `blood test`。GitHub 也會檢查、測試並建置每一個 pull request。

請把使用者看得到的說明寫進三份更新內容，建置或發行工作不要寫進去。

## 授權

[MIT](LICENSE)。你可以在保留著作權聲明與授權文字的前提下，使用、複製、修改與散布原始碼，也可用於閉源作品。圖片顯示真實介面，裝置為虛構。產品名稱與應用程式圖示屬於其各自所有者。
