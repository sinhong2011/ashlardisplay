// Monitors: layout, modes and HDR through the display configuration API, brightness and contrast over
// DDC/CI, and picture adjustments through the graphics card's gamma ramp.
#include "ash.h"
#include <physicalmonitorenumerationapi.h>
#include <lowlevelmonitorconfigurationapi.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#ifndef ASH_TRIAL
#define ASH_TRIAL 0                                 // 1 checks layout changes without making them
#endif

#define MAX_D 16
#define MAX_HZ 12
#define MAX_RES 24
#define MAX_SCALE 12
#define MAX_IN 12
#define REVERT_MS 15000

typedef struct {
    uint32_t id; wchar_t gdi[32]; wchar_t name[80];
    int w, h, hz, primary, bright, contrast, sdr, bmax, cmax, hdr_ok, hdr;
    int hz_n, hz_at[MAX_HZ], silent, verify_bright, ddc_unconfirmed, verify_contrast, contrast_unconfirmed;
    ULONGLONG retry_at, probe_at;
    int probes;
    int res_n, res[MAX_RES], rot, off, x, y;        // sizes are packed as width << 16 | height
    int scale, scale_n, scale_at[MAX_SCALE];
    int input, input_n, input_at[MAX_IN];           // DDC/CI VCP 0x60 input source
    int vol, vmax, mute, mute_ok, mute_was;         // DDC/CI VCP 0x62 speaker volume and 0x8D mute
    LUID adapter; UINT32 target, source;
    HANDLE phys; int has_phys;                      // 0 is a valid monitor handle
} Disp;
typedef struct { uint32_t id; int bright, contrast, hdr, sdr, hz, res, rot, scale, primary, on, x, y, move, input, vol, mute, picture; } Want;

static Worker W;
static Disp S[MAX_D]; static int N;                 // published snapshot, under W.cs
static Want Q[MAX_D]; static int QN; static int rescan = 1;
static int want_keep = -1, want_mirror = -1, mirrored; // whole-layout requests, under W.cs
static struct { int on; ULONGLONG at; } revert;      // under W.cs
static Disp S0[MAX_D]; static int N0;               // the snapshot from before that change

static Disp *find(Disp *d, int n, uint32_t id) { for (int i = 0; i < n; i++) if (d[i].id == id) return &d[i]; return NULL; }
static int pct(DWORD v, DWORD max) { if (!max) return -1; if (v > max) v = max; return (int)((v * 100 + max / 2) / max); }

typedef struct { Disp *d; int n; } Scan;
static void open_physical(Disp *d, HMONITOR m) {
    // The first physical monitor behind this desktop region; cloned outputs share its controls.
    DWORD pn = 0;
    if (GetNumberOfPhysicalMonitorsFromHMONITOR(m, &pn) && pn > 0 && pn <= 8) {
        PHYSICAL_MONITOR pm[8];
        if (GetPhysicalMonitorsFromHMONITOR(m, pn, pm)) {
            d->phys = pm[0].hPhysicalMonitor; d->has_phys = 1;
            for (DWORD i = 1; i < pn; i++) DestroyPhysicalMonitor(pm[i].hPhysicalMonitor);
        }
    }
}
static BOOL CALLBACK on_monitor(HMONITOR m, HDC dc, LPRECT r, LPARAM lp) {
    (void)dc; (void)r;
    Scan *s = (Scan *)lp;
    MONITORINFOEXW mi; mi.cbSize = sizeof mi;
    if (s->n >= MAX_D || !GetMonitorInfoW(m, (MONITORINFO *)&mi)) return TRUE;
    Disp *d = &s->d[s->n];
    memset(d, 0, sizeof *d);
    wcsncpy_s(d->gdi, 32, mi.szDevice, _TRUNCATE);
    wcsncpy_s(d->name, 80, mi.szDevice, _TRUNCATE);
    d->primary = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
    d->bright = d->contrast = d->sdr = d->input = d->vol = d->mute = -1;
    DEVMODEW dm = {0}; dm.dmSize = sizeof dm;
    if (EnumDisplaySettingsW(d->gdi, ENUM_CURRENT_SETTINGS, &dm)) {
        d->w = (int)dm.dmPelsWidth; d->h = (int)dm.dmPelsHeight; d->hz = (int)dm.dmDisplayFrequency;
        d->rot = (int)dm.dmDisplayOrientation; d->x = dm.dmPosition.x; d->y = dm.dmPosition.y;
        DEVMODEW o = {0}; o.dmSize = sizeof o;
        for (DWORD i = 0; EnumDisplaySettingsW(d->gdi, i, &o); i++) {
            if (o.dmBitsPerPel != dm.dmBitsPerPel) continue;
            int f = (int)o.dmDisplayFrequency, k = 0, w = (int)o.dmPelsWidth, h = (int)o.dmPelsHeight;
            if ((w < h ? w : h) >= 720) {           // largest first
                int v = w << 16 | h;
                while (k < d->res_n && (d->res[k] >> 16) * (d->res[k] & 0xffff) > w * h) k++;
                int at = k; while (at < d->res_n && d->res[at] != v) at++;
                if (at == d->res_n && k < MAX_RES) {
                    if (d->res_n == MAX_RES) d->res_n--;
                    memmove(&d->res[k + 1], &d->res[k], sizeof(int) * (size_t)(d->res_n - k)); d->res[k] = v; d->res_n++;
                }
            }
            if (w != d->w || h != d->h) continue;
            k = 0; while (k < d->hz_n && d->hz_at[k] < f) k++;
            if ((k < d->hz_n && d->hz_at[k] == f) || d->hz_n >= MAX_HZ) continue;
            memmove(&d->hz_at[k + 1], &d->hz_at[k], sizeof(int) * (size_t)(d->hz_n - k));
            d->hz_at[k] = f; d->hz_n++;
        }
    }
    open_physical(d, m);
    s->n++;
    return TRUE;
}

static int sdr_read(const Disp *d);

// Text and window scale. The Settings app uses these two private requests; values are steps away
// from the scale Windows recommends for the screen.
static const int SCALES[MAX_SCALE] = { 100, 125, 150, 175, 200, 225, 250, 300, 350, 400, 450, 500 };
typedef struct { DISPLAYCONFIG_DEVICE_INFO_HEADER header; INT32 lo, now, hi; } ScaleGet;
typedef struct { DISPLAYCONFIG_DEVICE_INFO_HEADER header; INT32 step; } ScaleSet;
static int scale_get(const Disp *d, ScaleGet *g) {
    memset(g, 0, sizeof *g); g->header.type = (DISPLAYCONFIG_DEVICE_INFO_TYPE)-3; g->header.size = sizeof *g;
    g->header.adapterId = d->adapter; g->header.id = d->source;
    return DisplayConfigGetDeviceInfo(&g->header) == ERROR_SUCCESS && g->lo <= 0 && g->hi >= 0 && g->hi - g->lo < MAX_SCALE;
}
static void scale_read(Disp *d) {
    ScaleGet g; d->scale = -1; d->scale_n = 0;
    if (!scale_get(d, &g)) return;
    for (int i = 0; i <= g.hi - g.lo; i++) d->scale_at[d->scale_n++] = SCALES[i];
    int now = g.now < g.lo ? g.lo : g.now > g.hi ? g.hi : g.now; d->scale = SCALES[now - g.lo];
}
static int scale_write(const Disp *d, int pct) {
    ScaleGet g; if (!scale_get(d, &g)) return 0;
    for (int i = 0; i <= g.hi - g.lo; i++) if (SCALES[i] == pct) {
        ScaleSet s = {0}; s.header.type = (DISPLAYCONFIG_DEVICE_INFO_TYPE)-4; s.header.size = sizeof s;
        s.header.adapterId = d->adapter; s.header.id = d->source; s.step = i + g.lo;
        return DisplayConfigSetDeviceInfo(&s.header) == ERROR_SUCCESS;
    }
    return 0;
}

// The whole desktop layout, so any change can be undone in one step.
typedef struct { UINT32 pn, mn; DISPLAYCONFIG_PATH_INFO p[32]; DISPLAYCONFIG_MODE_INFO m[64]; } Layout;
static Layout undo;                                 // worker thread only
static int layout_read(Layout *l) {
    l->pn = 32; l->mn = 64;
    return QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &l->pn, l->p, &l->mn, l->m, NULL) == ERROR_SUCCESS;
}
static int layout_write(Layout *l, UINT32 extra) {
    UINT32 f = SDC_USE_SUPPLIED_DISPLAY_CONFIG | SDC_ALLOW_CHANGES;
    if (SetDisplayConfig(l->pn, l->p, l->mn, l->m, f | SDC_VALIDATE) != ERROR_SUCCESS) return 0;
    return ASH_TRIAL || SetDisplayConfig(l->pn, l->p, l->mn, l->m, f | SDC_APPLY | extra) == ERROR_SUCCESS;
}
static int path_of(const Layout *l, const Disp *d) {
    for (UINT32 i = 0; i < l->pn; i++) if (l->p[i].targetInfo.id == d->target && !memcmp(&l->p[i].targetInfo.adapterId, &d->adapter, sizeof(LUID))) return (int)i;
    return -1;
}
// The main display is the one at 0,0.
static int make_main(Layout *l, int path) {
    UINT32 at = l->p[path].sourceInfo.modeInfoIdx; if (at >= l->mn) return 0;
    POINTL o = l->m[at].sourceMode.position;
    for (UINT32 i = 0; i < l->mn; i++) if (l->m[i].infoType == DISPLAYCONFIG_MODE_INFO_TYPE_SOURCE) { l->m[i].sourceMode.position.x -= o.x; l->m[i].sourceMode.position.y -= o.y; }
    return 1;
}
static int set_main(const Disp *d) { Layout l; int i; return layout_read(&l) && (i = path_of(&l, d)) >= 0 && make_main(&l, i) && layout_write(&l, 0); }
// Moves one display on the desktop. The main one stays at 0,0, so moving it shifts the others instead.
static int set_place(const Disp *d, const Disp *all, int n, int x, int y, int save) {
    Layout l; int i, k = -1; if (!layout_read(&l) || (i = path_of(&l, d)) < 0) return 0;
    UINT32 at = l.p[i].sourceInfo.modeInfoIdx; if (at >= l.mn) return 0;
    l.m[at].sourceMode.position = (POINTL){ x, y };
    for (int j = 0; j < n; j++) if (all[j].primary) k = path_of(&l, &all[j]);
    return k >= 0 && make_main(&l, k) && layout_write(&l, save ? SDC_SAVE_TO_DATABASE : 0);
}
static int set_off(const Disp *d) {
    Layout l; int i;
    if (!layout_read(&l) || l.pn < 2 || (i = path_of(&l, d)) < 0) return 0; // never the last one
    memmove(&l.p[i], &l.p[i + 1], sizeof l.p[0] * (l.pn - (UINT32)i - 1)); l.pn--;
    if (d->primary && !make_main(&l, 0)) return 0;
    return layout_write(&l, 0);
}
static int topology(UINT32 t) { return SetDisplayConfig(0, NULL, 0, NULL, t | (ASH_TRIAL ? SDC_VALIDATE : SDC_APPLY)) == ERROR_SUCCESS; }

static void add_off(Disp *d, int *n) {              // connected screens that are not part of the desktop
    UINT32 pn = 0, mn = 0;
    if (GetDisplayConfigBufferSizes(QDC_ALL_PATHS, &pn, &mn) != ERROR_SUCCESS || !pn) return;
    DISPLAYCONFIG_PATH_INFO *p = calloc(pn, sizeof *p); DISPLAYCONFIG_MODE_INFO *m = calloc(mn ? mn : 1, sizeof *m);
    if (p && m && QueryDisplayConfig(QDC_ALL_PATHS, &pn, p, &mn, m, NULL) == ERROR_SUCCESS) for (UINT32 i = 0; i < pn && *n < MAX_D; i++) {
        if (!p[i].targetInfo.targetAvailable || (p[i].flags & DISPLAYCONFIG_PATH_ACTIVE)) continue;
        DISPLAYCONFIG_TARGET_DEVICE_NAME t = {0};
        t.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME; t.header.size = sizeof t;
        t.header.adapterId = p[i].targetInfo.adapterId; t.header.id = p[i].targetInfo.id;
        if (DisplayConfigGetDeviceInfo(&t.header) != ERROR_SUCCESS || !t.monitorDevicePath[0]) continue;
        uint32_t id = ash_hash(t.monitorDevicePath); int seen = 0;
        for (UINT32 k = 0; k < pn; k++) seen |= (p[k].flags & DISPLAYCONFIG_PATH_ACTIVE) && p[k].targetInfo.id == p[i].targetInfo.id && !memcmp(&p[k].targetInfo.adapterId, &p[i].targetInfo.adapterId, sizeof(LUID));
        if (seen || find(d, *n, id)) continue;
        Disp *o = &d[(*n)++]; memset(o, 0, sizeof *o);
        o->id = id; o->off = 1; o->bright = o->contrast = o->sdr = o->scale = o->input = o->vol = o->mute = -1; o->adapter = p[i].targetInfo.adapterId; o->target = p[i].targetInfo.id;
        wcsncpy_s(o->name, 80, t.monitorFriendlyDeviceName[0] ? t.monitorFriendlyDeviceName : L"Display", _TRUNCATE);
    }
    free(p); free(m);
}
// Advanced color can also mean an SDR display using automatic color
// management. Only HDR composition has an adjustable SDR white level.
static void read_color(Disp *d) {
#if defined(NTDDI_WIN11_GA) && NTDDI_VERSION >= NTDDI_WIN11_GA
    DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO_2 info = {
        .header = { DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO_2, sizeof info, d->adapter, d->target }
    };
    if (DisplayConfigGetDeviceInfo(&info.header) == ERROR_SUCCESS) {
        d->hdr_ok = info.highDynamicRangeSupported && !info.advancedColorLimitedByPolicy;
        d->hdr = info.activeColorMode == DISPLAYCONFIG_ADVANCED_COLOR_MODE_HDR;
        d->sdr = sdr_read(d);
        return;
    }
#endif
    DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO legacy = {
        .header = { DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO, sizeof legacy, d->adapter, d->target }
    };
    if (DisplayConfigGetDeviceInfo(&legacy.header) == ERROR_SUCCESS) {
        d->hdr_ok = legacy.advancedColorSupported && !legacy.advancedColorForceDisabled;
        d->hdr = legacy.advancedColorEnabled;
        d->sdr = sdr_read(d);
    }
}
static int set_hdr(const Disp *d, int enable) {
#if defined(NTDDI_WIN11_GA) && NTDDI_VERSION >= NTDDI_WIN11_GA
    DISPLAYCONFIG_SET_HDR_STATE hdr = {
        .header = { DISPLAYCONFIG_DEVICE_INFO_SET_HDR_STATE, sizeof hdr, d->adapter, d->target }
    };
    hdr.enableHdr = enable != 0;
    LONG result = DisplayConfigSetDeviceInfo(&hdr.header);
    if (result != ERROR_INVALID_PARAMETER && result != ERROR_NOT_SUPPORTED) return result == ERROR_SUCCESS;
#endif
    DISPLAYCONFIG_SET_ADVANCED_COLOR_STATE legacy = {
        .header = { DISPLAYCONFIG_DEVICE_INFO_SET_ADVANCED_COLOR_STATE, sizeof legacy, d->adapter, d->target }
    };
    legacy.enableAdvancedColor = enable != 0;
    return DisplayConfigSetDeviceInfo(&legacy.header) == ERROR_SUCCESS;
}
static int clones;                                  // worker thread only
static void add_paths(Disp *d, int n) {
    clones = 0;
    UINT32 pn = 0, mn = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &pn, &mn) != ERROR_SUCCESS || !pn) return;
    DISPLAYCONFIG_PATH_INFO *p = calloc(pn, sizeof *p);
    DISPLAYCONFIG_MODE_INFO *m = calloc(mn ? mn : 1, sizeof *m);
    if (p && m && QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &pn, p, &mn, m, NULL) == ERROR_SUCCESS) {
        for (UINT32 i = 0; i < pn; i++) {
            DISPLAYCONFIG_SOURCE_DEVICE_NAME src = {0};
            src.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME; src.header.size = sizeof src;
            src.header.adapterId = p[i].sourceInfo.adapterId; src.header.id = p[i].sourceInfo.id;
            for (UINT32 k = 0; k < i; k++) clones |= p[k].sourceInfo.id == p[i].sourceInfo.id && !memcmp(&p[k].sourceInfo.adapterId, &p[i].sourceInfo.adapterId, sizeof(LUID));
            if (DisplayConfigGetDeviceInfo(&src.header) != ERROR_SUCCESS) continue;
            for (int k = 0; k < n; k++) {
                if (d[k].target || wcscmp(d[k].gdi, src.viewGdiDeviceName)) continue;
                d[k].adapter = p[i].targetInfo.adapterId; d[k].target = p[i].targetInfo.id; d[k].source = p[i].sourceInfo.id;
                scale_read(&d[k]);
                // Windows cuts 59.95 Hz down to 59 here, while the real 59.94 Hz mode is also called 59.
                DISPLAYCONFIG_RATIONAL f = p[i].targetInfo.refreshRate;
                if (f.Denominator) { double r = (double)f.Numerator / f.Denominator, whole = floor(r + 0.5); if (fabs(r - whole) < 0.1 && fabs(r - whole / 1.001) > 0.005) d[k].hz = (int)whole; }
                DISPLAYCONFIG_TARGET_DEVICE_NAME t = {0};
                t.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME; t.header.size = sizeof t;
                t.header.adapterId = d[k].adapter; t.header.id = d[k].target;
                if (DisplayConfigGetDeviceInfo(&t.header) == ERROR_SUCCESS) {
                    if (t.monitorFriendlyDeviceName[0]) wcsncpy_s(d[k].name, 80, t.monitorFriendlyDeviceName, _TRUNCATE);
                    if (t.monitorDevicePath[0]) d[k].id = ash_hash(t.monitorDevicePath);
                }
                read_color(&d[k]);
            }
        }
    }
    free(p); free(m);
}

static int vcp(const Disp *d, BYTE code, DWORD *cur, DWORD *max) {
    MC_VCP_CODE_TYPE ty;
    for (int i = 0; d->has_phys && i < 3; i++) {
        if (GetVCPFeatureAndVCPFeatureReply(d->phys, code, &ty, cur, max)) return 1;
        Sleep(40);
    }
    return 0;
}
// Some monitors answer a control they have locked (brightness in HDR, say) with their previous
// reply. A reading counts only if it is the same after two different queries and is not the
// input-select reply. Without this we would show, and scale writes by, another control's value.
static int vcp_read(const Disp *d, BYTE code, int *max) {
    DWORD c0 = 0, m0 = 0, c1, m1, c2, m2, x, y;
    *max = 0;
    int input = vcp(d, 0x60, &c0, &m0);
    if (!vcp(d, code, &c1, &m1) || !m1 || (input && c1 == c0 && m1 == m0)) return -1;
    vcp(d, code == 0x10 ? 0x12 : 0x10, &x, &y);
    if (!vcp(d, code, &c2, &m2) || c1 != c2 || m1 != m2) return -1;
    *max = (int)m1; return pct(c1, m1);
}

// Parse DDC/CI capabilities string for VCP 0x60(...) supported input codes, with a fallback to common codes.
static void add_input_code(Disp *d, int code) {
    if (code <= 0 || code > 255 || d->input_n >= MAX_IN) return;
    for (int i = 0; i < d->input_n; i++) if (d->input_at[i] == code) return;
    d->input_at[d->input_n++] = code;
}
static void input_read(Disp *d) {
    DWORD cur = 0, max = 0;
    d->input = -1;
    if (!d->has_phys || !vcp(d, 0x60, &cur, &max)) return;
    int now = (int)(cur & 0xFF);
    if (now <= 0) return;
    d->input = now;
    // Supported input codes stay valid for the lifetime of the physical handle.
    if (d->input_n) { add_input_code(d, now); return; }
    DWORD len = 0;
    if (GetCapabilitiesStringLength(d->phys, &len) && len > 0 && len < 4096) {
        char *buf = malloc(len + 1);
        if (buf) {
            if (CapabilitiesRequestAndCapabilitiesReply(d->phys, buf, len)) {
                buf[len] = 0;
                const char *v = strstr(buf, "vcp(");
                if (!v) v = strstr(buf, "VCP(");
                if (v) {
                    const char *p = v + 4;
                    int depth = 1;
                    while (*p && depth > 0) {
                        if (*p == '(') depth++;
                        else if (*p == ')') depth--;
                        else if (depth == 1 && (p[0] == '6' && p[1] == '0' && p[2] == '(') && (p == v + 4 || p[-1] == ' ' || p[-1] == '(' || p[-1] == ')')) {
                            p += 3;
                            while (*p && *p != ')') {
                                while (*p == ' ' || *p == '\t') p++;
                                if (*p == ')' || !*p) break;
                                char *end = NULL;
                                long code = strtol(p, &end, 16);
                                if (end == p) { p++; continue; }
                                add_input_code(d, (int)code);
                                p = end;
                            }
                            break;
                        }
                        p++;
                    }
                }
            }
            free(buf);
        }
    }
    if (d->input_n == 0) {
        static const int COMMON[] = { 15, 16, 17, 18, 27 };
        for (int i = 0; i < (int)_countof(COMMON); i++) add_input_code(d, COMMON[i]);
    }
    add_input_code(d, now);
}
static void speaker_read(Disp *d) {
    d->vol = vcp_read(d, 0x62, &d->vmax);
    d->mute = -1; d->mute_ok = 0;
    if (d->vol >= 0) {
        DWORD mc = 0, mm = 0;
        if (vcp(d, 0x8D, &mc, &mm) && ((mc & 0xFF) == 1 || (mc & 0xFF) == 2)) {
            d->mute_ok = 1; d->mute = ((mc & 0xFF) == 1);
        } else {
            d->mute = (d->vol == 0);
        }
    }
}

// While HDR is on, Windows scales ordinary content by a "white level": 1000 is 80 nits, 6000 is 480.
// Reading it is documented; setting it is the private request the Settings app makes.
#define SET_SDR_WHITE_LEVEL ((DISPLAYCONFIG_DEVICE_INFO_TYPE)0xFFFFFFEE)
typedef struct { DISPLAYCONFIG_DEVICE_INFO_HEADER header; ULONG level; BYTE final; } SdrWhite;
static int sdr_read(const Disp *d) {
    DISPLAYCONFIG_SDR_WHITE_LEVEL w = {0};
    w.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SDR_WHITE_LEVEL; w.header.size = sizeof w;
    w.header.adapterId = d->adapter; w.header.id = d->target;
    if (!d->hdr || DisplayConfigGetDeviceInfo(&w.header) != ERROR_SUCCESS) return -1;
    int p = ((int)w.SDRWhiteLevel - 1000 + 25) / 50;
    return p < 0 ? 0 : p > 100 ? 100 : p;
}
static int sdr_write(const Disp *d, int p) {
    SdrWhite w = {0};
    w.header.type = SET_SDR_WHITE_LEVEL; w.header.size = sizeof w;
    w.header.adapterId = d->adapter; w.header.id = d->target;
    w.level = (ULONG)(1000 + p * 50); w.final = 1;
    return DisplayConfigSetDeviceInfo(&w.header) == ERROR_SUCCESS;
}

// Changes the size, rate and rotation together; 0 or -1 keeps a value. When the wanted rate does not
// exist at a new size, the fastest one that does is used.
static int set_mode(const wchar_t *gdi, int res, int hz, int rot) {
    DEVMODEW dm = {0}; dm.dmSize = sizeof dm;
    if (!EnumDisplaySettingsW(gdi, ENUM_CURRENT_SETTINGS, &dm)) return 0;
    if (res > 0) { dm.dmPelsWidth = (DWORD)(res >> 16); dm.dmPelsHeight = (DWORD)(res & 0xffff); }
    if (rot >= 0) {
        if ((rot ^ (int)dm.dmDisplayOrientation) & 1) { DWORD t = dm.dmPelsWidth; dm.dmPelsWidth = dm.dmPelsHeight; dm.dmPelsHeight = t; }
        dm.dmDisplayOrientation = (DWORD)rot;
    }
    if (hz > 0) dm.dmDisplayFrequency = (DWORD)hz;
    dm.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL | DM_DISPLAYFREQUENCY | (rot >= 0 ? DM_DISPLAYORIENTATION : 0);
    if (ChangeDisplaySettingsExW(gdi, &dm, NULL, CDS_TEST, NULL) != DISP_CHANGE_SUCCESSFUL) {
        if (res <= 0) return 0;
        DEVMODEW o = {0}; o.dmSize = sizeof o; DWORD best = 0;
        for (DWORD i = 0; EnumDisplaySettingsW(gdi, i, &o); i++) if (o.dmPelsWidth == dm.dmPelsWidth && o.dmPelsHeight == dm.dmPelsHeight && o.dmBitsPerPel == dm.dmBitsPerPel && o.dmDisplayFrequency > best) best = o.dmDisplayFrequency;
        dm.dmDisplayFrequency = best;
        if (!best || ChangeDisplaySettingsExW(gdi, &dm, NULL, CDS_TEST, NULL) != DISP_CHANGE_SUCCESSFUL) return 0;
    }
    return ASH_TRIAL || ChangeDisplaySettingsExW(gdi, &dm, NULL, 0, NULL) == DISP_CHANGE_SUCCESSFUL;
}

// Picture adjustments and per-display synced brightness ratio (0..100, 50 = 100%, 0 = 50%, 100 = 150%).
typedef struct { uint32_t id; int warm, gamma, soft, ratio, curve, mode, live; WORD was[3][256]; } Pic;
static Pic P[MAX_D]; static int PN;                 // under W.cs
static Pic *pic_of(uint32_t id) {
    for (int i = 0; i < PN; i++) if (P[i].id == id) return &P[i];
    if (PN == MAX_D) return NULL;
    Pic *p = &P[PN++]; wchar_t k[32]; memset(p, 0, sizeof *p); p->id = id;
    swprintf_s(k, 32, L"warm_%u", id); p->warm = cfg_int(k, 0);
    swprintf_s(k, 32, L"gamma_%u", id); p->gamma = cfg_int(k, 50);
    swprintf_s(k, 32, L"soft_%u", id); p->soft = cfg_int(k, 50);
    swprintf_s(k, 32, L"ratio_%u", id); p->ratio = cfg_int(k, 50);
    if (p->ratio < 0) p->ratio = 0; else if (p->ratio > 100) p->ratio = 100;
    swprintf_s(k, 32, L"curve_%u", id); p->curve = cfg_int(k, 50);
    if (p->curve < 0 || p->curve > 100) p->curve = 50;
    swprintf_s(k, 32, L"brightness_mode_%u", id); p->mode = cfg_int(k, BR_HYBRID);
    if (p->mode < BR_HYBRID || p->mode > BR_SOFTWARE) p->mode = BR_HYBRID;
    return p;
}
static int ratio_pct(uint32_t id) { const Pic *p = pic_of(id); return p ? 50 + p->ratio : 100; }
static void pic_ramp(const Pic *p, WORD out[3][256]) {
    double tint[3] = { 1, 1 - 0.22 * p->warm / 100, 1 - 0.48 * p->warm / 100 };
    double g = pow(2.0, (50 - p->gamma) / 60.0), c = 0.6 + 0.8 * p->soft / 100;
    for (int i = 0; i < 256; i++) {
        double v = pow(i / 255.0, g); v = (v - 0.5) * c + 0.5; v = v < 0 ? 0 : v > 1 ? 1 : v;
        for (int k = 0; k < 3; k++) {               // Windows refuses ramps further than this from a straight line
            double x = v * tint[k] * 65535, lin = i * 257.0; x = x < lin - 32000 ? lin - 32000 : x > lin + 32000 ? lin + 32000 : x;
            out[k][i] = (WORD)(x < 0 ? 0 : x > 65535 ? 65535 : x);
        }
    }
}
static int pic_apply(const Disp *d, int restore) {
    if (d->off || !d->gdi[0]) return 0;
    EnterCriticalSection(&W.cs); Pic *p = pic_of(d->id), c; if (p) c = *p; LeaveCriticalSection(&W.cs);
    if (!p || (!c.live && (restore || (c.warm == 0 && c.gamma == 50 && c.soft == 50)))) return 1;
    HDC dc = CreateDCW(NULL, d->gdi, NULL, NULL); if (!dc) return 0;
    static WORD ramp[3][256]; int ok = 1;
    if (!c.live) ok = GetDeviceGammaRamp(dc, c.was);
    int plain = restore || (c.warm == 0 && c.gamma == 50 && c.soft == 50);
    if (ok) { if (!plain) pic_ramp(&c, ramp); ok = SetDeviceGammaRamp(dc, plain ? c.was : ramp); }
    DeleteDC(dc);
    if (ok) { EnterCriticalSection(&W.cs); memcpy(p->was, c.was, sizeof c.was); p->live = !plain; LeaveCriticalSection(&W.cs); }
    return ok;
}

// Some monitors report a working backlight in HDR but ignore writes. Keep desktop dimming,
// Windows SDR white and the optional monitor control independent in that mode.
#define SPLIT 30
typedef struct { uint32_t id; int level, base, dim, was[3]; } Level;
static Level L[MAX_D]; static int LN;               // under W.cs
static Level *level_of(uint32_t id) { for (int i = 0; i < LN; i++) if (L[i].id == id) return &L[i]; return NULL; }
int display_allow_zero(void) { return cfg_int(L"allow_zero", 0) == 1; }
static int base_of(const Disp *d) { return d->hdr ? -1 : d->bright; }
// A quadratic through (0,0), (50,30..70), (100,100). Even at the extremes
// the slope stays positive. Sync and scene values live on the user side of this curve.
static int calibrated(int value, int curve) {
    int adjustment = (curve - 50) * value * (100 - value);
    int out = value + (adjustment + (adjustment < 0 ? -3125 : 3125)) / 6250;
    return value && !out ? 1 : value < 100 && out == 100 ? 99 : out;
}
static int uncalibrated(int out, int curve) {
    if (curve == 50 || !out || out == 100) return out;
    int best = 1;
    for (int i = 2; i < 100; i++)
        if (abs(calibrated(i, curve) - out) < abs(calibrated(best, curve) - out)) best = i;
    return best;
}
static int curve_of(uint32_t id) { const Pic *p = pic_of(id); return p ? p->curve : 50; }
static DWORD raw_brightness(int value, int max) {
    DWORD raw = (DWORD)((value * (uint64_t)max + 50) / 100);
    // Even 1% can round to hardware zero on a coarse DDC scale.
    return !raw && (value > 0 || !display_allow_zero()) ? 1 : raw;
}
// Compare against what the hardware scale can represent. An acknowledged
// write alone doesn't tell us whether an HDR preset accepted the change.
static void check_backlight(Disp *d, int value, int max) {
    int expected = pct(raw_brightness(d->bright, d->bmax), d->bmax);
    d->verify_bright = 0;
    d->ddc_unconfirmed = value < 0 || value != expected;
    if (value >= 0) { d->bright = value; d->bmax = max; }
}
static DWORD raw_contrast(int value, int max) {
    return (DWORD)((value * (uint64_t)max + 50) / 100);
}
static void check_contrast(Disp *d, int value, int max) {
    int expected = pct(raw_contrast(d->contrast, d->cmax), d->cmax);
    d->verify_contrast = 0;
    d->contrast_unconfirmed = value < 0 || value != expected;
    if (value >= 0) { d->contrast = value; d->cmax = max; }
}
static int brightness_mode(uint32_t id) {
    const Pic *p = pic_of(id);
    return p ? p->mode : BR_HYBRID;
}
static int control_mode(const Disp *d, int field) {
    int pref = field == D_TRAY_LEVEL ? tray_bright_pref() : 0;
    int mode = pref ? pref - 1 : brightness_mode(d->id);
    return mode == BR_NATIVE && d->bright < 0 ? BR_SOFTWARE : mode;
}
static int read_level(const Disp *d, int field) {
    int mode = control_mode(d, field);
    if (mode == BR_NATIVE) return d->bright;
    const Level *l = level_of(d->id); int b = base_of(d);
    if (mode == BR_SOFTWARE) return l ? l->dim : 100;
    if (l && l->base == b) return l->level;
    int out = b < 0 ? (l ? l->dim : 100) : l && l->dim < 100 ? (l->dim * SPLIT + 99) / 100 : SPLIT + b * (100 - SPLIT) / 100;
    return uncalibrated(out, curve_of(d->id));
}

static int level_read(const Disp *d) { return read_level(d, D_LEVEL); }

static void publish(const Disp *d, int n) {
    EnterCriticalSection(&W.cs);
    memcpy(S, d, sizeof(Disp) * (size_t)n); N = n; mirrored = clones;
    for (int i = 0; i < N; i++) if (!S[i].off) dim_moved(S[i].id, S[i].gdi);
    for (int i = 0; i < QN; i++) { // keep showing a value the user is still dragging
        Disp *p = find(S, N, Q[i].id); if (!p) continue;
        if (Q[i].bright >= 0) p->bright = Q[i].bright;
        if (Q[i].contrast >= 0) p->contrast = Q[i].contrast;
        if (Q[i].sdr >= 0 && p->hdr && p->sdr >= 0) p->sdr = Q[i].sdr;
        if (Q[i].input > 0) p->input = Q[i].input;
        if (Q[i].vol >= 0) p->vol = Q[i].vol;
        if (Q[i].mute >= 0) p->mute = Q[i].mute;
    }
    LeaveCriticalSection(&W.cs);
    tray_level_changed();
    ui_dirty();
}

// Remembers the layout from before the first unconfirmed change.
static void changed_layout(const Layout *before) {
    EnterCriticalSection(&W.cs);
    if (!revert.on) { undo = *before; revert.on = 1; memcpy(S0, S, sizeof S0); N0 = N; }
    revert.at = GetTickCount64() + REVERT_MS; rescan = 1;
    LeaveCriticalSection(&W.cs); SetEvent(W.wake);
}
static HANDLE thread;
static volatile LONG inspect, main_watch, panel_watch;
void display_watch(int panel, int enabled) {
    enabled = !!enabled;
    if (InterlockedExchange(panel ? &panel_watch : &main_watch, enabled) != enabled && W.wake) {
        if (enabled) InterlockedExchange(&inspect, 1);
        SetEvent(W.wake);
    }
}
void display_look(void) { InterlockedExchange(&inspect, 1); if (W.wake) SetEvent(W.wake); }

// Physical monitor buttons don't send Windows notifications. Keep a slow
// fallback for them, and refresh stale readings as soon as controls open.
static DWORD display_delay(int waiting, int verify, int visible, int hdr, ULONGLONG age) {
    if (waiting) return 250;
    if (verify) return 400;
    DWORD interval = visible ? 60000 : 300000;
    DWORD left = age >= interval ? 0 : interval - (DWORD)age;
    return visible && hdr && left > 5000 ? 5000 : left;
}
// After a background brightness-only read the other controls can still be stale.
static int controls_due(int visible, ULONGLONG now, ULONGLONG last, ULONGLONG full) {
    return visible ? now - full >= 60000 : now - last >= 300000;
}
// A new HDR preset can change both the supported VCP codes and their scales.
// Never use the previous preset's values for writes while the link settles.
static void color_changed(Disp *d, ULONGLONG now) {
    d->bright = d->contrast = -1;
    d->bmax = d->cmax = d->silent = 0;
    d->ddc_unconfirmed = d->contrast_unconfirmed = 0;
    d->verify_bright = d->verify_contrast = 0;
    d->probes = 0;
    d->probe_at = now + 2000;
}
static void probe_done(Disp *d, ULONGLONG now) {
    d->silent = !d->bmax && !d->cmax;
    d->probe_at = 0;
    if (++d->probes < 3 && (!d->bmax || !d->cmax))
        d->probe_at = now + (d->probes == 1 ? 2500 : 5000);
    else if (d->silent) d->retry_at = now + 300000;
}
static DWORD probe_delay(const Disp *d, int n, ULONGLONG now, DWORD delay) {
    for (int i = 0; i < n; i++) if (d[i].probe_at && !d[i].off) {
        if (d[i].probe_at <= now) return 0;
        if (d[i].probe_at - now < delay) delay = (DWORD)(d[i].probe_at - now);
    }
    return delay;
}
static int probe_missing(Disp *d) {
    // A mode change may temporarily leave Windows without a physical handle.
    if (!d->has_phys) {
        HMONITOR m = MonitorFromPoint((POINT){d->x, d->y}, MONITOR_DEFAULTTONULL);
        MONITORINFOEXW mi = { .cbSize = sizeof mi };
        if (m && GetMonitorInfoW(m, (MONITORINFO *)&mi) && !wcscmp(mi.szDevice, d->gdi))
            open_physical(d, m);
    }
    int had = d->bmax || d->cmax, changed = 0;
    if (d->has_phys) {
        if (!d->bmax) {
            d->bright = vcp_read(d, 0x10, &d->bmax);
            changed |= d->bmax > 0;
        }
        if (!d->cmax) {
            d->contrast = vcp_read(d, 0x12, &d->cmax);
            changed |= d->cmax > 0;
        }
        if (!had && changed) {
            d->input_n = 0;
            input_read(d);
            speaker_read(d);
        }
    }
    probe_done(d, GetTickCount64());
    return changed;
}
static DWORD WINAPI run(void *arg) {
    (void)arg;
    SetThreadDescription(GetCurrentThread(), L"Ashlar.Display");
    static Disp d[MAX_D], was[MAX_D]; int n = 0, boot = 1; ULONGLONG last = 0, full = 0;
    while (!g_stop) {
        ULONGLONG now = GetTickCount64();
        int look = InterlockedExchange(&inspect, 0);
        int visible = main_watch || panel_watch;
        EnterCriticalSection(&W.cs);
        int need = rescan;
        int due = controls_due(visible, now, last, full);
        int confirming = revert.on;
        rescan = 0;
        LeaveCriticalSection(&W.cs);
        if (!need && !confirming && (look || (visible && due))) {
            for (int i = 0; i < n; i++) if (!d[i].off) {
                Disp color = d[i];
                read_color(&color);
                scale_read(&color);
                if (color.scale != d[i].scale || color.hdr != d[i].hdr || color.hdr_ok != d[i].hdr_ok) { need = 1; break; }
                if (color.sdr >= 0 && color.sdr != d[i].sdr) {
                    d[i].sdr = color.sdr;
                    publish(d, n);
                }
            }
        }
        if (need) {
            for (int i = 0; i < n; i++) if (d[i].has_phys) DestroyPhysicalMonitor(d[i].phys);
            int wn = n; memcpy(was, d, sizeof was);
            Scan s = { d, 0 };
            EnumDisplayMonitors(NULL, NULL, on_monitor, (LPARAM)&s);
            n = s.n;
            add_paths(d, n); add_off(d, &n);
            int added = 0;
            for (int i = 0; i < n; i++) {
                if (!d[i].id) d[i].id = ash_hash(d[i].gdi);
                Disp *o = find(was, wn, d[i].id);   // hold the last values until the monitor answers
                if (o) {
                    if (!d[i].off && o->hdr != d[i].hdr) {
                        color_changed(&d[i], GetTickCount64());
                    } else if (!d[i].off) {
                        // Duplicate WM_DISPLAYCHANGE notifications must not restart the budget.
                        d[i].probe_at = o->probe_at; d[i].probes = o->probes;
                        d[i].ddc_unconfirmed = o->ddc_unconfirmed;
                        d[i].contrast_unconfirmed = o->contrast_unconfirmed;
                        d[i].bright = o->bright; d[i].contrast = o->contrast;
                        d[i].bmax = o->bmax; d[i].cmax = o->cmax; d[i].silent = o->silent;
                    }
                    d[i].input = o->input; d[i].input_n = o->input_n; memcpy(d[i].input_at, o->input_at, sizeof o->input_at);
                    d[i].vol = o->vol; d[i].vmax = o->vmax; d[i].mute = o->mute; d[i].mute_ok = o->mute_ok; d[i].mute_was = o->mute_was;
                } else if (!boot && !d[i].off) {
                    added = 1;
                }
            }
            boot = 0;
            for (int i = 0; i < n; i++) pic_apply(&d[i], 0); // a mode change resets the ramp
            publish(d, n);                          // names and modes first; DDC reads are slow
            if (added) scene_event(SCN_EV_CONNECT);
        }
        // A physical button changes VCP values, not the monitor topology.
        // In the background only brightness is needed for the tray and shortcuts.
        if (need || due) {
            // Keep and Go back must not queue behind slow DDC probes.
            // Both decisions already request another scan.
            for (int i = 0; i < n && !confirming; i++) {
                if (d[i].off || d[i].probe_at) continue;
                if (!d[i].has_phys) {
                    if (need) {
                        d[i].bright = d[i].contrast = d[i].input = d[i].vol = d[i].mute = -1;
                        d[i].input_n = d[i].bmax = d[i].cmax = d[i].vmax = 0;
                        publish(d, n);
                    }
                    continue;
                }
                if (!need && d[i].silent && (!visible || now < d[i].retry_at)) continue;
                if (!need && !visible) {
                    if (!d[i].bmax) continue;
                    int max, value = vcp_read(&d[i], 0x10, &max);
                    if (value >= 0 && (value != d[i].bright || max != d[i].bmax)) {
                        d[i].bright = value; d[i].bmax = max;
                        publish(d, n);
                    }
                    continue;
                }
                Disp before = d[i];
                if (need) d[i].input_n = 0;
                d[i].bright = vcp_read(&d[i], 0x10, &d[i].bmax);
                d[i].contrast = vcp_read(&d[i], 0x12, &d[i].cmax);
                d[i].silent = !d[i].bmax && !d[i].cmax;
                if (d[i].silent) {
                    // Avoid spending seconds probing an unsupported monitor every minute.
                    d[i].retry_at = GetTickCount64() + 300000;
                } else {
                    input_read(&d[i]);
                    speaker_read(&d[i]);
                }
                if (memcmp(&before, &d[i], sizeof before)) publish(d, n);
            }
            last = GetTickCount64();
            if (need || visible) full = last;
        }
        // Only the transitioning monitor gets extra reads. Leave the normal
        // background scan and the silent-monitor cooldown on their own clocks.
        for (int i = 0; i < n && !confirming && !g_stop; i++) {
            if (!d[i].off && d[i].probe_at && GetTickCount64() >= d[i].probe_at
                && probe_missing(&d[i])) publish(d, n);
        }
        Want q[MAX_D]; int qn, keep, mirror;
        EnterCriticalSection(&W.cs);
        qn = QN; memcpy(q, Q, sizeof q); QN = 0; keep = want_keep; mirror = want_mirror; want_keep = want_mirror = -1;
        LeaveCriticalSection(&W.cs);
        for (int i = 0; i < qn; i++) {
            Disp *p = find(d, n, q[i].id); if (!p) continue;
            if (q[i].bright >= 0 && p->has_phys && p->bmax > 0) {
                p->verify_bright = 0;
                if (SetVCPFeature(p->phys, 0x10, raw_brightness(q[i].bright, p->bmax))) {
                    p->bright = q[i].bright;
                    p->verify_bright = 1;
                    p->ddc_unconfirmed = 0;
                } else p->ddc_unconfirmed = 1;
            }
            if (q[i].contrast >= 0 && p->has_phys && p->cmax > 0) {
                p->verify_contrast = SetVCPFeature(p->phys, 0x12, raw_contrast(q[i].contrast, p->cmax)) != 0;
                p->contrast_unconfirmed = !p->verify_contrast;
                if (p->verify_contrast) p->contrast = q[i].contrast;
            }
            if (q[i].input > 0 && p->has_phys && SetVCPFeature(p->phys, 0x60, (DWORD)q[i].input)) p->input = q[i].input;
            if (q[i].vol >= 0 && p->vmax && SetVCPFeature(p->phys, 0x62, (DWORD)(q[i].vol * p->vmax + 50) / 100)) {
                p->vol = q[i].vol;
                if (p->vol > 0 && p->mute == 1) { if (p->mute_ok) SetVCPFeature(p->phys, 0x8D, 2); p->mute = 0; }
            }
            if (q[i].mute >= 0 && p->vmax) {
                if (p->mute_ok) { if (SetVCPFeature(p->phys, 0x8D, q[i].mute ? 1 : 2)) p->mute = q[i].mute; }
                else {
                    int target = q[i].mute ? 0 : (p->mute_was > 0 ? p->mute_was : 50);
                    if (q[i].mute && p->vol > 0) p->mute_was = p->vol;
                    if (SetVCPFeature(p->phys, 0x62, (DWORD)(target * p->vmax + 50) / 100)) { p->vol = target; p->mute = q[i].mute; }
                }
            }
            if (q[i].sdr >= 0 && p->hdr && p->sdr >= 0) {
                if (sdr_write(p, q[i].sdr)) p->sdr = q[i].sdr;
                else {
                    OutputDebugStringW(L"AshlarDisplay: Windows rejected SDR brightness. Hiding control until rescan.\n");
                    p->sdr = -1;
                }
            }
            if (q[i].hdr >= 0 && p->hdr_ok) {
                if (set_hdr(p, q[i].hdr)) {
                    if (p->hdr != (q[i].hdr != 0)) color_changed(p, GetTickCount64());
                    p->hdr = q[i].hdr != 0; p->sdr = -1;
                    EnterCriticalSection(&W.cs); rescan = 1; LeaveCriticalSection(&W.cs); // HDR changes which controls work
                    SetEvent(W.wake);
                }
            }
            if (q[i].scale > 0 && !p->off && scale_write(p, q[i].scale)) p->scale = q[i].scale;
            Layout before;
            if ((q[i].hz > 0 || q[i].res > 0 || q[i].rot >= 0 || q[i].primary > 0 || q[i].on >= 0) && layout_read(&before)) {
                int ok = q[i].on == 0 ? set_off(p) : q[i].on == 1 ? p->off && topology(SDC_TOPOLOGY_EXTEND)
                    : q[i].primary > 0 ? set_main(p) : !p->off && set_mode(p->gdi, q[i].res, q[i].hz, q[i].rot);
                if (ok) changed_layout(&before);
            }
            if (q[i].move && !p->off) {             // no question afterwards: the picture stays where it is
                EnterCriticalSection(&W.cs); int asking = revert.on; LeaveCriticalSection(&W.cs);
                set_place(p, d, n, q[i].x, q[i].y, !asking);
                EnterCriticalSection(&W.cs); rescan = 1; LeaveCriticalSection(&W.cs);
            }
            if (q[i].picture) pic_apply(p, 0);
        }
        if (mirror >= 0) { Layout before; if (layout_read(&before) && topology(mirror ? SDC_TOPOLOGY_CLONE : SDC_TOPOLOGY_EXTEND)) changed_layout(&before); }
        if (qn) publish(d, n);
        // An unconfirmed change goes back by itself, in case the picture is gone.
        EnterCriticalSection(&W.cs);
        int on = revert.on, back = on && (keep == 0 || GetTickCount64() >= revert.at), save = on && keep == 1;
        if (back || save) { revert.on = 0; rescan = 1; }
        if (back) {                                 // show the old layout at once; Windows takes seconds to switch
            for (int i = 0; i < N0; i++) { Disp *o = find(S, N, S0[i].id); if (o) { S0[i].bright = o->bright; S0[i].contrast = o->contrast; S0[i].sdr = o->sdr; } }
            memcpy(S, S0, sizeof S); N = N0;
        }
        int waiting = revert.on, again = rescan;
        LeaveCriticalSection(&W.cs);
        if (back) layout_write(&undo, 0);
        else if (save) { Layout l; if (layout_read(&l)) layout_write(&l, SDC_SAVE_TO_DATABASE); }
        if (back || save || again) { Sleep(300); continue; } // let the screens settle before reading them
        // A monitor can acknowledge a write while keeping a preset locked. Check once
        // after the drag settles, off the UI thread. Also pick up changes made in Settings.
        int verify = 0, hdr = 0, background = 0;
        for (int i = 0; i < n; i++) {
            verify |= d[i].verify_bright || d[i].verify_contrast;
            background |= d[i].has_phys && !d[i].off && d[i].bmax > 0;
            hdr |= d[i].hdr && d[i].sdr >= 0;
        }
        DWORD delay = display_delay(waiting, verify, visible, hdr, GetTickCount64() - (visible ? full : last));
        if (!visible && !background && !verify && !waiting) delay = INFINITE;
        if (!waiting && !verify) delay = probe_delay(d, n, GetTickCount64(), delay);
        if (WaitForSingleObject(W.wake, delay) == WAIT_TIMEOUT) {
            if (waiting || g_stop) continue;
            int updated = 0;
            for (int i = 0; i < n; i++) {
                if (d[i].verify_bright) {
                    int max, value = vcp_read(&d[i], 0x10, &max);
                    check_backlight(&d[i], value, max);
                    updated = 1;
                }
                if (d[i].verify_contrast) {
                    int max, value = vcp_read(&d[i], 0x12, &max);
                    check_contrast(&d[i], value, max);
                    updated = 1;
                }
                if ((main_watch || panel_watch) && d[i].hdr && d[i].sdr >= 0) {
                    int value = sdr_read(&d[i]);
                    if (value >= 0 && value != d[i].sdr) { d[i].sdr = value; updated = 1; }
                }
            }
            if (updated) publish(d, n);
        }
    }
    for (int i = 0; i < n; i++) {
        pic_apply(&d[i], 1);
        if (d[i].has_phys) DestroyPhysicalMonitor(d[i].phys);
    }
    if (revert.on) layout_write(&undo, 0);          // quitting is not a confirmation
    return 0;
}
void display_stop(void) { SetEvent(W.wake); if (thread) WaitForSingleObject(thread, 2500); }

void display_start(void) {
    InitializeCriticalSection(&W.cs);
    W.wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    thread = CreateThread(NULL, 0, run, NULL, 0, NULL);
}
void display_refresh(void) { EnterCriticalSection(&W.cs); rescan = 1; LeaveCriticalSection(&W.cs); SetEvent(W.wake); }

int display_count(void) { EnterCriticalSection(&W.cs); int n = N; LeaveCriticalSection(&W.cs); return n; }
uint32_t display_primary(void) {
    uint32_t id = 0;
    EnterCriticalSection(&W.cs);
    for (int i = 0; i < N; i++) if (!S[i].off && (!id || S[i].primary)) id = S[i].id;
    LeaveCriticalSection(&W.cs);
    return id;
}
uint32_t display_id(int ix) { EnterCriticalSection(&W.cs); uint32_t v = ix >= 0 && ix < N ? S[ix].id : 0; LeaveCriticalSection(&W.cs); return v; }
int display_get(uint32_t id, int f) {
    int v = -1;
    EnterCriticalSection(&W.cs);
    Disp *d = find(S, N, id); ULONGLONG now = GetTickCount64();
    if (!id) v = f == D_REVERT ? revert.on ? revert.at > now ? (int)((revert.at - now + 999) / 1000) : 1 : 0 : f == D_MIRROR ? mirrored : -1;
    if (d) switch (f) {
        case D_W: v = d->w; break; case D_H: v = d->h; break; case D_HZ: v = d->hz; break;
        case D_PRIMARY: v = d->primary; break; case D_BRIGHT: v = d->bright; break; case D_CONTRAST: v = d->contrast; break; case D_SDR: v = d->sdr; break; case D_LEVEL: v = level_read(d); break; case D_LIT: v = level_read(d) > 0; break;
        case D_HDR_OK: v = d->hdr_ok; break; case D_HDR: v = d->hdr; break; case D_HZ_N: v = d->hz_n; break;
        case D_RES: v = d->w << 16 | d->h; break; case D_RES_N: v = d->res_n; break; case D_ROT: v = d->rot; break; case D_ON: v = !d->off; break; case D_X: v = d->x; break; case D_Y: v = d->y; break;
        case D_SCALE: v = d->scale; break; case D_SCALE_N: v = d->scale_n; break;
        case D_INPUT: v = d->input; break; case D_INPUT_N: v = d->input_n; break;
        case D_VOL: v = d->vol; break; case D_MUTE: v = d->mute; break;
        case D_CURVE: v = curve_of(id); break;
        case D_BRIGHT_MODE: v = brightness_mode(id); break;
        case D_TRAY_LEVEL: v = read_level(d, f); break;
        case D_TRAY_LIT: v = read_level(d, D_TRAY_LEVEL) > 0; break;
        case D_CONTRAST_UNCONFIRMED: v = d->contrast_unconfirmed; break;
        case D_DDC_UNCONFIRMED: v = d->ddc_unconfirmed; break;
        case D_WARM: case D_GAMMA: case D_SOFT: case D_RATIO: { const Pic *p = pic_of(id); v = !p ? -1 : f == D_WARM ? p->warm : f == D_GAMMA ? p->gamma : f == D_SOFT ? p->soft : p->ratio; break; }
        default:
            if (f >= D_HZ_AT && f < D_HZ_AT + d->hz_n) v = d->hz_at[f - D_HZ_AT];
            else if (f >= D_RES_AT && f < D_RES_AT + d->res_n) v = d->res[f - D_RES_AT];
            else if (f >= D_SCALE_AT && f < D_SCALE_AT + d->scale_n) v = d->scale_at[f - D_SCALE_AT];
            else if (f >= D_INPUT_AT && f < D_INPUT_AT + d->input_n) v = d->input_at[f - D_INPUT_AT];
    }
    LeaveCriticalSection(&W.cs);
    return v;
}
// Entering direct backlight control must not leave a previous dimmer in front of it.
// Keep the current hardware value when switching modes, even on coarse VCP scales.
static void clear_dimmer(const Disp *d, Level *l) {
    if (!l || l->dim == 100) return;
    l->base = -2;
    l->dim = 100;
    dim_set(d->id, d->gdi, 100);
    tray_level_changed();
}
static void want(uint32_t id, int f, int v) { // W.cs held
    if (!id) { if (f == D_KEEP) want_keep = v != 0; else if (f == D_MIRROR) want_mirror = v != 0; return; }
    Disp *d = find(S, N, id); if (!d) return;
    int p = v < 0 ? 0 : v > 100 ? 100 : v;
    if (f == D_SDR && (!d->hdr || d->sdr < 0 || d->sdr == p)) return;
    if (f == D_BRIGHT_MODE) {
        Pic *c = pic_of(id);
        if (!c || v < BR_HYBRID || v > BR_SOFTWARE || c->mode == v) return;
        wchar_t key[32]; swprintf_s(key, 32, L"brightness_mode_%u", id);
        c->mode = v; cfg_set_int(key, v);
        if (v == BR_NATIVE && d->bright >= 0) clear_dimmer(d, level_of(id));
        tray_level_changed();
        return;
    }
    int minimum = (f == D_LEVEL || f == D_TRAY_LEVEL || f == D_BRIGHT) && !display_allow_zero();
    if (p < minimum) p = minimum;
    if (f == D_CURVE && !d->off) {
        Pic *c = pic_of(id); if (!c || c->curve == p) return;
        int level = level_read(d);
        wchar_t key[32]; swprintf_s(key, 32, L"curve_%u", id);
        c->curve = p; cfg_set_int(key, p);
        Level *l = level_of(id);
        if (l) l->base = -2;
        if (c->mode == BR_HYBRID) want(id, D_LEVEL, level);
        return;
    }
    // Software dimming is complete once the tray has the new opacity.
    // Allocate a worker request only for a real change to the backlight.
    if (f == D_LEVEL || f == D_TRAY_LEVEL) {
        Level *l = level_of(id); int mode = control_mode(d, f);
        if (!l) { if (LN >= MAX_D) return; l = &L[LN++]; l->id = id; l->dim = 100; }
        if (mode == BR_SOFTWARE) {
            l->base = -2; // invalidate the round-trip cache for Hybrid
            l->dim = p;
            dim_set(id, d->gdi, p);
            tray_level_changed();
            return;
        }
        if (mode == BR_NATIVE) {
            clear_dimmer(d, l);
        } else {
            int b = base_of(d);
            l->level = p; p = calibrated(p, curve_of(id));
            l->dim = b < 0 ? p : p < SPLIT ? p * 100 / SPLIT : 100;
            l->base = b < 0 ? -1 : p < SPLIT ? 0 : ((p - SPLIT) * 100 + (100 - SPLIT) / 2) / (100 - SPLIT);
            if (b >= 0 && l->base < minimum) l->base = minimum;
            dim_set(id, d->gdi, l->dim);
            tray_level_changed();
            if (b < 0) return;
            p = l->base;
        }
        f = D_BRIGHT;
    }
    if (f == D_BRIGHT && (d->bright < 0 || (p == d->bright && !d->ddc_unconfirmed))) return;
    if (f == D_CONTRAST && (d->contrast < 0 || (p == d->contrast && !d->contrast_unconfirmed))) return;
    Want *q = NULL;
    for (int i = 0; i < QN; i++) if (Q[i].id == id) q = &Q[i];
    if (!q) { if (QN >= MAX_D) return; q = &Q[QN++]; *q = (Want){ id, -1, -1, -1, -1, 0, 0, -1, 0, 0, -1, 0, 0, 0, -1, -1, -1, 0 }; }
    if (f == D_BRIGHT && d->bright >= 0) d->bright = q->bright = p;
    else if (f == D_CONTRAST && d->contrast >= 0) d->contrast = q->contrast = p;
    else if (f == D_SDR) d->sdr = q->sdr = p;
    else if (f == D_INPUT && d->input >= 0 && v > 0) d->input = q->input = v;
    else if (f == D_VOL && d->vol >= 0) { d->vol = q->vol = p; if (p > 0 && d->mute == 1) d->mute = 0; }
    else if (f == D_MUTE && d->vol >= 0) d->mute = q->mute = v != 0;
    else if (f == D_HDR) q->hdr = v != 0;
    else if (f == D_HZ) q->hz = v;
    else if (f == D_RES) q->res = v;
    else if (f == D_ROT) q->rot = v & 3;
    else if (f == D_SCALE) q->scale = v;
    else if (f == D_PRIMARY) q->primary = v != 0;
    else if (f == D_ON) q->on = v != 0;
    else if (f == D_X) q->x = v;
    else if (f == D_Y) { q->y = v; q->move = 1; }
    else if (f == D_WARM || f == D_GAMMA || f == D_SOFT || f == D_RATIO) {
        Pic *c = pic_of(id); wchar_t k[32]; if (!c) return;
        if (f != D_RATIO) q->picture = 1;
        if (f == D_WARM) c->warm = p; else if (f == D_GAMMA) c->gamma = p; else if (f == D_SOFT) c->soft = p; else c->ratio = p;
        swprintf_s(k, 32, f == D_WARM ? L"warm_%u" : f == D_GAMMA ? L"gamma_%u" : f == D_SOFT ? L"soft_%u" : L"ratio_%u", id); cfg_set_int(k, p);
    }
}
// Release the snapshot before signalling. Pure overlay changes have no work
// on the hardware thread and must not restart its readback timeout.
static void finish_request(void) {
    int work = QN || want_keep >= 0 || want_mirror >= 0;
    LeaveCriticalSection(&W.cs);
    ui_dirty();
    if (work) SetEvent(W.wake);
}
void display_set_allow_zero(int allow) {
    EnterCriticalSection(&W.cs);
    cfg_set_int(L"allow_zero", allow != 0);
    if (!allow) {
        // A disconnected display may still have a blackout overlay waiting for its return.
        for (int i = 0; i < LN; i++) if (!L[i].dim) {
            Disp *d = find(S, N, L[i].id);
            if (!d || d->off || level_read(d) > 0) {
                // A tray override can black out the desktop while Native still reads nonzero.
                L[i].base = -2;
                L[i].dim = 1;
                dim_set(L[i].id, d && !d->off ? d->gdi : L"", 1);
                tray_level_changed();
            }
        }
        for (int i = 0; i < N; i++) if (!S[i].off) {
            if (!level_read(&S[i])) want(S[i].id, D_LEVEL, 1);
            if (S[i].bright == 0) want(S[i].id, D_BRIGHT, 1);
        }
    }
    finish_request();
}
static void light(uint32_t id, int field, int on) {            // W.cs held
    Disp *d = find(S, N, id); int now = d ? read_level(d, field) : 0; Level *l = level_of(id);
    if (!d || d->off || (!on && !display_allow_zero()) || on == (now > 0)) return;
    int mode = control_mode(d, field);
    want(id, field, !on ? 0 : l && l->was[mode] > 0 ? l->was[mode] : 100);
    if (!on && (l = level_of(id))) l->was[mode] = now;
}
void display_set(uint32_t id, int f, int v) {
    EnterCriticalSection(&W.cs);
    int all = cfg_int(L"sync", 0);
    if (f == D_LIT || f == D_TRAY_LIT) {
        int field = f == D_LIT ? D_LEVEL : D_TRAY_LEVEL;
        if (!all) light(id, field, v); else for (int i = 0; i < N; i++) light(S[i].id, field, v);
    }
    else if ((f == D_LEVEL || f == D_TRAY_LEVEL) && all) {
        int r0 = ratio_pct(id);
        for (int i = 0; i < N; i++) if (!S[i].off) {
            int tv = S[i].id == id ? v : (v * ratio_pct(S[i].id) + r0 / 2) / r0;
            want(S[i].id, f, tv);
        }
    }
    else want(id, f, v);
    finish_request();
}
void display_set_one(uint32_t id, int f, int v) { EnterCriticalSection(&W.cs); want(id, f, v); finish_request(); } // whatever "same brightness everywhere" says
void display_brightness(int value, int relative) {
    EnterCriticalSection(&W.cs);
    int all = cfg_int(L"sync", 0);
    for (int i = 0; i < N; i++) if (!S[i].off) {
        int delta = value;
        if (relative && all) {
            int r = ratio_pct(S[i].id);
            delta = value >= 0 ? (value * r + 50) / 100 : -((-value * r + 50) / 100);
            if (!delta && value) delta = value > 0 ? 1 : -1;
        }
        want(S[i].id, D_TRAY_LEVEL, relative ? read_level(&S[i], D_TRAY_LEVEL) + delta : value);
    }
    finish_request();
}
// Names are presentation only. HDMI matching and hardware quirks use the model.
void display_model(uint32_t id, wchar_t name[80]) {
    EnterCriticalSection(&W.cs);
    Disp *d = find(S, N, id);
    wcscpy_s(name, 80, d ? d->name : L"");
    LeaveCriticalSection(&W.cs);
}
static struct { uint32_t id; wchar_t name[32]; } aliases[MAX_D];
static SRWLOCK names_lock = SRWLOCK_INIT;
static wchar_t *alias_for(uint32_t id) {            // names_lock held
    static int next;
    for (int i = 0; i < MAX_D; i++) if (aliases[i].id == id) return aliases[i].name;
    wchar_t key[16], hex[128];
    swprintf_s(key, _countof(key), L"%u", id);
    cfg_text_in(L"display_names", key, hex, _countof(hex));
    int at = next++ % MAX_D, n = 0;
    aliases[at].id = id;
    unsigned c;
    for (wchar_t *p = hex; n < 31 && wcslen(p) >= 4 && swscanf_s(p, L"%4x", &c) == 1 && c >= 32; p += 4)
        aliases[at].name[n++] = (wchar_t)c;
    aliases[at].name[n] = 0;
    return aliases[at].name;
}
int display_rename(uint32_t id, const uint8_t *s, size_t n) {
    if (!id || n > 31 * 3 || display_get(id, D_ON) < 0) return 0;
    wchar_t name[32] = {0}, key[16], hex[128] = {0};
    int len = n ? MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)s, (int)n, name, 31) : 0;
    if (n && !len) return 0;
    for (int i = 0; i < len; i++) {
        if (name[i] < 32) return 0;
        swprintf_s(hex + 4 * i, 5, L"%04x", name[i]);
    }
    swprintf_s(key, _countof(key), L"%u", id);
    AcquireSRWLockExclusive(&names_lock);
    cfg_set_text_in(L"display_names", key, len ? hex : NULL);
    wcscpy_s(alias_for(id), 32, name);
    ReleaseSRWLockExclusive(&names_lock);
    tray_prefs_changed();
    return 1;
}
int display_text(uint32_t id, uint8_t *out, size_t cap) {
    wchar_t b[80];
    display_model(id, b);
    if (!*b) return 0;
    AcquireSRWLockExclusive(&names_lock);
    const wchar_t *alias = alias_for(id);
    if (*alias) wcscpy_s(b, _countof(b), alias);
    ReleaseSRWLockExclusive(&names_lock);
    return ash_utf8(b, out, cap);
}
