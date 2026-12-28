@echo off
rem Builds "plugins\LG TV.dll". Needs the same Clang setup as the app.
rem Pass aarch64-pc-windows-msvc to build the ARM64 DLL.
cd /d "%~dp0"
set "TARGET=%~1"
if "%TARGET%"=="" set "TARGET=x86_64-pc-windows-msvc"
clang --target=%TARGET% -shared -fuse-ld=lld -std=c23 -O2 -Wall -DWIN32_LEAN_AND_MEAN -DNOMINMAX -DUNICODE -D_UNICODE -D_CRT_SECURE_NO_WARNINGS -I..\..\native lgtv.c -o "..\LG TV.dll" -Wl,/noimplib -lwebsocket -lsecur32 -lws2_32 -liphlpapi -lcrypt32
