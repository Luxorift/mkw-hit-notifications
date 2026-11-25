# Multiplayer VS from the title (needs MKW_VIRTUAL_PADS and MKW_HIT_NOTIFICATIONS_MIRROR=1 so player 1 drives all).
param([int]$Boot = 40)
$c = Join-Path $PSScriptRoot 'ctl.ps1'
$k = Join-Path $PSScriptRoot 'keys.ps1'
Start-Sleep -Seconds $Boot
& $c "press 1 L 10" "press 1 R 10"; Start-Sleep 4
& $c "press 1 DOWN 4"; Start-Sleep 1; & $c "press 1 A 6"; Start-Sleep 3
& $k -Seq "DOWN DOWN A" -Gap 500; Start-Sleep 3
& $c "press 1 A 6"; Start-Sleep 3   # drivers
& $c "press 1 A 6"; Start-Sleep 3   # vehicles
& $c "press 1 A 6"; Start-Sleep 3   # rules (opens whatever row the cursor is on)
& $c "press 1 A 6"; Start-Sleep 2   # closes it again if it was the item grid
& $k -Seq "UP UP A" -Gap 500; Start-Sleep 3
foreach ($i in 1..3) { & $c "press 1 A 6"; Start-Sleep 4 }
