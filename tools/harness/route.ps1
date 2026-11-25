# One key for a subset of players through pad-mirror: -To p1 (LCLICK held) or -To others (RCLICK held) or -To all.
param([string]$Key, [ValidateSet('all','p1','others')][string]$To = 'all')
$c = Join-Path $PSScriptRoot 'ctl.ps1'
if ($To -eq 'p1') { & $c "press 1 LCLICK 30" } elseif ($To -eq 'others') { & $c "press 1 RCLICK 30" }
Start-Sleep -Milliseconds 120
& $c "press 1 $Key 10"   # 4 frames are sometimes missed by player 1
Start-Sleep -Milliseconds 600
