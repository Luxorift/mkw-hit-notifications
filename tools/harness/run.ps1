# Starts the isolated test install (testinstall/) with --play, logs to runs/<Name>.log, kills it after KillAfter s.
# Never points at the user's playable install.
param([string]$Name = 'run', [int]$KillAfter = 120, [string[]]$Set = @(), [string]$Mods = '', [string]$Game = 'testinstall')   # -Game testinstall-180: the 1.8.0 copy
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$game = Join-Path $root $Game
if (-not (Test-Path (Join-Path $game 'mkw.exe'))) { throw "no test install at $game" }
if ($game -like 'D:\Juegos*') { throw 'refusing to run the playable install' }
$runs = Join-Path $root 'runs'
New-Item -ItemType Directory -Force -Path $runs | Out-Null
Get-Process mkw -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$game*" } | Stop-Process -Force
$t = (Get-Date).AddSeconds(20)
while ((Get-Process mkw -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$game*" }) -and (Get-Date) -lt $t) { Start-Sleep -Milliseconds 300 }
Start-Sleep -Milliseconds 800   # the instance lock and the control pipe go with the process
$env:MKW_CTL = 'mkwctl'
foreach ($kv in $Set) { $k, $v = $kv -split '=', 2; Set-Item -Path "env:$k" -Value $v }
$ctl = Join-Path $game 'mkwctl.ctl'
if (Test-Path $ctl) { Remove-Item $ctl }
$args = @('--play')
if ($Mods) { foreach ($m in $Mods -split ',') { $args += @('--mod', $m) } }
$p = Start-Process -FilePath (Join-Path $game 'mkw.exe') -ArgumentList $args -WorkingDirectory $game -PassThru
"pid $($p.Id)"
$deadline = (Get-Date).AddSeconds($KillAfter)
while (-not $p.HasExited -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 500 }
if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force; 'killed' } else { "exited $($p.ExitCode)" }
Start-Sleep -Milliseconds 500
Copy-Item (Join-Path $game 'logs\mkw.log') (Join-Path $runs "$Name.log") -Force
"log runs\$Name.log"
