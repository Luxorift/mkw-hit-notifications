# Multiplayer setup with the pad-mirror test mod (every virtual pad follows player 1).
#   -Mode 2 VS, 3 Battle (multiplayer list: GP, Survival, VS, Battle). Stops on the vehicle screen with the assists
#   menu open (screenshot assists-before); the caller toggles what is off (ZR+key: players 2-4 only, ZL+key: player 1).
param([int]$Mode = 2, [int]$Players = 2, [int]$Boot = 42, [string]$Shots)
$c = Join-Path $PSScriptRoot 'ctl.ps1'; $k = Join-Path $PSScriptRoot 'keys.ps1'; $st = Join-Path $PSScriptRoot 'step.ps1'
New-Item -ItemType Directory -Force -Path $Shots | Out-Null
Start-Sleep -Seconds $Boot
& $c "press 1 L 10" "press 1 R 10"; Start-Sleep 4
& $c "press 1 DOWN 4"; Start-Sleep 1
for ($i = 2; $i -lt $Players; $i++) { & $c "press 1 RIGHT 4"; Start-Sleep -Milliseconds 450 }   # 2, 3 or 4 players
& $c "press 1 A 6"; Start-Sleep 3
for ($i = 0; $i -lt $Mode; $i++) { & $c "press 1 DOWN 4"; Start-Sleep -Milliseconds 450 }
& $c "press 1 A 6"; Start-Sleep 3          # mode
& $c "press 1 A 6"; Start-Sleep 3          # drivers (all panels)
& $c "press 1 X 6"; Start-Sleep 3          # assists menu in every panel
& $st -Shot (Join-Path $Shots 'assists-before.png') | Out-Null
# Assists: player 1 starts No/No/No, guests Si/No/No (MKW 1.8.0 defaults, reset every session).
$r = Join-Path $PSScriptRoot 'route.ps1'
# player 1 ignores value changes for a few seconds after the menu opens: wait, then LCLICK held 40 frames, the key
# 10 frames, 1.5 s apart
Start-Sleep 8
foreach ($k in 'RIGHT','DOWN','RIGHT','DOWN','RIGHT') { & $c "press 1 LCLICK 40"; Start-Sleep -Milliseconds 150; & $c "press 1 $k 10"; Start-Sleep 1.5 }
foreach ($k in 'DOWN','RIGHT','DOWN','RIGHT') { & $r $k others }
Start-Sleep 1
& $st -Shot (Join-Path $Shots 'assists-after.png') | Out-Null
