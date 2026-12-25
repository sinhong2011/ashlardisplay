# Checks that the Scoop and winget manifests agree, and optionally that winget accepts them.
#   tools\check-packages.ps1
#   tools\check-packages.ps1 -Version 0.4.0 -Winget
param(
    [string]$Version = '',
    [string]$Directory = '',
    [switch]$Winget
)
$ErrorActionPreference = 'Stop'
$root = if ($Directory) { $Directory } else { Split-Path $PSScriptRoot }
$scoopPath = Join-Path $root 'packaging/scoop/ashlardisplay.json'
$wingetDir = Join-Path $root 'packaging/winget'
$versionFile = Join-Path $wingetDir 'sinhong2011.AshlarDisplay.yaml'
$installerFile = Join-Path $wingetDir 'sinhong2011.AshlarDisplay.installer.yaml'
$localeFile = Join-Path $wingetDir 'sinhong2011.AshlarDisplay.locale.en-US.yaml'
foreach ($path in $scoopPath, $versionFile, $installerFile, $localeFile) {
    if (-not (Test-Path $path)) { throw "$path is missing." }
}

$scoop = Get-Content $scoopPath -Raw | ConvertFrom-Json
$found = [string]$scoop.version
if ($found -notmatch '^\d+\.\d+\.\d+$') { throw "The Scoop manifest version $found is not like 1.2.3." }
if ($Version -and $found -ne $Version) { throw "The Scoop manifest is $found, not $Version." }
$url = "https://github.com/sinhong2011/ashlardisplay/releases/download/v$found/AshlarDisplay-$found-win-x64.exe"
$legacyUrl = "https://github.com/sinhong2011/ashlardisplay/releases/download/v$found/ashlardisplay.exe"
$hash = [string]$scoop.architecture.'64bit'.hash
if ($hash -notmatch '^[0-9a-f]{64}$') { throw 'The Scoop manifest hash is not a lowercase SHA-256.' }
$scoopUrl = [string]$scoop.architecture.'64bit'.url
if ($scoopUrl -ne "$url#/ashlardisplay.exe" -and $scoopUrl -ne $legacyUrl) { throw "The Scoop manifest URL is not $url#/ashlardisplay.exe." }
if ([string]$scoop.bin -ne 'ashlardisplay.exe') { throw 'The Scoop manifest does not install ashlardisplay.exe.' }
if ([string]$scoop.persist -ne 'plugins') { throw 'The Scoop manifest does not persist plugins.' }
if ([string]$scoop.checkver -ne 'github') { throw 'The Scoop manifest does not check GitHub for updates.' }
if ([string]$scoop.homepage -ne 'https://github.com/sinhong2011/ashlardisplay') { throw 'The Scoop manifest homepage is wrong.' }
if ([string]$scoop.license -ne 'MIT') { throw 'The Scoop manifest license is not MIT.' }

function Field([string]$path, [string]$name) {
    $line = Select-String -Path $path -Pattern "^${name}:\s*(.+)$" | Select-Object -First 1
    if (-not $line) { throw "$path has no $name." }
    return $line.Matches[0].Groups[1].Value.Trim()
}
foreach ($path in $versionFile, $installerFile, $localeFile) {
    if ((Field $path 'PackageIdentifier') -ne 'sinhong2011.AshlarDisplay') { throw "$path has the wrong PackageIdentifier." }
    if ((Field $path 'PackageVersion') -ne $found) { throw "$path is not version $found." }
    if ((Field $path 'ManifestVersion') -ne '1.28.0') { throw "$path is not ManifestVersion 1.28.0." }
}
$installerUrl = (Select-String -Path $installerFile -Pattern '^\s*InstallerUrl:\s*(.+)$').Matches[0].Groups[1].Value.Trim()
$installerHash = (Select-String -Path $installerFile -Pattern '^\s*InstallerSha256:\s*(.+)$').Matches[0].Groups[1].Value.Trim()
if ($installerUrl -ne $url -and $installerUrl -ne $legacyUrl) { throw "The winget installer URL is not $url." }
if ($installerHash -ne $hash.ToUpperInvariant()) { throw 'The winget installer hash does not match the Scoop manifest.' }
if ((Field $installerFile 'InstallerType') -ne 'portable') { throw 'The winget installer is not portable.' }
if ((Field $installerFile 'MinimumOSVersion') -ne '10.0.22000.0') { throw 'The winget installer MinimumOSVersion is not 10.0.22000.0.' }
if ((Field $installerFile 'ReleaseDate') -notmatch '^\d{4}-\d{2}-\d{2}$') { throw 'The winget ReleaseDate is not yyyy-MM-dd.' }
$notes = Field $localeFile 'ReleaseNotesUrl'
if ($notes -ne "https://github.com/sinhong2011/ashlardisplay/releases/tag/v$found") { throw "The winget ReleaseNotesUrl is not for v$found." }

if ($Winget) {
    # The runner's winget can lag the schema in the manifests and then exit with a warning.
    winget validate --manifest $wingetDir --ignore-warnings
    if ($LASTEXITCODE -ne 0) { throw "winget validate failed ($LASTEXITCODE)." }
}
Write-Output "Package manifests agree on $found ($hash)."
