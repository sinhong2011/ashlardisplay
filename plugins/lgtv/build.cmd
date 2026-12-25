@echo off
rem Builds "plugins\LG TV.dll". Needs the same Clang setup as the app.
cd /d "%~dp0"
clang -shared -fuse-ld=lld -std=c23 -O2 -Wall -DWIN32_LEAN_AND_MEAN -DNOMINMAX -DUNICODE -D_UNICODE -D_CRT_SECURE_NO_WARNINGS -I..\..\native lgtv.c -o "..\LG TV.dll" -Wl,/noimplib -lwinhttp -lws2_32 -liphlpapi -lcrypt32
