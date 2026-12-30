# Run in a VS x64 developer shell with PowerShell 7. Use all three Partner Center
# values together. The default identity is exclusively for developer registration.
param([string]$Identity='AshlarDisplay.LocalPreview',[string]$Publisher='CN=AshlarDisplay Local Preview',[string]$PublisherDisplayName='AshlarDisplay Preview')
$ErrorActionPreference='Stop'
if ($Identity -notmatch '^[A-Za-z0-9][A-Za-z0-9.-]{2,49}$' -or $Identity.EndsWith('.')) { throw 'Invalid package identity' }
$identityFields=@('Identity','Publisher','PublisherDisplayName' | Where-Object { $PSBoundParameters.ContainsKey($_) })
if ($identityFields.Count -notin 0,3 -or !$Publisher -or !$PublisherDisplayName) { throw 'Supply the complete Partner Center identity' }
$root=Split-Path $PSScriptRoot
$store="$root\packaging\store"
$work=Join-Path $env:TEMP ("AshlarStore-"+[guid]::NewGuid())
$src="$work\src"
$out="$root\dist-store\$Identity"
$make=(Get-ChildItem "$([Environment]::GetFolderPath('ProgramFilesX86'))\Windows Kits\10\bin\*\x64\makeappx.exe" | Sort-Object { [version]$_.Directory.Parent.Name } -Descending | Select-Object -First 1).FullName
if (!$make) { throw 'Windows SDK MakeAppx missing' }
New-Item -Type Directory -Force $src,$out,"$work\packages" | Out-Null
Copy-Item "$root\*.blood","$root\package.lock","$root\LICENSE","$root\CHANGELOG.md" $src
foreach ($dir in 'native','plugins','tools','docs\changelog','pkg\dracula') {
    New-Item -Type Directory -Force "$src\$dir" | Out-Null
    Copy-Item "$root\$dir\*" "$src\$dir" -Recurse -Exclude *.dll,*.exe,*.obj,*.lib,*.pdb,*.exp
}
function Replace-One($file,$pattern,$replacement) {
    $path="$src\$file"
    $text=[IO.File]::ReadAllText($path)
    if ([regex]::Matches($text,$pattern).Count -ne 1) { throw "Unexpected $file layout: $pattern" }
    [IO.File]::WriteAllText($path,($text -creplace $pattern,$replacement))
}
Copy-Item "$store\servicing.c" "$src\native\update.c" -Force
Replace-One native/core.c 'if \(portable\)' 'if (0)'
Replace-One native/core.c '\\\\AshlarDisplay"' ('\\AshlarDisplay.Store.'+$Identity+'"')
Replace-One native/cli.c ' \[--portable\]' ''
Replace-One native/cli.c '(?m)^ +else if \(eq\(args\[i\], L"--portable"\)\) portable = 1;' ''
Replace-One native/tray.c '(?s)static const wchar_t RUN\[\].*\z' 'int autostart_get(void) { return 0; }
void autostart_set(int on) {}
'
Replace-One view.blood '(?m)^ +pref\(mut v, "auto",.*\r?\n +rule\(mut v, "r_zero"\).*\r?\n' ''
Replace-One view.blood '(?ms)^    section\(mut v, "s_update",.*?^    \}\r?\n' ''
$version=([regex]::Match((Get-Content "$src\package.blood" -Raw),'version:\s*"([\d.]+)"')).Groups[1].Value+'.0'
foreach ($arch in 'x64','arm64') {
    $oldLib=$env:LIB
    try {
        if ($arch -eq 'arm64' -and $env:ASHLAR_ARM_LIB) { $env:LIB=$env:ASHLAR_ARM_LIB }
        & pwsh -NoProfile -File "$src\tools\package.ps1" -Arch $arch
        if ($LASTEXITCODE) { throw "Failed $arch build in $src" }
    } finally { $env:LIB=$oldLib }
    $stage="$work\$arch"
    New-Item -Type Directory "$stage\plugins" | Out-Null
    $exe=if ($arch -eq 'x64') { 'ashlardisplay.exe' } else { 'ashlardisplay-arm64.exe' }
    Copy-Item "$src\$exe" "$stage\AshlarDisplay.exe"
    Copy-Item "$src\plugins\LG TV.dll","$src\plugins\RAM lights.dll" "$stage\plugins"
    Copy-Item "$src\dist\LICENSES.txt" $stage
}
function Make-Package {
    & $make @args /o 2>&1 | Out-Host
    if ($LASTEXITCODE) { throw "MakeAppx failed: $args" }
}
Add-Type -AssemblyName System.Drawing
foreach ($arch in 'x64','arm64') {
    $stage="$work\$arch"
    New-Item -Type Directory -Force "$stage\Assets" | Out-Null
    foreach ($pair in @{Small=44;Medium=150;StoreLogo=50}.GetEnumerator()) {
        $icon=[Drawing.Icon]::new("$src\native\app.ico",256,256)
        $image=$icon.ToBitmap()
        $bitmap=[Drawing.Bitmap]::new($image,$pair.Value,$pair.Value)
        $bitmap.Save("$stage\Assets\$($pair.Key).png",[Drawing.Imaging.ImageFormat]::Png)
        $bitmap.Dispose(); $image.Dispose(); $icon.Dispose()
    }
    [xml]$xml=Get-Content "$store\AppxManifest.xml" -Raw
    $id=$xml.Package.Identity
    $id.Name=$Identity
    $id.Publisher=$Publisher
    $id.Version=$version
    $id.ProcessorArchitecture=$arch
    $xml.Package.Properties.PublisherDisplayName=$PublisherDisplayName
    if ($Identity -eq 'AshlarDisplay.LocalPreview') {
        $xml.Package.Properties.DisplayName='AshlarDisplay Preview'
        $xml.Package.Applications.Application.VisualElements.DisplayName='AshlarDisplay Preview'
    }
    $xml.Save("$stage\AppxManifest.xml")
    Make-Package pack /d $stage /p "$work\packages\$Identity-$version-$arch.msix"
}
Make-Package bundle /bv $version /d "$work\packages" /p "$work\$Identity-$version.msixbundle"
Copy-Item "$work\packages\*.msix","$work\*.msixbundle" $out -Force
Get-ChildItem "$out\*$version*.msix*" | Get-FileHash | Select-Object Hash,Path
# The directory is generated here, outside the checkout.
if ((Resolve-Path -LiteralPath $work).Path -eq (Join-Path (Resolve-Path -LiteralPath $env:TEMP).Path (Split-Path $work -Leaf)) -and
    (Split-Path $work -Leaf) -match '^AshlarStore-[a-f0-9-]{36}$') {
    Remove-Item -LiteralPath $work -Recurse -Force
}
