# Embeds a multi-resolution .ico file as the main Win32 icon (RT_GROUP_ICON id 1) of an .exe.
param(
    [Parameter(Mandatory = $true)][string]$Exe,
    [Parameter(Mandatory = $true)][string]$Ico
)
$ErrorActionPreference = 'Stop'
$exePath = (Resolve-Path $Exe).Path
$icoBytes = [IO.File]::ReadAllBytes((Resolve-Path $Ico).Path)

Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;

public static class IconEmbedder {
    [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    static extern IntPtr BeginUpdateResourceW(string pFileName, bool bDeleteExistingResources);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool UpdateResourceW(IntPtr hUpdate, IntPtr lpType, IntPtr lpName, ushort wLanguage, byte[] lpData, uint cbData);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool EndUpdateResourceW(IntPtr hUpdate, bool fDiscard);

    public static void Embed(string exe, byte[] ico) {
        if (ico.Length < 6) throw new Exception("Invalid ICO file.");
        ushort count = BitConverter.ToUInt16(ico, 4);
        if (count == 0 || ico.Length < 6 + count * 16) throw new Exception("Invalid ICO directory.");
        IntPtr h = BeginUpdateResourceW(exe, false);
        if (h == IntPtr.Zero) throw new Exception("BeginUpdateResourceW failed: " + Marshal.GetLastWin32Error());
        bool ok = true;
        try {
            byte[] grp = new byte[6 + count * 14];
            Buffer.BlockCopy(ico, 0, grp, 0, 6);
            for (int i = 0; i < count; i++) {
                int src = 6 + i * 16;
                int dst = 6 + i * 14;
                uint size = BitConverter.ToUInt32(ico, src + 8);
                uint off = BitConverter.ToUInt32(ico, src + 12);
                byte[] img = new byte[size];
                Buffer.BlockCopy(ico, (int)off, img, 0, (int)size);
                ushort id = (ushort)(i + 1);
                if (!UpdateResourceW(h, (IntPtr)3, (IntPtr)id, 0, img, size))
                    throw new Exception("UpdateResourceW(RT_ICON) failed: " + Marshal.GetLastWin32Error());
                Buffer.BlockCopy(ico, src, grp, dst, 12);
                grp[dst + 12] = (byte)(id & 0xFF);
                grp[dst + 13] = (byte)((id >> 8) & 0xFF);
            }
            if (!UpdateResourceW(h, (IntPtr)14, (IntPtr)1, 0, grp, (uint)grp.Length))
                throw new Exception("UpdateResourceW(RT_GROUP_ICON) failed: " + Marshal.GetLastWin32Error());
        } catch {
            ok = false;
            throw;
        } finally {
            if (!EndUpdateResourceW(h, !ok) && ok)
                throw new Exception("EndUpdateResourceW failed: " + Marshal.GetLastWin32Error());
        }
    }
}
'@

[IconEmbedder]::Embed($exePath, $icoBytes)
Write-Output "Embedded icon $Ico into $Exe"
