# One harness step: optional control lines, optional wait in seconds, then a screenshot of the presented frame.
# Waits until the screenshot file exists (max 20 s) and prints its path.
param([string[]]$Send = @(), [double]$Wait = 0, [string]$Shot = '')
$ctl = Join-Path $PSScriptRoot 'ctl.ps1'
if ($Send.Count) { & $ctl @Send }
if ($Wait -gt 0) { Start-Sleep -Milliseconds ([int]($Wait * 1000)) }
if ($Shot) {
    if (Test-Path $Shot) { Remove-Item $Shot }
    & $ctl "screen $Shot"
    $t = (Get-Date).AddSeconds(20)
    while (-not (Test-Path $Shot) -and (Get-Date) -lt $t) { Start-Sleep -Milliseconds 200 }
    if (Test-Path $Shot) { $Shot } else { 'no shot' }
}
