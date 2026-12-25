@echo off
rem Builds "plugins\RAM lights.dll". Needs the same Clang setup as the app.
cd /d "%~dp0"
clang -shared -fuse-ld=lld -std=c23 -O2 -Wall -DWIN32_LEAN_AND_MEAN -DNOMINMAX -DUNICODE -D_UNICODE -D_CRT_SECURE_NO_WARNINGS -I..\..\native ram.c -o "..\RAM lights.dll" -Wl,/noimplib -lws2_32
