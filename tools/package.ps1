# Builds the app and its plugins and puts the files of a release into dist\. Close AshlarDisplay first: a running app locks its files.
# With -Tag, checks that the tag, package.blood and CHANGELOG.md agree, and writes the release notes.
param([string]$Tag = '')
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
Run 'The LG TV plugin' { cmd /c 'plugins\lgtv\build.cmd' }
Run 'The RAM lights plugin' { cmd /c 'plugins\ram\build.cmd' }
Run 'The app' { blood build ashlardisplay.main -o ashlardisplay.exe }
./tools/set-icon.ps1 -Exe ashlardisplay.exe -Ico native\app.ico

if (Test-Path dist) { Remove-Item dist -Recurse -Force }
New-Item -ItemType Directory dist | Out-Null
$dist = "$PWD\dist"
$utf8 = New-Object Text.UTF8Encoding $false
# The program is one file. GitHub Releases get a versioned name; ashlardisplay.exe stays for the updater in 0.4.0 and earlier, and for Scoop until its manifest moves.
Copy-Item ashlardisplay.exe (Join-Path $dist "AshlarDisplay-$version-win-x64.exe")
Copy-Item ashlardisplay.exe (Join-Path $dist 'ashlardisplay.exe')
foreach ($p in 'LG TV', 'RAM lights') { Copy-Item "plugins\$p.dll" "$dist\$($p.Replace(' ', '.')).dll" }
# The Blood runtime and toolkit are part of the program, so their notices are published beside it.
$blood = Split-Path (Split-Path (Get-Command blood).Source)
$all = "$PWD\LICENSE", "$blood\LICENSE", "$blood\THIRD-PARTY-NOTICES.md", "$blood\UNICODE-LICENSE.txt" | ForEach-Object { [IO.File]::ReadAllText($_).Trim() }
[IO.File]::WriteAllText("$dist\LICENSES.txt", "AshlarDisplay`n`n" + ($all -join "`n`n$('=' * 72)`n`n") + "`n", $utf8)
# The app shows these when it finds this version.
Copy-Item CHANGELOG.md $dist
foreach ($l in 'zh-Hant', 'zh-Hans') { Copy-Item "docs\changelog\$l.md" "$dist\CHANGELOG.$l.md" }
$sums = Get-ChildItem $dist -File | Sort-Object Name | ForEach-Object { "$((Get-FileHash $_.FullName -Algorithm SHA256).Hash.ToLower())  $($_.Name)" }
[IO.File]::WriteAllText("$dist\SHA256SUMS.txt", ($sums -join "`n") + "`n", $utf8)
if ($notes) { [IO.File]::WriteAllText("$dist\notes.md", "$notes`n", $utf8) }
$sums
