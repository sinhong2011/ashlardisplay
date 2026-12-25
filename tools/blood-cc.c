// Blood passes -fno-gnu-inline-asm. Clang's ARM64 intrin.h uses GNU inline asm for __nop,
// so an ARM64 C compile needs that flag turned back on. ASHLAR_REAL_CLANG is the real clang.exe.
// LLVM IR compiles end with "-- file.ll", and a link treats a trailing flag as a file name.
#include <windows.h>
#include <stdio.h>

int wmain(void) {
    wchar_t real[MAX_PATH], cmd[32768], args[32768];
    DWORD n = GetEnvironmentVariableW(L"ASHLAR_REAL_CLANG", real, MAX_PATH);
    if (!n || n >= MAX_PATH) { fputws(L"ASHLAR_REAL_CLANG is not set.\n", stderr); return 1; }
    const wchar_t *cl = GetCommandLineW(), *rest = cl;
    if (*rest == L'"') { rest++; while (*rest && *rest != L'"') rest++; if (*rest == L'"') rest++; }
    else while (*rest && *rest != L' ' && *rest != L'\t') rest++;
    if (wcscpy_s(args, 32768, rest)) { fputws(L"The clang command line is too long.\n", stderr); return 1; }
    int compiling = wcsstr(args, L" -c ") || wcsstr(args, L"\t-c ");
    wchar_t *split = compiling ? wcsstr(args, L" -- ") : NULL;
    int wrote;
    if (split) {
        *split = 0;
        wrote = _snwprintf_s(cmd, 32768, _TRUNCATE, L"\"%s\"%s -fgnu-inline-asm -- %s", real, args, split + 4);
    } else if (compiling) {
        wrote = _snwprintf_s(cmd, 32768, _TRUNCATE, L"\"%s\"%s -fgnu-inline-asm", real, args);
    } else {
        wrote = _snwprintf_s(cmd, 32768, _TRUNCATE, L"\"%s\"%s", real, args);
    }
    if (wrote < 0) { fputws(L"The clang command line is too long.\n", stderr); return 1; }
    STARTUPINFOW si = { .cb = sizeof si }; PROCESS_INFORMATION pi;
    if (!CreateProcessW(real, cmd, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
        fwprintf(stderr, L"Could not start %s (%lu).\n", real, GetLastError()); return 1;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1; GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread); return (int)code;
}
