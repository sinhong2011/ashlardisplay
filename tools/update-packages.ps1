# Writes the Scoop and winget manifests for a release.
#   tools\update-packages.ps1 0.4.0
# Reads the x64 program and its SHA-256 from that GitHub Release, or from -Sums.
# An ARM64 program in the same sums is added to both manifests when it is present.
#   tools\update-packages.ps1 -SelfTest
param(
    [Parameter(Position = 0)][string]$Version = '',
    [string]$Sums = '',
    [object]$Date = '',
    [string]$Directory = '',
    [switch]$SelfTest
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot

# PowerShell 7 turns a JSON ISO timestamp into [datetime], which has no Substring.
function Get-ReleaseDate($Value) {
    if ($null -eq $Value -or "$Value" -eq '') { throw 'The publish date is missing.' }
    if ($Value -is [datetime]) { return $Value.ToUniversalTime().ToString('yyyy-MM-dd') }
    $text = ([string]$Value).Trim()
    if ($text -match '^(\d{4}-\d{2}-\d{2})') { return $Matches[1] }
    $parsed = [datetime]::MinValue
    $styles = [Globalization.DateTimeStyles]::RoundtripKind
    if ([datetime]::TryParse($text, [cultureinfo]::InvariantCulture, $styles, [ref]$parsed)) {
        return $parsed.ToUniversalTime().ToString('yyyy-MM-dd')
    }
    throw "The date $text is not yyyy-MM-dd."
}
function Get-SumHash([string]$Path, [string]$Name) {
    $pat = [regex]::Escape($Name)
    $line = Get-Content $Path | Where-Object { $_ -match "$pat$" } | Select-Object -First 1
    if ($line -match "^([0-9a-f]{64})\s+$pat$") { return $Matches[1] }
    return $null
}

if ($SelfTest) {
    $tmp = Join-Path ([IO.Path]::GetTempPath()) 'ashlardisplay-packages-self-test'
    if (Test-Path $tmp) { Remove-Item $tmp -Recurse -Force }
    New-Item -ItemType Directory (Join-Path $tmp 'packaging\scoop'), (Join-Path $tmp 'packaging\winget') | Out-Null
    Copy-Item (Join-Path $repo 'packaging\scoop\ashlardisplay.json') (Join-Path $tmp 'packaging\scoop\ashlardisplay.json')
    Copy-Item (Join-Path $repo 'packaging\winget\*') (Join-Path $tmp 'packaging\winget')
    $hash = 'aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa'
    $arm = 'bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb'
    $sums = Join-Path $tmp 'SHA256SUMS.txt'
    [IO.File]::WriteAllText($sums, "$hash  AshlarDisplay-1.2.3-win-x64.exe`n")
    $installer = Join-Path $tmp 'packaging\winget\sinhong2011.AshlarDisplay.installer.yaml'
    try {
        foreach ($sample in @(
                '2026-01-02',
                '2026-01-02T15:04:05Z',
                [datetime]::Parse('2026-01-02T15:04:05Z', [cultureinfo]::InvariantCulture, [Globalization.DateTimeStyles]::RoundtripKind),
                ('{"publishedAt":"2026-01-02T15:04:05Z"}' | ConvertFrom-Json).publishedAt
            )) {
            & $PSCommandPath -Version '1.2.3' -Sums $sums -Date $sample -Directory $tmp
            & (Join-Path $PSScriptRoot 'check-packages.ps1') -Version '1.2.3' -Directory $tmp
            $stamped = (Select-String -Path $installer -Pattern '^ReleaseDate:\s*(.+)$').Matches[0].Groups[1].Value.Trim()
            if ($stamped -ne '2026-01-02') { throw "ReleaseDate $stamped is not 2026-01-02." }
        }
        [IO.File]::WriteAllText($sums, "$hash  AshlarDisplay-1.2.3-win-x64.exe`n$arm  AshlarDisplay-1.2.3-win-arm64.exe`n")
        & $PSCommandPath -Version '1.2.3' -Sums $sums -Date '2026-01-02' -Directory $tmp
        & (Join-Path $PSScriptRoot 'check-packages.ps1') -Version '1.2.3' -Directory $tmp
        $scoop = Get-Content (Join-Path $tmp 'packaging\scoop\ashlardisplay.json') -Raw | ConvertFrom-Json
        if ([string]$scoop.architecture.arm64.hash -ne $arm) { throw 'The Scoop manifest did not take the ARM64 hash.' }
        if (-not (Select-String -Path $installer -Pattern 'Architecture: arm64' -Quiet)) { throw 'The winget manifest has no ARM64 installer.' }
    } finally {
        Set-Location $repo
        Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue
    }
    Write-Output 'update-packages.ps1: examples pass'
    return
}
if ($Version -notmatch '^\d+\.\d+\.\d+$') { throw "The version $Version is not like 1.2.3." }
$root = if ($Directory) { $Directory } else { $repo }
Set-Location $root

$tag = "v$Version"
$exeName = "AshlarDisplay-$Version-win-x64.exe"
$armName = "AshlarDisplay-$Version-win-arm64.exe"
if ($Sums) {
    if (-not (Test-Path $Sums)) { throw "$Sums is missing." }
    $hash = Get-SumHash $Sums $exeName
    if (-not $hash) { throw "$Sums has no hash for $exeName." }
    $armHash = Get-SumHash $Sums $armName
    if (-not $Date) { $Date = [DateTime]::UtcNow.ToString('yyyy-MM-dd') }
    else { $Date = Get-ReleaseDate $Date }
} else {
    $tmp = Join-Path ([IO.Path]::GetTempPath()) "ashlardisplay-packages-$Version"
    if (Test-Path $tmp) { Remove-Item $tmp -Recurse -Force }
    New-Item -ItemType Directory $tmp | Out-Null
    gh release download $tag --repo sinhong2011/ashlardisplay --pattern SHA256SUMS.txt --dir $tmp
    if ($LASTEXITCODE -ne 0) { throw "Could not download SHA256SUMS.txt from $tag." }
    $hash = Get-SumHash (Join-Path $tmp 'SHA256SUMS.txt') $exeName
    if (-not $hash) { throw "SHA256SUMS.txt of $tag has no hash for $exeName." }
    $armHash = Get-SumHash (Join-Path $tmp 'SHA256SUMS.txt') $armName
    $published = gh release view $tag --repo sinhong2011/ashlardisplay --json publishedAt --jq .publishedAt
    if ($LASTEXITCODE -ne 0 -or -not $published) { throw "Could not read the publish date of $tag." }
    if (-not $Date) { $Date = Get-ReleaseDate $published }
    Remove-Item $tmp -Recurse -Force
}
$Date = Get-ReleaseDate $Date
if ($Date -notmatch '^\d{4}-\d{2}-\d{2}$') { throw "The date $Date is not yyyy-MM-dd." }
$url = "https://github.com/sinhong2011/ashlardisplay/releases/download/$tag/$exeName"
$scoopUrl = "$url#/ashlardisplay.exe"
$utf8 = New-Object Text.UTF8Encoding $false
$scoopPath = Join-Path $root 'packaging/scoop/ashlardisplay.json'
$winget = Join-Path $root 'packaging/winget'
$localePath = Join-Path $winget 'sinhong2011.AshlarDisplay.locale.en-US.yaml'

$armScoop = ''
$armAuto = ''
$armWinget = ''
if ($armHash) {
    $armUrl = "https://github.com/sinhong2011/ashlardisplay/releases/download/$tag/$armName"
    $armScoop = @"
,
        "arm64": {
            "url": "$armUrl#/ashlardisplay.exe",
            "hash": "$armHash"
        }
"@
    $armAuto = @"
,
            "arm64": {
                "url": "https://github.com/sinhong2011/ashlardisplay/releases/download/v`$version/AshlarDisplay-`$version-win-arm64.exe#/ashlardisplay.exe"
            }
"@
    $armWinget = @"

- Architecture: arm64
  InstallerUrl: $armUrl
  InstallerSha256: $($armHash.ToUpperInvariant())
"@
}

$scoop = @"
{
    "version": "$Version",
    "description": "Your screens and sound, in one place. For Windows.",
    "homepage": "https://github.com/sinhong2011/ashlardisplay",
    "license": "MIT",
    "architecture": {
        "64bit": {
            "url": "$scoopUrl",
            "hash": "$hash"
        }$armScoop
    },
    "bin": "ashlardisplay.exe",
    "shortcuts": [
        [
            "ashlardisplay.exe",
            "AshlarDisplay"
        ]
    ],
    "persist": "plugins",
    "checkver": "github",
    "autoupdate": {
        "architecture": {
            "64bit": {
                "url": "https://github.com/sinhong2011/ashlardisplay/releases/download/v`$version/AshlarDisplay-`$version-win-x64.exe#/ashlardisplay.exe"
            }$armAuto
        }
    }
}
"@
[IO.File]::WriteAllText($scoopPath, $scoop.Replace("`r`n", "`n") + "`n", $utf8)

[IO.File]::WriteAllText((Join-Path $winget 'sinhong2011.AshlarDisplay.yaml'), @"
# yaml-language-server: `$schema=https://aka.ms/winget-manifest.version.1.28.0.schema.json
PackageIdentifier: sinhong2011.AshlarDisplay
PackageVersion: $Version
DefaultLocale: en-US
ManifestType: version
ManifestVersion: 1.28.0

"@.Replace("`r`n", "`n"), $utf8)
[IO.File]::WriteAllText((Join-Path $winget 'sinhong2011.AshlarDisplay.installer.yaml'), @"
# yaml-language-server: `$schema=https://aka.ms/winget-manifest.installer.1.28.0.schema.json
PackageIdentifier: sinhong2011.AshlarDisplay
PackageVersion: $Version
InstallerLocale: en-US
Platform:
- Windows.Desktop
MinimumOSVersion: 10.0.22000.0
InstallerType: portable
Commands:
- ashlardisplay
ReleaseDate: $Date
Installers:
- Architecture: x64
  InstallerUrl: $url
  InstallerSha256: $($hash.ToUpperInvariant())$armWinget
ManifestType: installer
ManifestVersion: 1.28.0

"@.Replace("`r`n", "`n"), $utf8)
$locale = Get-Content $localePath -Raw
$locale = [regex]::Replace($locale, '(?m)^PackageVersion: .+$', "PackageVersion: $Version")
$locale = [regex]::Replace($locale, '(?m)^ReleaseNotesUrl: .+$', "ReleaseNotesUrl: https://github.com/sinhong2011/ashlardisplay/releases/tag/$tag")
[IO.File]::WriteAllText($localePath, ($locale -replace "`r`n", "`n"), $utf8)
$said = if ($armHash) { "$hash, ARM64 $armHash" } else { $hash }
Write-Output "Updated Scoop and winget manifests for $Version ($said)."
