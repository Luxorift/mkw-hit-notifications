# Keeps player 1 accelerating, steering a little and using items for Seconds.
param([int]$Seconds = 120, [int]$Player = 1, [int]$Idle = 0)   # Idle: seconds standing still first (falls back: back-of-the-pack items such as food)
if ($Idle -gt 0) { Start-Sleep -Seconds $Idle }
$c = Join-Path $PSScriptRoot 'ctl.ps1'
$end = (Get-Date).AddSeconds($Seconds)
$k = 0
while ((Get-Date) -lt $end) {
    $turn = @('LEFT', 'RIGHT')[$k % 2]
    & $c "press $Player A 300" "press $Player L 10" "press $Player $turn 40"
    $k++
    Start-Sleep -Milliseconds 5000
}
