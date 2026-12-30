// The audio thread caches executable icons. Only the window resolves Store artwork.
#ifndef COBJMACROS
#define COBJMACROS
#endif
#include "ash.h"
#include <initguid.h>
#include <objbase.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <appmodel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

DEFINE_GUID(IID_ImageFactory, 0xbcc18b79, 0xba16, 0x442f, 0x80, 0xc4, 0x8a, 0x59, 0xc3, 0x0c, 0x46, 0x3b);
#define N 96
static struct { uint32_t id; DWORD pid; uint8_t *px; } P[N]; static int PN; static SRWLOCK lock = SRWLOCK_INIT; // px is NULL when it has none

// The pixels of a square 32-bit bitmap as straight-alpha RGBA. `mask` serves old icons without alpha.
static uint8_t *pixels(HBITMAP b, HBITMAP mask, int blended) {
    BITMAP m; uint8_t *px, *mk = NULL; int alpha = 0, ok = 0; HDC dc;
    BITMAPINFO bi = { { sizeof bi.bmiHeader, PIC_PX, -PIC_PX, 1, 32 } };
    if (!b || !GetObjectW(b, sizeof m, &m) || m.bmWidth != PIC_PX || m.bmHeight != PIC_PX || !(px = malloc(PIC_BYTES))) return NULL;
    dc = GetDC(NULL); ok = GetDIBits(dc, b, 0, PIC_PX, px, &bi, DIB_RGB_COLORS) == PIC_PX;
    for (int i = 3; i < PIC_BYTES; i += 4) alpha |= px[i];
    if (!alpha && mask && (mk = malloc(PIC_BYTES)) && GetDIBits(dc, mask, 0, PIC_PX, mk, &bi, DIB_RGB_COLORS) != PIC_PX) ok = 0;
    ReleaseDC(NULL, dc); if (!alpha && !mk) ok = 0;
    for (int i = 0; ok && i < PIC_BYTES; i += 4) {
        int a = alpha ? px[i + 3] : mk[i] ? 0 : 255, c[3] = { px[i + 2], px[i + 1], px[i] };
        for (int k = 0; k < 3; k++) { if (blended && a) c[k] = (c[k] * 255 + a / 2) / a; px[i + k] = (uint8_t)(c[k] > 255 ? 255 : c[k]); }
        px[i + 3] = (uint8_t)a;
    }
    free(mk); if (!ok) { free(px); return NULL; }
    return px;
}
static uint8_t *of_file(const wchar_t *path) {      // the icon inside the program itself
    HICON h = NULL; ICONINFO ii; uint8_t *px = NULL; UINT n = PrivateExtractIconsW(path, 0, PIC_PX, PIC_PX, &h, NULL, 1, 0);
    if (!n || n == (UINT)-1 || !h) return NULL;
    if (GetIconInfo(h, &ii)) { px = pixels(ii.hbmColor, ii.hbmMask, 0); if (ii.hbmColor) DeleteObject(ii.hbmColor); if (ii.hbmMask) DeleteObject(ii.hbmMask); }
    DestroyIcon(h); return px;
}
static uint8_t *of_package(HANDLE p) {              // a Store app keeps its logo in its package
    wchar_t id[200], name[260]; UINT32 n = 200; IShellItemImageFactory *f = NULL; HBITMAP b = NULL; uint8_t *px = NULL; SIZE size = { PIC_PX, PIC_PX };
    if (GetApplicationUserModelId(p, &n, id) != ERROR_SUCCESS) return NULL;
    swprintf_s(name, 260, L"shell:AppsFolder\\%s", id);
    if (FAILED(SHCreateItemFromParsingName(name, NULL, &IID_ImageFactory, (void **)&f))) return NULL;
    if (SUCCEEDED(IShellItemImageFactory_GetImage(f, size, SIIGBF_ICONONLY, &b))) { px = pixels(b, NULL, 1); DeleteObject(b); }
    IShellItemImageFactory_Release(f); return px;
}
void pic_want(uint32_t id, DWORD pid) {             // audio thread only, so reading P needs no lock here
    for (int i = 0; i < PN; i++) if (P[i].id == id) {
        if (pid && P[i].pid != pid) {
            AcquireSRWLockExclusive(&lock); P[i].pid = pid; ReleaseSRWLockExclusive(&lock);
        }
        return;
    }
    if (PN == N || !pid) return;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid); if (!p) return;
    // Shell's AppsFolder image provider loads a large dependency graph. Only
    // the window process asks for packaged artwork. Keep the file icon here.
    wchar_t path[MAX_PATH]; DWORD n = MAX_PATH;
    uint8_t *px = QueryFullProcessImageNameW(p, 0, path, &n) ? of_file(path) : NULL;
    CloseHandle(p);
    AcquireSRWLockExclusive(&lock); P[PN].id = id; P[PN].pid = pid; P[PN++].px = px; ReleaseSRWLockExclusive(&lock);
}
DWORD pic_pid(uint32_t id) {
    DWORD pid = 0;
    AcquireSRWLockShared(&lock);
    for (int i = 0; i < PN; i++) if (P[i].id == id) { pid = P[i].pid; break; }
    ReleaseSRWLockShared(&lock);
    return pid;
}
int pic_package(DWORD pid, uint8_t *out, size_t cap) {
    if (!pid || cap < PIC_BYTES) return 0;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return 0;
    uint8_t *px = of_package(p);
    CloseHandle(p);
    if (!px) return 0;
    memcpy(out, px, PIC_BYTES); free(px);
    return 1;
}
// Copies PIC_PX squared RGBA pixels. 1 when copied, 0 when the app has no icon, -1 when not looked up yet.
int pic_get(uint32_t id, uint8_t *out, size_t cap) {
    int r = -1; AcquireSRWLockShared(&lock);
    for (int i = 0; i < PN && r < 0; i++) if (P[i].id == id) { r = P[i].px && cap >= PIC_BYTES; if (r) memcpy(out, P[i].px, PIC_BYTES); }
    ReleaseSRWLockShared(&lock); return r;
}
