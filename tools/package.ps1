# Builds the app and its plugins and puts the files of a release into dist\ (x64) or dist-arm64\ (ARM64).
# Close AshlarDisplay first: a running app locks its files.
# With -Tag, checks that the tag, package.blood and CHANGELOG.md agree, and writes the release notes.
param(
    [string]$Tag = '',
    [ValidateSet('x64', 'arm64')][string]$Arch = 'x64'
)
$ErrorActionPreference = 'Stop'
Set-Location (Split-Path $PSScriptRoot)

$version = [regex]::Match((Get-Content package.blood -Raw), '(?m)^\s*version:\s*"([^"]+)"').Groups[1].Value
if (-not $version) { throw 'package.blood has no version.' }
# The updater compares this one with the newest release.
if ((Get-Content native\version.h -Raw) -notmatch "L`"$([regex]::Escape($version))`"") { throw "native\version.h does not say $version." }
$notes = $null
if ($Tag) {
    if ($Tag -notmatch '^v(\d+\.\d+\.\d+)(-rc\.\d+)?$') { throw "The tag $Tag is not like v1.2.3 or v1.2.3-rc.1." }
    if ($Matches[1] -ne $version) { throw "The tag $Tag does not match version $version in package.blood." }
    $log = [IO.File]::ReadAllText("$PWD\CHANGELOG.md") -replace "`r`n", "`n"
    $notes = [regex]::Match($log, "(?ms)^## $([regex]::Escape($version))\b[^\n]*\n(.*?)(?=^## |\z)").Groups[1].Value.Trim()
    if (-not $notes) { throw "CHANGELOG.md has no section for $version." }
    foreach ($l in 'zh-Hant', 'zh-Hans') { if (-not (Select-String -Path "docs\changelog\$l.md" -Pattern "^## $([regex]::Escape($version))\b" -Quiet)) { throw "docs\changelog\$l.md has no section for $version." } }
}

function Run([string]$what, [scriptblock]$do) {
    & $do
    if ($LASTEXITCODE -ne 0) { throw "$what failed ($LASTEXITCODE)." }
}
function Assert-Pe([string]$path, [uint16]$want) {
    $bytes = [IO.File]::ReadAllBytes((Resolve-Path $path))
    if ($bytes.Length -lt 64) { throw "$path is not a PE file." }
    $pe = [BitConverter]::ToInt32($bytes, 0x3C)
    if ($pe -lt 0 -or $pe + 6 -gt $bytes.Length) { throw "$path is not a PE file." }
    $machine = [BitConverter]::ToUInt16($bytes, $pe + 4)
    if ($machine -ne $want) { throw ("$path is machine 0x{0:X4}, not 0x{1:X4}." -f $machine, $want) }
}

$triple = if ($Arch -eq 'arm64') { 'aarch64-pc-windows-msvc' } else { 'x86_64-pc-windows-msvc' }
$machine = if ($Arch -eq 'arm64') { [uint16]0xAA64 } else { [uint16]0x8664 }
$built = if ($Arch -eq 'arm64') { 'ashlardisplay-arm64.exe' } else { 'ashlardisplay.exe' }
if ($Arch -eq 'arm64' -and -not ($env:BLOOD_CC -and (Test-Path $env:BLOOD_CC) -and $env:ASHLAR_REAL_CLANG)) {
    $clang = Get-Command clang.exe -ErrorAction SilentlyContinue
    if (-not $clang) { throw 'clang.exe was not found.' }
    $wrap = Join-Path $env:TEMP 'ashlar-blood-cc.exe'
    & $clang.Source --target=x86_64-pc-windows-msvc "$PSScriptRoot\blood-cc.c" -fuse-ld=lld -o $wrap
    if ($LASTEXITCODE -ne 0) { throw 'Could not build the ARM64 clang wrapper.' }
    $env:ASHLAR_REAL_CLANG = $clang.Source
    $env:BLOOD_CC = $wrap
}
if ($Arch -eq 'arm64' -and $env:LIB -notmatch '(?i)[\\/]arm64([\\/]|$)') {
    $vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.ARM64 -property installationPath
    if (-not $vs) { throw 'Visual Studio C++ ARM64 tools were not found.' }
    $vars = cmd /c "`"$vs\VC\Auxiliary\Build\vcvarsall.bat`" amd64_arm64 >nul && set"
    foreach ($name in 'INCLUDE', 'LIB') {
        $line = $vars | Where-Object { $_ -like "$name=*" } | Select-Object -First 1
        if (-not $line) { throw "$name was not set by Visual Studio." }
        Set-Item -Path "Env:$name" -Value $line.Substring($name.Length + 1)
    }
}
Run 'The LG TV plugin' { cmd /c "plugins\lgtv\build.cmd $triple" }
Run 'The RAM lights plugin' { cmd /c "plugins\ram\build.cmd $triple" }
if ($Arch -eq 'arm64') { Run 'The app' { blood build ashlardisplay.main --target $triple -o $built } }
else { Run 'The app' { blood build ashlardisplay.main -o $built } }
./tools/set-icon.ps1 -Exe $built -Ico native\app.ico
Assert-Pe $built $machine
Assert-Pe 'plugins\LG TV.dll' $machine
Assert-Pe 'plugins\RAM lights.dll' $machine

$folder = if ($Arch -eq 'arm64') { 'dist-arm64' } else { 'dist' }
if (Test-Path $folder) { Remove-Item $folder -Recurse -Force }
New-Item -ItemType Directory $folder | Out-Null
$dist = "$PWD\$folder"
$utf8 = New-Object Text.UTF8Encoding $false
if ($Arch -eq 'arm64') {
    # ARM64 plugins sit beside the x64 ones on the same release, so the names differ.
    Copy-Item $built (Join-Path $dist "AshlarDisplay-$version-win-arm64.exe")
    Copy-Item 'plugins\LG TV.dll' "$dist\LG.TV.arm64.dll"
    Copy-Item 'plugins\RAM lights.dll' "$dist\RAM.lights.arm64.dll"
} else {
    # The program is one file. GitHub Releases get a versioned name; ashlardisplay.exe stays for the updater in 0.4.0 and earlier, and for Scoop until its manifest moves.
    Copy-Item $built (Join-Path $dist "AshlarDisplay-$version-win-x64.exe")
    Copy-Item $built (Join-Path $dist 'ashlardisplay.exe')
    foreach ($p in 'LG TV', 'RAM lights') { Copy-Item "plugins\$p.dll" "$dist\$($p.Replace(' ', '.')).dll" }
    # The Blood runtime and toolkit are part of the program, so their notices are published beside it.
    $blood = Split-Path (Split-Path (Get-Command blood).Source)
    $all = "$PWD\LICENSE", "$blood\LICENSE", "$blood\THIRD-PARTY-NOTICES.md", "$blood\UNICODE-LICENSE.txt" | ForEach-Object { [IO.File]::ReadAllText($_).Trim() }
    [IO.File]::WriteAllText("$dist\LICENSES.txt", "AshlarDisplay`n`n" + ($all -join "`n`n$('=' * 72)`n`n") + "`n", $utf8)
    # The app shows these when it finds this version.
    Copy-Item CHANGELOG.md $dist
    foreach ($l in 'zh-Hant', 'zh-Hans') { Copy-Item "docs\changelog\$l.md" "$dist\CHANGELOG.$l.md" }
}
$sums = Get-ChildItem $dist -File | Sort-Object Name | ForEach-Object { "$((Get-FileHash $_.FullName -Algorithm SHA256).Hash.ToLower())  $($_.Name)" }
[IO.File]::WriteAllText("$dist\SHA256SUMS.txt", ($sums -join "`n") + "`n", $utf8)
if ($notes -and $Arch -eq 'x64') { [IO.File]::WriteAllText("$dist\notes.md", "$notes`n", $utf8) }
$sums
