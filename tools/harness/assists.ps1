# On the vehicle screen: opens Ajustes/Controles (X), turns Smart Steering, Auto-accelerate and Auto-items ON when
# they are off (checked from screenshots is up to the caller), closes the menu. Toggles each row once.
param([string]$Shot = '')
$k = Join-Path $PSScriptRoot 'keys.ps1'
& (Join-Path $PSScriptRoot 'ctl.ps1') "press 1 X 6"; Start-Sleep 3
& $k -Seq "RIGHT DOWN RIGHT DOWN RIGHT" -Gap 600 -Shot $Shot
