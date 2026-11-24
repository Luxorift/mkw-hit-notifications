# Drives player 1 and screenshots shortly after each new log line matching Pattern.
param([string]$Pattern = 'notice: ', [int]$Seconds = 120, [string]$Shots, [int]$MaxShots = 8, [switch]$NoDrive)
$c = Join-Path $PSScriptRoot 'ctl.ps1'
$step = Join-Path $PSScriptRoot 'step.ps1'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$log = Join-Path $root 'testinstall\logs\mkw.log'
New-Item -ItemType Directory -Force -Path $Shots | Out-Null
$seen = @(Select-String -Path $log -Pattern $Pattern).Count
$end = (Get-Date).AddSeconds($Seconds)
$k = 0; $n = 0; $next = Get-Date
while ((Get-Date) -lt $end -and $n -lt $MaxShots) {
    if (-not $NoDrive -and (Get-Date) -ge $next) {
        $turn = @('LEFT', 'RIGHT')[$k % 2]; $k++
        & $c "press 1 A 300" "press 1 L 10" "press 1 $turn 40"
        $next = (Get-Date).AddSeconds(5)
    }
    $hits = @(Select-String -Path $log -Pattern $Pattern)
    if ($hits.Count -gt $seen) {
        $line = $hits[$hits.Count - 1].Line
        $seen = $hits.Count
        $n++
        Start-Sleep -Milliseconds 350
        & $step -Shot (Join-Path $Shots ("hit-{0:d2}a.png" -f $n)) | Out-Null
        "$n : $line"
    }
    Start-Sleep -Milliseconds 150
}
