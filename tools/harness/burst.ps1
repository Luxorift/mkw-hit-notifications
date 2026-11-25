# Waits for the next log line matching Pattern, then screenshots at each delay (ms after the line) and crops Rect.
param([string]$Pattern = 'notice: ', [int[]]$At = @(400, 1200, 2500), [string]$Shots, [int[]]$Rect = @(100, 150, 700, 420), [int]$Timeout = 30)
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$log = Join-Path $root 'testinstall\logs\mkw.log'
$step = Join-Path $PSScriptRoot 'step.ps1'
$ctl = Join-Path $PSScriptRoot 'ctl.ps1'
New-Item -ItemType Directory -Force -Path $Shots | Out-Null
Add-Type -AssemblyName System.Drawing
$seen = @(Select-String -Path $log -Pattern $Pattern).Count
$end = (Get-Date).AddSeconds($Timeout)
while ((Get-Date) -lt $end) {
    $hits = @(Select-String -Path $log -Pattern $Pattern)
    if ($hits.Count -gt $seen) { break }
    Start-Sleep -Milliseconds 50
}
$t0 = Get-Date
$line = $hits[$hits.Count - 1].Line
$files = @()
foreach ($ms in $At) {
    $wait = $ms - ((Get-Date) - $t0).TotalMilliseconds
    if ($wait -gt 0) { Start-Sleep -Milliseconds ([int]$wait) }
    $f = Join-Path $Shots ("t{0:d4}.png" -f $ms)
    if (Test-Path $f) { Remove-Item $f }
    & $ctl "screen $f"
    $files += $f
}
foreach ($f in $files) {
    $deadline = (Get-Date).AddSeconds(10)
    while (-not (Test-Path $f) -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 100 }
    Start-Sleep -Milliseconds 200
    $b = [System.Drawing.Bitmap]::FromFile($f)
    $r = New-Object System.Drawing.Rectangle $Rect[0], $Rect[1], $Rect[2], $Rect[3]
    $c = $b.Clone($r, $b.PixelFormat)
    $c.Save(($f -replace '\.png$', '-crop.png'))
    $b.Dispose(); $c.Dispose()
}
$line
