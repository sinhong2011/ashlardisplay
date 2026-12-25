# Prepares a GitHub Windows runner: a pinned, checked Blood compiler, and the MSVC paths Clang needs.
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

$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual Studio C++ tools were not found.' }
$vars = cmd /c "`"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul && set"
foreach ($name in 'INCLUDE', 'LIB') {
    $line = $vars | Where-Object { $_ -like "$name=*" } | Select-Object -First 1
    if (-not $line) { throw "$name was not set by Visual Studio." }
    $line | Out-File $env:GITHUB_ENV -Append -Encoding utf8
}
