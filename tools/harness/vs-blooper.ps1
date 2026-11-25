# Title -> VS with custom items = only the Blooper (grid order of MKW 1.8.0), then starts the race.
param([int]$Boot = 42)
$c = Join-Path $PSScriptRoot 'ctl.ps1'; $k = Join-Path $PSScriptRoot 'keys.ps1'
Start-Sleep -Seconds $Boot
& $c "press 1 L 10" "press 1 R 10"; Start-Sleep 4
& $c "press 1 A 6"; Start-Sleep 3
& $k -Seq "DOWN DOWN DOWN" -Gap 400
foreach ($i in 1..3) { & $c "press 1 A 6"; Start-Sleep 3 }
& $k -Seq "DOWN DOWN A" -Gap 500; Start-Sleep 2.5
& $k -Seq "UP RIGHT A UP UP LEFT LEFT LEFT LEFT A DOWN DOWN DOWN A" -Gap 450; Start-Sleep 2.5
& $c "press 1 A 6"; Start-Sleep 3
foreach ($i in 1..3) { & $c "press 1 A 6"; Start-Sleep 4 }
