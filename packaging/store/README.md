# Microsoft Store channel

Run PowerShell 7 in a Visual Studio x64 developer shell with Blood, Clang,
the Windows 11 SDK and the MSVC ARM64 build tools installed.

```powershell
./tools/package-store.ps1
./tools/check-store.ps1
```

The default output under `dist-store/AshlarDisplay.LocalPreview` is unsigned.
For local testing, unpack the x64 or ARM64 MSIX with MakeAppx into a fresh
directory on the matching architecture. With Developer Mode enabled, run
`Add-AppxPackage -Register .\AppxManifest.xml` from that directory and launch
AshlarDisplay Preview from Start. Quit the preview from its tray menu before
removing the registration with
`Get-AppxPackage AshlarDisplay.LocalPreview | Remove-AppxPackage`.
Keep the unpacked files until removal. Do not publish the preview identity.

For submission, use the three exact values from Partner Center Product identity.

```powershell
./tools/package-store.ps1 -Identity $name -Publisher $publisher -PublisherDisplayName $display
./tools/check-store.ps1 -Identity $name
```

Submit the resulting MSIX bundle after certification testing. The package uses
runFullTrust for Win32 monitor control, audio endpoints and the notification area.
The Store build includes LG TV and RAM lights. It omits GitHub servicing,
uses a separate per-user settings directory and declares a disabled startup task
managed through Windows Startup Apps. The portable release workflow is unchanged.
Both editions can address the same physical devices. Avoid configuring duplicate
shortcuts or automatic scenes when running them together.
