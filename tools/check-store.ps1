# Verify both payloads without installing them.
param([string]$Identity='AshlarDisplay.LocalPreview')
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot
$out="$root\dist-store\$Identity"
$version=([regex]::Match((Get-Content "$root\package.blood" -Raw),'version:\s*"([\d.]+)"')).Groups[1].Value+'.0'
$work=Join-Path $env:TEMP ("AshlarVerify-"+[guid]::NewGuid())
$make=(Get-ChildItem "$([Environment]::GetFolderPath('ProgramFilesX86'))\Windows Kits\10\bin\*\x64\makeappx.exe" | Sort-Object { [version]$_.Directory.Parent.Name } -Descending | Select-Object -First 1).FullName
New-Item -Type Directory $work | Out-Null
$bundle="$out\$Identity-$version.msixbundle"
& $make unbundle /p $bundle /d "$work\verify" /o | Out-Null
if ($LASTEXITCODE) { throw 'unbundle' }
foreach ($arch in 'x64','arm64') {
    $file="$Identity-$version-$arch.msix"
    if ((Get-FileHash "$work\verify\$file").Hash -ne (Get-FileHash "$out\$file").Hash) {throw 'bundle mismatch'}
    $dir="$work\test-$arch"
    & $make unpack /p "$work\verify\$file" /d $dir /o | Out-Null
    if ($LASTEXITCODE) { throw 'unpack' }
    [xml]$manifest=Get-Content "$dir\AppxManifest.xml" -Raw
    $id=$manifest.Package.Identity
    if ($id.Name -ne $Identity -or $id.Version -ne $version -or $id.ProcessorArchitecture -ne $arch) { throw 'manifest mismatch' }
    foreach ($name in 'AshlarDisplay.exe','plugins\LG TV.dll','plugins\RAM lights.dll') {
        $bytes=[IO.File]::ReadAllBytes("$dir\$name")
        $machine=[BitConverter]::ToUInt16($bytes,[BitConverter]::ToInt32($bytes,60)+4)
        if ($machine -ne @{x64=0x8664;arm64=0xaa64}[$arch]) {throw 'machine mismatch'}
        "$arch $name OK"
    }
}
# The directory is generated here, outside the checkout.
if ((Resolve-Path -LiteralPath $work).Path -eq (Join-Path (Resolve-Path -LiteralPath $env:TEMP).Path (Split-Path $work -Leaf)) -and
    (Split-Path $work -Leaf) -match '^AshlarVerify-[a-f0-9-]{36}$') {
    Remove-Item -LiteralPath $work -Recurse -Force
}
