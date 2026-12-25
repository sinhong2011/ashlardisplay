# Copies packaging\scoop\ashlardisplay.json into sinhong2011/scoop-bucket and pushes it.
# TOKEN must be able to write to that repository.
$ErrorActionPreference = 'Stop'
if (-not $env:TOKEN) { throw 'TOKEN is not set.' }
$src = Join-Path (Split-Path $PSScriptRoot) 'packaging/scoop/ashlardisplay.json'
if (-not (Test-Path $src)) { throw "$src is missing." }
$version = (Get-Content $src -Raw | ConvertFrom-Json).version
$tmp = Join-Path ([IO.Path]::GetTempPath()) "scoop-bucket-$PID"
if (Test-Path $tmp) { Remove-Item $tmp -Recurse -Force }
git clone --quiet --depth 1 "https://x-access-token:$($env:TOKEN)@github.com/sinhong2011/scoop-bucket.git" $tmp
if ($LASTEXITCODE -ne 0) { throw 'Could not clone sinhong2011/scoop-bucket.' }
Copy-Item $src (Join-Path $tmp 'bucket/ashlardisplay.json') -Force
Push-Location $tmp
try {
    git config user.name 'github-actions[bot]'
    git config user.email '41898282+github-actions[bot]@users.noreply.github.com'
    git add bucket/ashlardisplay.json
    git diff --cached --quiet
    if ($LASTEXITCODE -eq 0) { Write-Output 'sinhong2011/scoop-bucket: no change'; return }
    git commit --quiet -m "ashlardisplay $version"
    if ($LASTEXITCODE -ne 0) { throw 'Could not commit the Scoop manifest.' }
    git push --quiet
    if ($LASTEXITCODE -ne 0) { throw 'Could not push sinhong2011/scoop-bucket.' }
    Write-Output "sinhong2011/scoop-bucket: pushed $version"
} finally {
    Pop-Location
    Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
