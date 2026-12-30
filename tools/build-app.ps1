#Requires -Version 7.0
# Build the main executable without touching the running plugins or dist.
param(
    [string]$Output = 'ashlardisplay.exe',
    [ValidateSet('x64','arm64')][string]$Arch = 'x64',
    [switch]$Dev,
    [switch]$Profile
)
$ErrorActionPreference = 'Stop'
$timer = [Diagnostics.Stopwatch]::StartNew()

# Render transformed files in memory. Overwriting an identical file would
# invalidate Blood's fast path on every invocation.
function Write-AshlarInput([string]$File, [byte[]]$Bytes) {
    if ([IO.File]::Exists($File) -and [Linq.Enumerable]::SequenceEqual([IO.File]::ReadAllBytes($File), $Bytes)) { return }
    $null = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($File))
    [IO.File]::WriteAllBytes($temporary, $Bytes)
    [IO.File]::Move($temporary, $File, $true)
}

function Add-AshlarTree([string]$Source, [string]$Prefix) {
    $dir = Get-Item -LiteralPath $Source -Force
    if (!$dir.PSIsContainer -or ($dir.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw "Invalid input tree $Source" }
    foreach ($item in Get-ChildItem -LiteralPath $dir.FullName -Recurse -Force) {
        if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Linked input $item" }
        if (!$item.PSIsContainer) {
            $name = $item.FullName.Substring($dir.FullName.Length + 1).Replace('\','/')
            $inputs["$Prefix/$name"] = $item.FullName
        }
    }
}

$guard = $null
Push-Location (Split-Path $PSScriptRoot)
try {
    $dest = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)
    $compiler = if ($env:BLOOD_EXE) { (Resolve-Path -LiteralPath $env:BLOOD_EXE).ProviderPath } else { 'blood' }
    $root = Join-Path $PWD '.blood'
    $stage = Join-Path $root "compact-v1-$Arch"
    $lockFile = Join-Path $root 'compact-build.lock'
    foreach ($path in $root, $stage, $lockFile) {
        $item = Get-Item -LiteralPath $path -Force -ErrorAction SilentlyContinue
        if ($item -and ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw "Linked build path $path" }
    }
    if ($dest.StartsWith("$stage\", [StringComparison]::OrdinalIgnoreCase)) { throw 'Choose an output outside the build workspace.' }
    $null = [IO.Directory]::CreateDirectory($root)
    try {
        $guard = [IO.File]::Open($lockFile, 'OpenOrCreate', 'ReadWrite', 'None')
    } catch [IO.IOException] {
        throw "Cannot lock $lockFile. Check for another AshlarDisplay build."
    }
    $temporary = Join-Path $root ([IO.Path]::GetRandomFileName())

    # Stage the locked UI sources with our compact renderer, leaving the
    # verified package cache immutable. The same stage serves dev and release.
    & $compiler pkg fetch
    if ($LASTEXITCODE) { throw 'Could not fetch the locked Blood packages.' }
    $uiInfo = & $compiler pkg info ui --json | ConvertFrom-Json
    if ($LASTEXITCODE -or !$uiInfo.cached) { throw 'The locked UI package is missing from the Blood cache.' }
    $cache = Split-Path $uiInfo.cache_path
    $depsMs = $timer.ElapsedMilliseconds
    $inputs = @{}
    $members = @('"app"', '"pkg/dracula"')
    $lock = Get-Content package.lock -Raw
    $deps = [regex]::Matches($lock, 'hash:\s*"blake3:([a-f0-9]{64})"\s+path:\s*"(pkg/[a-z_]+(?:/[a-z_]+)*)"')
    if (!$deps.Count -or $deps.Count -ne [regex]::Matches($lock,'LockedDep\s*\{').Count) { throw 'Unexpected Blood lock format.' }
    foreach ($dep in $deps) {
        $path = $dep.Groups[2].Value
        Add-AshlarTree (Join-Path $cache $dep.Groups[1].Value) $path
        $members += '"' + $path + '"'
    }
    foreach ($file in Get-ChildItem -File -Filter '*.blood') {
        if ($file.Name -ne 'workspace.blood') { $inputs["app/$($file.Name)"] = $file.FullName }
    }
    Add-AshlarTree pkg/dracula pkg/dracula
    Add-AshlarTree native app/native
    Add-AshlarTree docs/changelog app/docs/changelog
    $inputs['app/CHANGELOG.md'] = Join-Path $PWD 'CHANGELOG.md'
    $inputs['pkg/ui/win/compact.h'] = Join-Path $PWD 'native/compact.h'

    # Callback grants apply only to external packages. Keep the local FFI grant.
    $rendered = @{'workspace.blood' = 'Workspace { members: [' + ($members -join ', ') + '] }'}
    foreach ($file in 'app/package.blood', 'pkg/dracula/package.blood') {
        $project = [IO.File]::ReadAllText($inputs[$file]).Replace(', source: .Blood', '').Replace(', allow_callbacks: ["blood_ui_live_relayout_cb"]', '')
        if ($project.Contains('source: .Blood') -or $project.Contains('allow_callbacks:')) { throw "Check staged dependencies in $file." }
        $rendered[$file] = $project.Replace('c_flags: [', 'c_flags: ["-DASH_COMPACT", ')
    }
    $manifest = [IO.File]::ReadAllText($inputs['pkg/ui/package.blood'])
    $rendered['pkg/ui/package.blood'] = $manifest.Replace('test_deps: [Dep { name: "verify" }]', '')
    $shell = [IO.File]::ReadAllText($inputs['pkg/ui/win/shell_win.c'])
    if (!$shell.Contains('#include "ui_win.h"')) { throw 'Check Blood UI shell compatibility.' }
    $rendered['pkg/ui/win/shell_win.c'] = $shell.Replace('#include "ui_win.h"', '#include "compact.h"')

    # Only remove names recorded in our previous inventory. Never follow
    # junctions, or delete a directory supplied by the caller.
    $inventory = Join-Path $stage '.ashlar-inputs'
    $inputs['workspace.blood'] = $null
    $names = $inputs.Keys | Sort-Object
    if (Test-Path -LiteralPath $stage) {
        $existing = @(Get-ChildItem -LiteralPath $stage -Recurse -Force)
        foreach ($item in $existing) {
            if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Linked staging path $item" }
        }
        if (!(Test-Path -LiteralPath $inventory -PathType Leaf)) { throw "Unrecognized build workspace $stage" }
        $owned = @{}
        foreach ($name in [IO.File]::ReadAllLines($inventory)) { $owned[$name] = $true }
        $stale = foreach ($item in $existing) {
            if ($item.PSIsContainer -or $item.FullName -eq $inventory) { continue }
            $name = $item.FullName.Substring($stage.Length + 1).Replace('\','/')
            if (!$owned.ContainsKey($name)) { throw "Unrecognized staging file $item" }
            if (!$inputs.ContainsKey($name)) { $item.FullName }
        }
        foreach ($file in $stale) { Remove-Item -LiteralPath $file -Force }
    }
    Write-AshlarInput $inventory ([Text.Encoding]::UTF8.GetBytes(($names -join [Environment]::NewLine)))
    foreach ($name in $names) {
        if ($rendered.ContainsKey($name)) {
            $bytes = [Text.Encoding]::UTF8.GetBytes($rendered[$name])
        } else {
            $bytes = [IO.File]::ReadAllBytes($inputs[$name])
        }
        Write-AshlarInput (Join-Path $stage $name) $bytes
    }

    $flags = @('--release')
    if ($Dev) { $flags = @('--dev') }
    if ($Profile) { $flags += '--self-profile-json' }
    if ($Arch -eq 'arm64') { $flags += @('--target','aarch64-pc-windows-msvc') }
    Set-Location -LiteralPath $stage
    $preparedMs = $timer.ElapsedMilliseconds
    # Blood embeds native/app.ico from package.blood while linking.
    & $compiler build ashlardisplay.main @flags -o $dest
    if ($LASTEXITCODE) { throw 'Failed to build AshlarDisplay.' }
    if ($Profile) {
        $totalMs = $timer.ElapsedMilliseconds
        [Console]::Error.WriteLine(('AshlarDisplay  {0} ms total   dependencies {1} ms   staging {2} ms   Blood {3} ms' -f
            $totalMs, $depsMs, ($preparedMs - $depsMs), ($totalMs - $preparedMs)))
    }
} finally {
    Pop-Location
    if ($guard) { $guard.Dispose() }
}
