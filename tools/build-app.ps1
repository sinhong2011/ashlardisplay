# Build the main executable without touching the running plugins or dist.
param(
    [string]$Output = 'ashlardisplay.exe',
    [ValidateSet('x64','arm64')][string]$Arch = 'x64'
)
$ErrorActionPreference = 'Stop'
$stage = $null
Push-Location (Split-Path $PSScriptRoot)
try {
    $dest = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)
    # Blood keeps external packages immutable. Stage a local workspace with
    # the locked UI sources and our window backend, never patch the cache.
    blood pkg fetch
    if ($LASTEXITCODE) { throw 'Could not fetch the locked Blood packages.' }
    $root = (Resolve-Path .blood).Path
    $stage = (New-Item -ItemType Directory -Path (Join-Path $root ("desktop-" + [guid]::NewGuid().ToString('N')))).FullName
    $app = Join-Path $stage 'app'
    New-Item -Force -ItemType Directory $app | Out-Null
    $members = @('"app"')
    $lock = Get-Content package.lock -Raw
    $deps = [regex]::Matches($lock, 'hash:\s*"blake3:([a-f0-9]{64})"\s+path:\s*"(pkg/[a-z_/]+)"')
    if ($deps.Count -ne [regex]::Matches($lock,'LockedDep\s*\{').Count) { throw 'Unexpected Blood lock format.' }
    foreach ($dep in $deps) {
        $src = Join-Path $PWD ".blood/pkgs/$($dep.Groups[1].Value)"
        $path = $dep.Groups[2].Value
        $folder = Join-Path $stage $path
        New-Item -Force -ItemType Directory $folder | Out-Null
        Get-ChildItem -LiteralPath $src -Force | Copy-Item -Destination $folder -Force -Recurse
        $members += '"' + $path + '"'
    }
    Set-Content "$stage/workspace.blood" ('Workspace { members: [' + ($members -join ', ') + '] }') -Encoding utf8
    Get-ChildItem -File -Filter '*.blood' | Copy-Item -Destination $app -Force
    Copy-Item native -Destination $app -Force -Recurse
    Copy-Item CHANGELOG.md -Destination $app -Force
    New-Item -ItemType Directory -Force "$app/docs" | Out-Null
    Copy-Item docs/changelog -Destination "$app/docs" -Recurse -Force
    # Callback grants apply only to external packages. Keep the local FFI grant.
    $project = (Get-Content package.blood -Raw).Replace(', source: .Blood, allow_ffi: true, allow_callbacks: ["blood_ui_live_relayout_cb"]', ', allow_ffi: true')
    $project.Replace('c_flags: [', 'c_flags: ["-DASH_COMPACT", ') | Set-Content "$app/package.blood" -Encoding utf8
    $ui = "$stage/pkg/ui"
    $manifest = Get-Content "$ui/package.blood" -Raw
    $manifest.Replace('test_deps: [Dep { name: "verify" }]', '') | Set-Content "$ui/package.blood" -Encoding utf8
    Copy-Item native/compact.h "$ui/win/compact.h" -Force
    $shell = Get-Content "$ui/win/shell_win.c" -Raw
    if (!$shell.Contains('#include "ui_win.h"') -or $project.Contains('source: .Blood')) {
        throw 'Check Blood UI shell compatibility.'
    }
    $shell.Replace('#include "ui_win.h"', '#include "compact.h"') | Set-Content "$ui/win/shell_win.c" -Encoding utf8
    $target = @()
    if ($Arch -eq 'arm64') { $target = @('--target','aarch64-pc-windows-msvc') }
    Set-Location $stage
    blood build ashlardisplay.main --db "$stage/.blood/build" @target -o $dest
    if ($LASTEXITCODE) { throw 'Failed to build AshlarDisplay.' }
    & "$PSScriptRoot/set-icon.ps1" -Exe $dest -Ico "$PSScriptRoot/../native/app.ico"
} finally {
    Pop-Location
    if ($stage -and ([IO.Path]::GetDirectoryName($stage) -eq $root) -and
        ([IO.Path]::GetFileName($stage) -match '^desktop-[a-f0-9]{32}$')) {
        Remove-Item -LiteralPath $stage -Recurse -Force
    }
}
