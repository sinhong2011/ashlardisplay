# From a VS developer shell with Clang, build the interactive Explorer test.
$ErrorActionPreference = 'Stop'
Push-Location (Split-Path $PSScriptRoot -Parent)
try {
    $out = '.blood/wheel-check'
    New-Item -ItemType Directory -Force -Path $out | Out-Null
    $exe = Join-Path $out 'AshlarDisplay-wheel-check.exe'
    # The test includes tray.c so that the icon and hook use the actual handlers.
    $sources = (Get-ChildItem native/*.c | Where-Object Name -ne 'tray.c').FullName
    clang -std=c23 -DWIN32_LEAN_AND_MEAN -DNOMINMAX -DUNICODE -D_UNICODE -DCOBJMACROS `
        -D_CRT_SECURE_NO_WARNINGS -Inative tools/test-tray-wheel.c @sources -o $exe `
        -luser32 -lgdi32 -lshell32 -lole32 -ldxva2 -lws2_32 -ladvapi32 -lgdiplus `
        -ldwmapi -ld2d1 -lruntimeobject -lshlwapi -lversion -lmmdevapi -lavrt -lwinhttp -lbcrypt
    if ($LASTEXITCODE) { throw "Clang exited with $LASTEXITCODE" }
    ./tools/set-icon.ps1 -Exe $exe -Ico native/app.ico
    (Resolve-Path $exe).Path
} finally {
    Pop-Location
}
