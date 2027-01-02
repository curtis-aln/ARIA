<#
Runs ARIA and reports process CPU, elapsed time, and peak working set on exit.

Usage:
  .\tools\benchmark.ps1
  .\tools\benchmark.ps1 -ExecutablePath .\build\Release\ProjectARIA.exe
#>
[CmdletBinding()]
param(
    [string]$ExecutablePath,
    [ValidateRange(100, 10000)]
    [int]$SampleIntervalMilliseconds = 1000
)

$ErrorActionPreference = 'Stop'
$repositoryRoot = Split-Path -Parent $PSScriptRoot

if ([string]::IsNullOrWhiteSpace($ExecutablePath)) {
    $candidates = @(
        (Join-Path $repositoryRoot 'build\Release\ProjectARIA.exe'),
        (Join-Path $repositoryRoot 'build\validation\Release\ProjectARIA.exe')
    )
    $ExecutablePath = $candidates |
        Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } |
        Select-Object -First 1

    if (-not $ExecutablePath) {
        throw 'ProjectARIA.exe was not found. Build the project or pass -ExecutablePath.'
    }
}

$resolvedExecutable = (Resolve-Path -LiteralPath $ExecutablePath).Path
$workingDirectory = Split-Path -Parent $resolvedExecutable
$logicalProcessorCount = [Environment]::ProcessorCount

$process = Start-Process `
    -FilePath $resolvedExecutable `
    -WorkingDirectory $workingDirectory `
    -NoNewWindow `
    -PassThru

$stopwatch = [System.Diagnostics.Stopwatch]::StartNew()
$lastSampleSeconds = 0.0
$lastCpuSeconds = 0.0
$peakSampleCpuPercent = 0.0
$peakWorkingSetBytes = [long]0

$process.Refresh()
$peakWorkingSetBytes = $process.WorkingSet64
Write-Host "Monitoring $([System.IO.Path]::GetFileName($resolvedExecutable)) (PID $($process.Id)); close the simulation to finish."

while (-not $process.HasExited) {
    Start-Sleep -Milliseconds $SampleIntervalMilliseconds
    $process.Refresh()

    $sampleSeconds = $stopwatch.Elapsed.TotalSeconds
    if ($sampleSeconds -le $lastSampleSeconds) {
        continue
    }

    $cpuSeconds = $process.TotalProcessorTime.TotalSeconds
    $workingSetBytes = $process.WorkingSet64
    if ($workingSetBytes -gt $peakWorkingSetBytes) {
        $peakWorkingSetBytes = $workingSetBytes
    }

    $elapsedSinceSample = $sampleSeconds - $lastSampleSeconds
    $cpuSinceSample = [Math]::Max(0.0, $cpuSeconds - $lastCpuSeconds)
    $sampleCpuPercent = 100.0 * $cpuSinceSample / ($elapsedSinceSample * $logicalProcessorCount)
    $peakSampleCpuPercent = [Math]::Max($peakSampleCpuPercent, $sampleCpuPercent)

    $lastSampleSeconds = $sampleSeconds
    $lastCpuSeconds = $cpuSeconds
}

$process.WaitForExit()
$stopwatch.Stop()
$process.Refresh()

$elapsedSeconds = $stopwatch.Elapsed.TotalSeconds
$totalCpuSeconds = $process.TotalProcessorTime.TotalSeconds
$averageCpuPercent = if ($elapsedSeconds -gt 0) {
    100.0 * $totalCpuSeconds / ($elapsedSeconds * $logicalProcessorCount)
} else {
    0.0
}

Write-Host ''
Write-Host 'ARIA benchmark summary'
Write-Host ('Elapsed: {0:N1} s' -f $elapsedSeconds)
Write-Host ('Process CPU time: {0:N1} s' -f $totalCpuSeconds)
Write-Host ('Average process CPU: {0:N1}% of {1} logical processors' -f $averageCpuPercent, $logicalProcessorCount)
Write-Host ('Peak sampled process CPU: {0:N1}% (sample interval {1} ms)' -f $peakSampleCpuPercent, $SampleIntervalMilliseconds)
Write-Host ('Peak sampled working set: {0:N0} MB' -f ($peakWorkingSetBytes / 1MB))
Write-Host ('Exit code: {0}' -f $process.ExitCode)

$process.Dispose()
