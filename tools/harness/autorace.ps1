# Keeps a race series going unattended: presses A every few seconds (results, next race, menus) while the assists
# drive, and screenshots each new log line matching Pattern (at Delay ms). Stops after Seconds or MaxShots.
param([string]$Pattern = 'notice: ', [int]$Seconds = 600, [string]$Shots, [int]$MaxShots = 12, [int]$Delay = 900,
      [int]$PressEvery = 4, [int]$Hold = 6)   # Hold: frames A is held (battle has no auto-accelerate)
$c = Join-Path $PSScriptRoot 'ctl.ps1'
$step = Join-Path $PSScriptRoot 'step.ps1'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$log = Join-Path $root 'testinstall\logs\mkw.log'
New-Item -ItemType Directory -Force -Path $Shots | Out-Null
Add-Type -AssemblyName System.Drawing
$seen = @(Select-String -Path $log -Pattern $Pattern).Count
$end = (Get-Date).AddSeconds($Seconds)
$next = Get-Date; $n = 0
while ((Get-Date) -lt $end -and $n -lt $MaxShots) {
    if ((Get-Date) -ge $next) { & $c "press 1 A $Hold" 2>$null; $next = (Get-Date).AddSeconds($PressEvery) }
    $hits = @(Select-String -Path $log -Pattern $Pattern)
    if ($hits.Count -gt $seen) {
        $line = $hits[$hits.Count - 1].Line; $seen = $hits.Count; $n++
        Start-Sleep -Milliseconds $Delay
        $f = Join-Path $Shots ("n{0:d2}.png" -f $n)
        & $step -Shot $f | Out-Null
        if (Test-Path $f) {
            $b = [System.Drawing.Bitmap]::FromFile($f)
            $r = New-Object System.Drawing.Rectangle 100, 150, 700, 420
            $cc = $b.Clone($r, $b.PixelFormat); $cc.Save(($f -replace '\.png$', '-crop.png')); $b.Dispose(); $cc.Dispose()
        }
        "$n : $($line -replace '.*plugin: ','')"
    }
    Start-Sleep -Milliseconds 150
}
