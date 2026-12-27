# Measure the installed configuration, including its plugins and window renderer.
# Requires a running instance. Leaves the app in the tray.
param(
    [string]$Exe = "$PSScriptRoot\..\ashlardisplay.exe",
    [ValidateRange(3,120)][int]$Seconds = 15
)
$ErrorActionPreference = 'Stop'
$bin = (Resolve-Path -LiteralPath $Exe).Path
function Get-AshlarProcesses {
    Get-Process -Name ([IO.Path]::GetFileNameWithoutExtension($bin)) | Where-Object Path -eq $bin
}
function Measure-AshlarIdle([string]$Mode) {
    $procs = @(Get-AshlarProcesses)
    $expected = if ($Mode -eq 'show') { 2 } else { 1 }
    if ($procs.Count -ne $expected) { throw "Unexpected process count after $Mode" }
    $ids = $procs.Id -join '|'
    $initial = ($procs.TotalProcessorTime.TotalMilliseconds | Measure-Object -Sum).Sum
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $ws = @()
    $engines = 0
    $samples = @(Get-Counter '\GPU Engine(*)\Utilization Percentage' -SampleInterval 1 -MaxSamples $Seconds -ErrorAction SilentlyContinue |
        ForEach-Object {
            if (!$_.CounterSamples.Count) { throw 'GPU engine counters unavailable' }
            $matching = @($_.CounterSamples | Where-Object InstanceName -Match "^pid_($ids)_")
            $engines = [Math]::Max($engines, $matching.Count)
            foreach ($proc in $procs) {
                $proc.Refresh()
                if ($proc.HasExited) { throw 'Process exited during sampling' }
            }
            $ws += ($procs.WorkingSet64 | Measure-Object -Sum).Sum / 1MB
            [double](($matching | Measure-Object CookedValue -Sum).Sum)
        })
    $elapsed = $clock.Elapsed.TotalMilliseconds
    if ($samples.Count -ne $Seconds) { throw 'Incomplete GPU counter samples' }
    $cpu = ($procs.TotalProcessorTime.TotalMilliseconds | Measure-Object -Sum).Sum - $initial
    [pscustomobject]@{
        Mode = $Mode
        Pids = $ids
        ElapsedSeconds = [math]::Round($elapsed / 1000, 2)
        CpuTotalPct = [math]::Round(100 * $cpu / $elapsed / [Environment]::ProcessorCount, 4)
        GpuEngineCount = $engines
        GpuEngineSumAvgPct = [math]::Round(($samples | Measure-Object -Average).Average, 4)
        GpuSamples = $samples.Count
        WorkingSetAvgMiB = [math]::Round(($ws | Measure-Object -Average).Average, 2)
        WorkingSetPeakMiB = [math]::Round(($ws | Measure-Object -Maximum).Maximum, 2)
        PrivateCommitMiB = [math]::Round(($procs.PrivateMemorySize64 | Measure-Object -Sum).Sum / 1MB, 2)
    }
}
if (!(Get-AshlarProcesses)) { throw 'Start AshlarDisplay first' }
try {
    & $bin show | Out-Null
    Start-Sleep 6
    Measure-AshlarIdle show
} finally {
    & $bin hide | Out-Null
}
Start-Sleep 4
Measure-AshlarIdle hide
