# Prepares a GitHub Windows runner: a pinned, checked Blood compiler, and the MSVC paths Clang needs.
# -Arch arm64 keeps the x64 compiler and points INCLUDE and LIB at the ARM64 libraries.
param([ValidateSet('x64', 'arm64')][string]$Arch = 'x64')
$ErrorActionPreference = 'Stop'
$version = '0.0.22'
$sha256 = '52292dd17861f8f33edab7b8f395e52487d184c5da01c6e2392d2cb2132cfbff'

$zip = Join-Path $env:RUNNER_TEMP 'blood.zip'
$dir = Join-Path $env:RUNNER_TEMP 'blood'
$ProgressPreference = 'SilentlyContinue'
Invoke-WebRequest -UseBasicParsing "https://github.com/anomalyco/blood/releases/download/v$version/blood-$version-windows-x86_64.zip" -OutFile $zip
if ((Get-FileHash $zip -Algorithm SHA256).Hash -ne $sha256) { throw 'The Blood download does not match its checksum.' }
Expand-Archive $zip $dir -Force
$exe = Get-ChildItem $dir -Recurse -Filter blood.exe | Select-Object -First 1
if (-not $exe) { throw 'blood.exe is missing from the download.' }
$exe.DirectoryName | Out-File $env:GITHUB_PATH -Append -Encoding utf8

function Set-VcVars([string]$installation, [string]$arch) {
    $call = if ($arch -eq 'amd64_arm64') {
        "`"$installation\VC\Auxiliary\Build\vcvarsall.bat`" amd64_arm64"
    } else {
        "`"$installation\VC\Auxiliary\Build\vcvars64.bat`""
    }
    $vars = cmd /c "$call >nul && set"
    foreach ($name in 'INCLUDE', 'LIB', 'PATH') {
        $line = $vars | Where-Object { $_ -like "$name=*" } | Select-Object -First 1
        if (-not $line) { throw "$name was not set by Visual Studio." }
        Set-Item -Path "Env:$name" -Value $line.Substring($name.Length + 1)
    }
}

$need = if ($Arch -eq 'arm64') { 'Microsoft.VisualStudio.Component.VC.Tools.ARM64' } else { 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64' }
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires $need -property installationPath
if (-not $vs) { throw "Visual Studio C++ tools for $Arch were not found." }

# The wrapper is an x64 program, so link it against the x64 libraries.
if ($Arch -eq 'arm64') {
    Set-VcVars $vs 'x64'
    $clang = Get-Command clang.exe -ErrorAction SilentlyContinue
    if (-not $clang) { throw 'clang.exe was not found.' }
    $wrap = Join-Path $env:RUNNER_TEMP 'blood-cc.exe'
    & $clang.Source --target=x86_64-pc-windows-msvc "$PSScriptRoot\blood-cc.c" -fuse-ld=lld -o $wrap
    if ($LASTEXITCODE -ne 0) { throw 'Could not build the ARM64 clang wrapper.' }
    "ASHLAR_REAL_CLANG=$($clang.Source)" | Out-File $env:GITHUB_ENV -Append -Encoding utf8
    "BLOOD_CC=$wrap" | Out-File $env:GITHUB_ENV -Append -Encoding utf8
}

if ($Arch -eq 'arm64') { Set-VcVars $vs 'amd64_arm64' } else { Set-VcVars $vs 'x64' }
foreach ($name in 'INCLUDE', 'LIB') {
    "$name=$([Environment]::GetEnvironmentVariable($name, 'Process'))" | Out-File $env:GITHUB_ENV -Append -Encoding utf8
}
