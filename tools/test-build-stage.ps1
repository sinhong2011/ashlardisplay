#Requires -Version 7.0
# Exercise staging with small local package fixtures, without a compiler or UI.
$ErrorActionPreference = 'Stop'
$base = [IO.Path]::GetFullPath([IO.Path]::GetTempPath())
$name = "ash-stage-$([guid]::NewGuid().ToString('N'))"
$work = (New-Item -ItemType Directory -Path (Join-Path $base $name)).FullName
$oldCompiler = $env:BLOOD_EXE
try {
    $env:BLOOD_EXE = $null
    $hash = 'a' * 64
    $package = Join-Path $work "cache/$hash"
    $stage = Join-Path $work '.blood/compact-v1-x64'
    $null = New-Item -ItemType Directory -Path "$work/tools","$work/pkg/dracula","$work/docs/changelog","$work/native","$package/win"
    Copy-Item -LiteralPath "$PSScriptRoot/build-app.ps1" -Destination "$work/tools"
    Set-Content "$work/package.lock" ('Lock { deps: [ LockedDep { hash: "blake3:' + $hash + '" path: "pkg/ui" } ] }')
    Set-Content "$work/package.blood" 'Package { windows: Windows { icon: "native/app.ico" } c_flags: [] }'
    Set-Content "$work/native/app.ico" 'icon-a'
    Set-Content "$work/pkg/dracula/package.blood" 'Package {}'
    Set-Content "$work/native/compact.h" 'source-a'
    Set-Content "$work/CHANGELOG.md" 'fixture'
    Set-Content "$work/main.blood" 'alpha'
    Set-Content "$work/removed.blood" 'old'
    Set-Content "$package/package.blood" 'Package {}'
    Set-Content "$package/win/shell_win.c" '#include "ui_win.h"'

    $capture = @{}
    function blood {
        $script:LASTEXITCODE = 0
        if ($args[0] -eq 'pkg' -and $args[1] -eq 'info') {
            return @{cached=$true; cache_path=$package} | ConvertTo-Json
        }
        if ($args[0] -eq 'build') { $capture.flags = $args }
    }
    & "$work/tools/build-app.ps1" -Dev -Profile
    if ('--dev' -notin $capture.flags -or '--self-profile-json' -notin $capture.flags -or '--db' -in $capture.flags) { throw 'Wrong dev build flags' }
    if ((Get-Content "$stage/app/package.blood" -Raw) -notmatch 'icon: "native/app.ico"' -or
        (Get-Content "$stage/app/native/app.ico") -ne 'icon-a' -or
        (Get-Content "$stage/app/package.blood" -Raw) -notmatch '-DASH_COMPACT' -or
        (Get-Content "$stage/pkg/ui/win/shell_win.c" -Raw) -notmatch 'compact.h' -or
        (Get-Content "$package/win/shell_win.c" -Raw) -match 'compact.h') { throw 'Renderer staging failed' }

    $stamp = [datetime]::UtcNow.AddDays(-1)
    $stable = "$stage/pkg/ui/win/shell_win.c"
    [IO.File]::SetLastWriteTimeUtc($stable, $stamp)
    $original = [IO.File]::GetLastWriteTimeUtc("$work/main.blood")
    Set-Content "$work/main.blood" 'bravo'
    [IO.File]::SetLastWriteTimeUtc("$work/main.blood", $original)
    Set-Content "$work/native/compact.h" 'source-b'
    Set-Content "$work/native/app.ico" 'icon-b'
    Rename-Item -LiteralPath "$work/removed.blood" -NewName 'added.blood'
    & "$work/tools/build-app.ps1" -Dev
    if ([IO.File]::GetLastWriteTimeUtc($stable) -ne $stamp) { throw 'Unchanged source was rewritten' }
    if ((Get-Content "$stage/app/main.blood") -ne 'bravo' -or
        (Get-Content "$stage/app/native/app.ico") -ne 'icon-b' -or
        (Get-Content "$stage/pkg/ui/win/compact.h") -ne 'source-b' -or
        !(Test-Path "$stage/app/added.blood") -or (Test-Path "$stage/app/removed.blood")) { throw 'Stale staging' }

    Set-Content "$stage/app/unknown.blood" 'extra'
    try {
        & "$work/tools/build-app.ps1"
        throw 'Untracked file was accepted'
    } catch {
        if ($_.Exception.Message -notlike 'Unrecognized staging file*') { throw }
    }
    if (!(Test-Path "$stage/app/unknown.blood")) { throw 'Untracked file was removed' }
    & "$work/tools/build-app.ps1" -Arch arm64
    if ('--release' -notin $capture.flags -or 'aarch64-pc-windows-msvc' -notin $capture.flags) { throw 'Wrong ARM64 build flags' }
    Write-Output 'Compact build staging checks passed.'
} finally {
    $env:BLOOD_EXE = $oldCompiler
    if ((Resolve-Path -LiteralPath $work).ProviderPath -eq (Join-Path $base $name) -and
        !(Get-Item -LiteralPath $work -Force).LinkType -and !(Get-ChildItem -LiteralPath $work -Recurse -Force -Attributes ReparsePoint)) {
        Remove-Item -LiteralPath $work -Recurse -Force
    }
}
