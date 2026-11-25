# A/B session for performance: title -> single-player Grand Prix (first cup, assists on), then races with A pressed
# every 4 s for Seconds, capturing each plugin notice. Run once with the mod and once without, same everything else.
param([int]$Boot = 55, [int]$Seconds = 300, [string]$Shots)
$c = Join-Path $PSScriptRoot 'ctl.ps1'
function P([string]$b, [int]$f = 6, [double]$after = 1.5) { & $c "press 1 $b $f"; Start-Sleep -Milliseconds ([int]($after * 1000)) }
Start-Sleep -Seconds $Boot
& $c "press 1 L 10" "press 1 R 10"; Start-Sleep 4
P A 6 3          # single player
P A 6 3          # Grand Prix
P A 6 3          # driver
P X 6 10         # assists menu (player 1 ignores changes for a few seconds after it opens)
foreach ($k in 'RIGHT', 'DOWN', 'RIGHT', 'DOWN', 'RIGHT') { P $k 10 1.5 }
& (Join-Path $PSScriptRoot 'step.ps1') -Shot (Join-Path $Shots 'assists.png') | Out-Null
P B 6 2
P A 6 3          # vehicle
P A 6 3          # rules
P A 6 4          # cup
P A 6 4
& (Join-Path $PSScriptRoot 'autorace.ps1') -Pattern 'notice: (TOMA|AY)' -Seconds $Seconds -MaxShots 6 -Shots $Shots
