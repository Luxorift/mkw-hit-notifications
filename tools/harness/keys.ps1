# Sends a sequence of short presses to player 1 ("UP UP A RIGHT"), then optionally a screenshot.
param([string]$Seq, [string]$Shot = '', [int]$Gap = 450, [int]$Player = 1)
$c = Join-Path $PSScriptRoot 'ctl.ps1'
foreach ($k in ($Seq -split '\s+' | Where-Object { $_ })) { & $c "press $Player $k 4"; Start-Sleep -Milliseconds $Gap }
if ($Shot) { Start-Sleep -Milliseconds 400; & (Join-Path $PSScriptRoot 'step.ps1') -Shot $Shot }
