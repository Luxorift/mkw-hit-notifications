# Single-player VS from the title screen of a fresh session: assists on (player 1 starts No/No/No), CPU hard, custom
# items given as a key sequence run from the grid's "Listo" button, then the race starts (autorace.ps1 continues).
#   vs1p.ps1 -Shots DIR [-Grid "UP RIGHT A ..."]   default grid: green and red shells, food, Kamek
param([int]$Boot = 60, [string]$Shots,
      [string]$Grid = 'UP RIGHT A UP A RIGHT A UP UP UP LEFT LEFT A LEFT LEFT A DOWN DOWN DOWN DOWN DOWN')
$c = Join-Path $PSScriptRoot 'ctl.ps1'; $k = Join-Path $PSScriptRoot 'keys.ps1'; $st = Join-Path $PSScriptRoot 'step.ps1'
function P([string]$b, [int]$f = 6, [double]$after = 1.5) { & $c "press 1 $b $f"; Start-Sleep -Milliseconds ([int]($after * 1000)) }
New-Item -ItemType Directory -Force -Path $Shots | Out-Null
Start-Sleep -Seconds $Boot
& $c "press 1 L 10" "press 1 R 10"; Start-Sleep 5
P A 6 3                                   # single player
foreach ($i in 1..3) { P DOWN 4 0.5 }     # VS
P A 6 3; P A 6 3                          # mode, driver
P X 6 22                                  # assists (player 1 ignores changes for a while after opening)
foreach ($key in 'RIGHT', 'DOWN', 'RIGHT', 'DOWN', 'RIGHT') { P $key 10 1.5 }
& $st -Shot (Join-Path $Shots 'assists.png') | Out-Null
P B 6 2; P A 6 3                          # vehicle -> rules
& $k -Seq 'DOWN DOWN DOWN RIGHT RIGHT A' -Gap 700; Start-Sleep 2
& $k -Seq $Grid -Gap 550
& $st -Shot (Join-Path $Shots 'grid.png') | Out-Null
P A 6 3                                   # Listo
