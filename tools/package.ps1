# Builds the app and its plugins and packs them into dist\. Close AshlarDisplay first: a running app locks its files.
# With -Tag, checks that the tag, package.blood and CHANGELOG.md agree, and writes the release notes.
param([string]$Tag = '')
$ErrorActionPreference = 'Stop'
Set-Location (Split-Path $PSScriptRoot)

$version = [regex]::Match((Get-Content package.blood -Raw), '(?m)^\s*version:\s*"([^"]+)"').Groups[1].Value
if (-not $version) { throw 'package.blood has no version.' }
$label = $version
$notes = $null
if ($Tag) {
    if ($Tag -notmatch '^v(\d+\.\d+\.\d+)(-rc\.\d+)?$') { throw "The tag $Tag is not like v1.2.3 or v1.2.3-rc.1." }
    if ($Matches[1] -ne $version) { throw "The tag $Tag does not match version $version in package.blood." }
    $label = $Tag.Substring(1)
    $log = [IO.File]::ReadAllText("$PWD\CHANGELOG.md") -replace "`r`n", "`n"
    $notes = [regex]::Match($log, "(?ms)^## $([regex]::Escape($version))\b[^\n]*\n(.*?)(?=^## |\z)").Groups[1].Value.Trim()
    if (-not $notes) { throw "CHANGELOG.md has no section for $version." }
}

function Run([string]$what, [scriptblock]$do) {
    & $do
    if ($LASTEXITCODE -ne 0) { throw "$what failed ($LASTEXITCODE)." }
}
Run 'The LG TV plugin' { cmd /c 'plugins\lgtv\build.cmd' }
Run 'The RAM lights plugin' { cmd /c 'plugins\ram\build.cmd' }
Run 'The app' { blood build ashlardisplay.main -o ashlardisplay.exe }

if (Test-Path dist) { Remove-Item dist -Recurse -Force }
$name = "AshlarDisplay-$label-windows-x64"
$out = "dist\$name"
New-Item -ItemType Directory "$out\plugins", "$out\licenses" -Force | Out-Null
Copy-Item ashlardisplay.exe, LICENSE, CHANGELOG.md $out
# The pictures stay on GitHub, so the packed README goes without them.
$readme = [IO.File]::ReadAllLines("$PWD\README.md") | Where-Object { $_ -notmatch 'docs/media/.*(png|gif)' }
[IO.File]::WriteAllLines("$PWD\$out\README.md", [string[]]$readme)
Copy-Item 'plugins\LG TV.dll', 'plugins\RAM lights.dll' "$out\plugins"
# The Blood runtime and toolkit are part of the program, so their notices travel with it.
$blood = Split-Path (Split-Path (Get-Command blood).Source)
foreach ($f in 'LICENSE', 'THIRD-PARTY-NOTICES.md', 'UNICODE-LICENSE.txt') { Copy-Item "$blood\$f" "$out\licenses\blood-$f" }

Compress-Archive $out "dist\$name.zip"
Remove-Item $out -Recurse -Force
$utf8 = New-Object Text.UTF8Encoding $false
$hash = (Get-FileHash "dist\$name.zip" -Algorithm SHA256).Hash.ToLower()
[IO.File]::WriteAllText("$PWD\dist\SHA256SUMS.txt", "$hash  $name.zip`n", $utf8)
if ($notes) { [IO.File]::WriteAllText("$PWD\dist\notes.md", "$notes`n", $utf8) }
"$hash  $name.zip"
