// The language in use, and the tray panel's text in Traditional and Simplified Chinese.
#include "ash.h"

static volatile LONG picked = -1;                   // 0 follows Windows, then English, Traditional, Simplified
int lang_pick(void) { if (picked < 0) { int v = cfg_int(L"language", 0); picked = v < 0 || v > 3 ? 0 : v; } return picked; }
void lang_set(int v) { picked = v < 0 || v > 3 ? 0 : v; cfg_set_int(L"language", picked); }
void lang_preview(int v) { picked = v < 0 || v > 3 ? 0 : v; }
int lang_now(void) {                                // 0 English, 1 Traditional Chinese, 2 Simplified Chinese
    int v = lang_pick(); if (v) return v - 1;
    LANGID w = GetUserDefaultUILanguage(); if (PRIMARYLANGID(w) != LANG_CHINESE) return 0;
    WORD s = SUBLANGID(w); return s == SUBLANG_CHINESE_TRADITIONAL || s == SUBLANG_CHINESE_HONGKONG || s == SUBLANG_CHINESE_MACAU ? 1 : 2;
}
const wchar_t *tr(const wchar_t *en) {              // text without an entry stays as it is
    static const wchar_t *const T[][3] = {
        { L"Keep this layout? Going back in %d s", L"保留這個設定？%d 秒後還原", L"保留此设置？%d 秒后还原" },
        { L"Go back", L"還原", L"还原" },
        { L"Keep", L"保留", L"保留" },
        { L"Off", L"關閉", L"关闭" },
        { L"Muted", L"靜音", L"静音" },
        { L"Resolution", L"解析度", L"分辨率" },
        { L"Refresh rate", L"更新率", L"刷新率" },
        { L"Scale", L"縮放", L"缩放" },
        { L"Rotation", L"旋轉", L"旋转" },
        { L"Input source", L"輸入源", L"输入源" },
        { L"SDR content brightness", L"SDR 內容亮度", L"SDR 内容亮度" },
        { L"Microphone", L"麥克風", L"麦克风" },
        { L"Sound output", L"聲音輸出", L"声音输出" },
        { L"Mute", L"靜音", L"静音" }, { L"Unmute", L"取消靜音", L"取消静音" },
        { L"Mute %s", L"將 %s 靜音", L"将 %s 静音" }, { L"Unmute %s", L"取消 %s 靜音", L"取消 %s 静音" },
        { L"Playing on %s", L"正在 %s 播放", L"正在 %s 播放\x200b" },
        { L"Output: %s", L"輸出：%s", L"输出：%s" }, { L"Output: %s (default)", L"輸出：%s（預設）", L"输出：%s（默认）" },
        { L"Black out the screen", L"讓螢幕全黑", L"让屏幕全黑" }, { L"Restore brightness", L"恢復亮度", L"恢复亮度" },
        { L"Quit AshlarDisplay", L"結束 AshlarDisplay", L"退出 AshlarDisplay" },
        { L"Default output", L"預設輸出", L"默认输出" },
        { L"Play sound here", L"在這裡播放", L"在此处播放" },
        { L"Make main display", L"設為主顯示器", L"设为主显示器" },
        { L"Turn off display", L"關閉顯示器", L"关闭显示器" },
        { L"Show less", L"收合", L"收起" },
        { L"%d more", L"還有 %d 個", L"还有 %d 个" },
        { L"Sound", L"聲音", L"声音" },
        { L"Scenes", L"情境", L"情景" }, { L"Setting everything up...", L"正在套用…", L"正在应用…" }, { L"Not everything could be set", L"有些設定沒有套用", L"有些设置未能应用" },
        { L"Apps", L"應用程式", L"应用" },
        { L"System sounds", L"系統音效", L"系统声音" },
        { L"RAM lights", L"記憶體燈光", L"内存灯光" },
        { L"AshlarDisplay is still running", L"AshlarDisplay 仍在執行", L"AshlarDisplay 仍在运行" },
        { L"Double-click the tray icon to open it. Quit from its menu.", L"按兩下系統匣圖示即可開啟，要結束請用它的選單。", L"双击托盘图标即可打开，要退出请用它的菜单。" },
        { L"Open AshlarDisplay", L"開啟 AshlarDisplay", L"打开 AshlarDisplay" }
    };
    int l = lang_now(); if (l) for (size_t i = 0; i < _countof(T); i++) if (!wcscmp(en, T[i][0])) return T[i][l];
    return en;
}
