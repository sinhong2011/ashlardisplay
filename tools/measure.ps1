# Windows, PowerShell 7. Run a clean copy in the tray without changing the user's settings.
param(
    [Parameter(Mandatory)][string]$Exe,
    [ValidateRange(1, 20)][int]$Runs = 3,
    [ValidateRange(5, 600)][int]$Seconds = 15,
    [switch]$CheckWindow,
    [switch]$CheckPanel,
    [ValidateRange(1, 50)][int]$Cycles = 3,
    [ValidateRange(0, 600)][int]$AfterSeconds = 30,
    [ValidateRange(0, 65536)][double]$MaxAfterHideMiB = 0,
    [ValidateRange(0, 65536)][double]$MaxFinalPrivateMiB = 0,
    [ValidateRange(0, 65536)][double]$MinReleasedPrivateMiB = 0
)
$ErrorActionPreference = 'Stop'
if (($MaxAfterHideMiB -or $MaxFinalPrivateMiB -or $MinReleasedPrivateMiB) -and !$CheckWindow) {
    throw 'Memory limits require -CheckWindow'
}
if (-not ('AshlarProbe' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class AshlarProbe {
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr FindWindowEx(IntPtr parent,IntPtr after,string cls,string title);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h,out uint pid);
    [DllImport("user32.dll")] static extern IntPtr SendMessageTimeout(IntPtr h,uint m,IntPtr w,IntPtr l,uint flags,uint ms,out IntPtr result);
    [DllImport("user32.dll")] static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern uint GetGuiResources(IntPtr process, uint flags);
    public static IntPtr Window(uint pid,bool tray) {
        IntPtr h=IntPtr.Zero;
        while ((h=FindWindowEx(IntPtr.Zero,h,tray?"AshlarDisplayTray":null,tray?null:"AshlarDisplay"))!=IntPtr.Zero) {
            uint owner; GetWindowThreadProcessId(h,out owner);
            if(owner==pid) return h;
        }
        return IntPtr.Zero;
    }
    public static bool PanelVisible(uint pid) {
        IntPtr h=IntPtr.Zero;
        while ((h=FindWindowEx(IntPtr.Zero,h,"AshlarDisplayPanel",null))!=IntPtr.Zero) {
            uint owner; GetWindowThreadProcessId(h,out owner);
            if(owner==pid && IsWindowVisible(h)) return true;
        }
        return false;
    }
    public static void ClickTray(uint pid) {
        var h=Window(pid,true);
        if(h==IntPtr.Zero || !PostMessage(h,0x8001,(IntPtr)1,(IntPtr)0x201)
            || !PostMessage(h,0x8001,(IntPtr)1,(IntPtr)0x202))
            throw new InvalidOperationException("Tray click failed");
    }
    public static bool Ready(uint pid) {
        var h=Window(pid,true); IntPtr result;
        return h!=IntPtr.Zero && SendMessageTimeout(h,0,IntPtr.Zero,IntPtr.Zero,2,300,out result)!=IntPtr.Zero;
    }
    public static void Close(uint pid) {
        var h=Window(pid,true);
        if(h!=IntPtr.Zero) PostMessage(h,16,IntPtr.Zero,IntPtr.Zero);
    }
}
'@
}
$dir = Join-Path ([IO.Path]::GetTempPath()) ("AshlarProbe-" + [guid]::NewGuid().ToString("N"))
$bin = Join-Path $dir 'AshlarDisplay.exe'
function Get-ProbeProcesses {
    Get-Process -Name AshlarDisplay -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $bin }
}
function Get-ProbeWindow {
    foreach ($proc in Get-ProbeProcesses) {
        $h = [AshlarProbe]::Window($proc.Id, $false)
        if ($h -ne [IntPtr]::Zero) { return $h }
    }
    return [IntPtr]::Zero
}
function Get-WindowSample([Diagnostics.Process]$Process) {
    $Process.Refresh()
    if ($Process.HasExited) { throw 'The process exited while sampling' }
    $all = @(Get-ProbeProcesses)
    if ($Process.Id -notin $all.Id) { throw 'Missing tray process' }
    $gdi = $user = $wsBytes = $privateBytes = 0L
    foreach ($proc in $all) {
        $wsBytes += $proc.WorkingSet64
        $privateBytes += $proc.PrivateMemorySize64
        $gdi += [AshlarProbe]::GetGuiResources($proc.Handle, 0)
        $user += [AshlarProbe]::GetGuiResources($proc.Handle, 1)
    }
    # PrivateMemorySize64 counts committed private bytes even if Windows evicted the pages.
    [pscustomobject]@{
        Processes = $all.Count
        WorkingSetMiB = [Math]::Round($wsBytes / 1MB, 2)
        PrivateMiB = [Math]::Round($privateBytes / 1MB, 2)
        GdiObjects = $gdi
        UserObjects = $user
    }
}
New-Item -Path $dir -ItemType Directory | Out-Null
Copy-Item -LiteralPath $Exe -Destination $bin
function Invoke-AshlarCommand([string]$Arguments, [int]$Expected = 0) {
    $info = [Diagnostics.ProcessStartInfo]::new($bin, $Arguments)
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.RedirectStandardOutput = $info.RedirectStandardError = $true
    $info.StandardOutputEncoding = $info.StandardErrorEncoding = [Text.Encoding]::UTF8
    $child = [Diagnostics.Process]::Start($info)
    if (!$child.WaitForExit(6000)) { $child.Kill(); throw "Timeout running $Arguments" }
    $out = $child.StandardOutput.ReadToEnd()
    $err = $child.StandardError.ReadToEnd()
    if ($child.ExitCode -ne $Expected) { throw "Command $Arguments returned $($child.ExitCode) $err $out" }
    $out
}
try {
    if ((Invoke-AshlarCommand '--help') -notmatch '--portable') { throw 'Expected a build with --portable support' }
    $times = @()
    for ($i = 1; $i -le $Runs; $i++) {
        $clock = [Diagnostics.Stopwatch]::StartNew()
        $p = Start-Process -FilePath $bin -WorkingDirectory $dir -ArgumentList '--portable','--tray' -WindowStyle Hidden -PassThru
        try {
            while (![AshlarProbe]::Ready($p.Id)) {
                if ($p.HasExited -or $clock.Elapsed.TotalSeconds -gt 15) { throw 'Tray failed to start' }
                Start-Sleep -Milliseconds 5
            }
            $times += [Math]::Round($clock.Elapsed.TotalMilliseconds, 1)
            if ($i -lt $Runs) { continue }
            Start-Sleep -Seconds 5
            if ((Get-ProbeWindow) -ne [IntPtr]::Zero -or @(Get-ProbeProcesses).Count -ne 1) { throw 'Tray-only startup unexpectedly allocated the main window' }
            $list = Invoke-AshlarCommand 'list'
            if ($list -notmatch "brightness=") { throw 'No monitor in list response' }
            $null = Invoke-AshlarCommand 'scenes'
            $null = Invoke-AshlarCommand 'brightness 101' 2
            $null = Invoke-AshlarCommand 'brightness 1 missing' 2
            $null = Invoke-AshlarCommand 'scene "Missing scene"' 4
            $p.Refresh()
            $cpu = $p.TotalProcessorTime.TotalMilliseconds
            $watch = [Diagnostics.Stopwatch]::StartNew()
            $ws = @()
            $private = @()
            for ($s = 0; $s -lt $Seconds; $s++) {
                Start-Sleep -Seconds 1
                $p.Refresh()
                $ws += $p.WorkingSet64 / 1MB
                $private += $p.PrivateMemorySize64 / 1MB
            }
            $ratio = ($p.TotalProcessorTime.TotalMilliseconds - $cpu) / $watch.Elapsed.TotalMilliseconds
            $result = [ordered]@{
                StartupMs = $times
                ActiveDisplays = @($list -split "\r?\n" | Where-Object { $_ -match "\t(primary|on)\t" }).Count
                IdleSeconds = $Seconds
                WorkingSetMiB = [Math]::Round(($ws | Measure-Object -Average).Average, 2)
                PrivateMiB = [Math]::Round(($private | Measure-Object -Average).Average, 2)
                LogicalProcessors = [Environment]::ProcessorCount
                CpuOneCorePct = [Math]::Round(100 * $ratio, 3)
                CpuTotalPct = [Math]::Round(100 * $ratio / [Environment]::ProcessorCount, 4)
            }
            $cyclesMiB = @()
            $cyclesPrivate = @()
            $samples = @()
            if ($CheckPanel) {
                [AshlarProbe]::ClickTray($p.Id)
                Start-Sleep -Milliseconds 800
                if (![AshlarProbe]::PanelVisible($p.Id)) { throw 'Tray panel did not open' }
                $result.PanelOpen = Get-WindowSample $p
                [AshlarProbe]::ClickTray($p.Id)
                Start-Sleep -Milliseconds 500
                if ([AshlarProbe]::PanelVisible($p.Id)) { throw 'Tray panel did not close' }
                $result.PanelClosed = Get-WindowSample $p
            }
            if ($CheckWindow) { $result.BeforeOpen = Get-WindowSample $p }
            for ($cycle = 0; $CheckWindow -and $cycle -lt $Cycles; $cycle++) {
                $null = Invoke-AshlarCommand 'show'
                $watch.Restart()
                do {
                    Start-Sleep -Milliseconds 50
                    $main = Get-ProbeWindow
                } while (!$p.HasExited -and ![AshlarProbe]::IsWindowVisible($main) -and $watch.Elapsed.TotalSeconds -lt 8)
                if (![AshlarProbe]::IsWindowVisible($main)) { throw 'The window did not become visible' }
                Start-Sleep -Seconds 2
                if (![AshlarProbe]::IsWindowVisible($main)) { throw 'The window closed before the open sample' }
                $opened = Get-WindowSample $p
                $null = Invoke-AshlarCommand 'hide'
                Start-Sleep -Seconds 3
                if ($p.HasExited -or (Get-ProbeWindow) -ne [IntPtr]::Zero) { throw 'The window was not released on hide' }
                if ((Invoke-AshlarCommand 'list') -notmatch 'brightness=') { throw 'The tray no longer answers commands' }
                $hidden = Get-WindowSample $p
                if ($hidden.Processes -ne 1) { throw 'A helper is still running after hide' }
                $cyclesMiB += $hidden.WorkingSetMiB
                $cyclesPrivate += $hidden.PrivateMiB
                $samples += [pscustomobject]@{
                    Cycle = $cycle + 1
                    Open = $opened
                    Hidden = $hidden
                    ReleasedPrivateMiB = [Math]::Round($opened.PrivateMiB - $hidden.PrivateMiB, 2)
                }
            }
            if ($CheckWindow) {
                $result.CycleWorkingSetMiB = $cyclesMiB
                $result.CyclePrivateMiB = $cyclesPrivate
                $result.WindowSamples = $samples
                $result.MinReleasedPrivateMiB = ($samples.ReleasedPrivateMiB | Measure-Object -Minimum).Minimum
                $result.AfterSeconds = $AfterSeconds
                $peak = ($cyclesMiB | Measure-Object -Maximum).Maximum
                $idle = @()
                for ($s = 0; $s -lt $AfterSeconds; $s++) {
                    Start-Sleep -Seconds 1
                    $p.Refresh()
                    if ($p.HasExited) { throw 'The tray exited during the idle sample' }
                    if (@(Get-ProbeProcesses).Count -ne 1) { throw 'Unexpected extra process while idle' }
                    $peak = [Math]::Max($peak, $p.WorkingSet64 / 1MB)
                    if (($s + 1) % 5 -eq 0 -or $s + 1 -eq $AfterSeconds) {
                        $idle += [pscustomobject]@{
                            SecondsAfterHide = $s + 4
                            WorkingSetMiB = [Math]::Round($p.WorkingSet64 / 1MB, 2)
                            PrivateMiB = [Math]::Round($p.PrivateMemorySize64 / 1MB, 2)
                        }
                    }
                }
                $result.IdleSamples = $idle
                $result.Final = Get-WindowSample $p
                $result.AfterHidePeakMiB = [Math]::Round($peak, 2)
                $result.AfterHideWorkingSetMiB = [Math]::Round($p.WorkingSet64 / 1MB, 2)
                $result.AfterHidePrivateMiB = [Math]::Round($p.PrivateMemorySize64 / 1MB, 2)
            }
            [pscustomobject]$result
            if ($CheckWindow -and $MaxAfterHideMiB -gt 0 -and $result.AfterHidePeakMiB -ge $MaxAfterHideMiB) {
                throw "Sampled working set reached $($result.AfterHidePeakMiB) MiB after hide. Expected below $MaxAfterHideMiB MiB."
            }
            if ($MaxFinalPrivateMiB -gt 0 -and $result.AfterHidePrivateMiB -ge $MaxFinalPrivateMiB) {
                throw "Final private commit was $($result.AfterHidePrivateMiB) MiB. Expected below $MaxFinalPrivateMiB MiB."
            }
            if ($MinReleasedPrivateMiB -gt 0 -and $result.MinReleasedPrivateMiB -lt $MinReleasedPrivateMiB) {
                throw "Smallest private commit drop was $($result.MinReleasedPrivateMiB) MiB. Expected at least $MinReleasedPrivateMiB MiB."
            }
        } finally {
            [AshlarProbe]::Close($p.Id)
            if (!$p.WaitForExit(5000)) { $p.Kill(); $p.WaitForExit(); throw 'Benchmark copy failed to close normally' }
        }
    }
} finally {
    foreach ($file in 'AshlarDisplay.exe', 'settings.ini') {
        $path = Join-Path $dir $file
        if (Test-Path -LiteralPath $path -PathType Leaf) { Remove-Item -LiteralPath $path }
    }
    if (!(Get-ChildItem -LiteralPath $dir -Force)) { Remove-Item -LiteralPath $dir }
}
