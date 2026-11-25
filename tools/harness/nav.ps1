# Drives the test game from the title screen into a mode (single player). Mode index on the
# single-player list: 0 Grand Prix, 1 Survival, 2 Time Trial, 3 VS Race, 4 Battle.
param([int]$Mode = 4, [int]$Boot = 35, [int]$Drive = 60, [string]$Shots = '', [int]$CpuDown = 0, [int]$CpuRight = 0)
$c = Join-Path $PSScriptRoot 'ctl.ps1'
function P([string]$b, [int]$f = 6, [double]$after = 1.5) { & $c "press 1 $b $f"; Start-Sleep -Milliseconds ([int]($after * 1000)) }
function Shot([string]$n) { if ($Shots) { & (Join-Path $PSScriptRoot 'step.ps1') -Shot (Join-Path $Shots "$n.png") | Out-Null } }
Start-Sleep -Seconds $Boot
& $c "press 1 L 10" "press 1 R 10"; Start-Sleep 4
P A 6 3
for ($i = 0; $i -lt $Mode; $i++) { P DOWN 4 0.4 }
P A 6 3          # mode
P A 6 3          # driver
Shot 'nav-vehicle'
P A 6 3          # vehicle
Shot 'nav-rules'
for ($i = 0; $i -lt $CpuDown; $i++) { P DOWN 4 0.5 }
for ($i = 0; $i -lt $CpuRight; $i++) { P RIGHT 4 0.5 }
Shot 'nav-rules2'
P A 6 3          # rules
P A 6 4          # course / cup
P A 6 4          # ready
P A 6 3
Shot 'nav-start'
$end = (Get-Date).AddSeconds($Drive)
$k = 0
while ((Get-Date) -lt $end) {
    & $c "press 1 A 300" "press 1 L 10"
    if (($k % 6) -eq 5) { Shot ("drive-{0:d2}" -f $k) }
    $k++
    Start-Sleep -Milliseconds 5000
}
Shot 'nav-end'
