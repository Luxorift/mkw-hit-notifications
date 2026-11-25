# Builds and tests the plugin with the zig compiler that MKW Recomp installs (setup/zig).
#   tools/build.ps1                  unit tests + build/mod/hit-notifications
#   tools/build.ps1 -Install         also copies the mod into testinstall/mods (never the playable install)
#   tools/build.ps1 -Dev             development switches (demo, mirror, research, log level 2)
#   tools/build.ps1 -Zig PATH        another zig.exe
param([switch]$Install, [switch]$Dev, [string]$Zig = 'D:\Juegos\mkw-recomp\setup\zig\zig.exe')
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root 'build'
$mod = Join-Path $build 'mod\hit-notifications'
New-Item -ItemType Directory -Force -Path (Join-Path $mod 'plugin') | Out-Null
$common = @('cc', '-target', 'x86_64-windows-gnu', '-std=c17', '-O2', '-Wall', '-Wextra', '-Werror')

$test = Join-Path $build 'test_hn_events.exe'
& $Zig @common -I "$root\src" "$root\src\hn_events.c" "$root\tests\test_hn_events.c" -o $test
if ($LASTEXITCODE) { throw 'unit tests did not build' }
& $test
if ($LASTEXITCODE) { throw 'unit tests failed' }

$dll = Join-Path $mod 'plugin\hit-notifications.dll'
$defs = @(); if ($Dev) { $defs = @("-DHN_DEV") }
& $Zig @common @defs -shared -I "$root\include" -I "$root\src" "$root\src\hit_notifications.c" "$root\src\hn_events.c" -o $dll
if ($LASTEXITCODE) { throw 'plugin did not build' }
Remove-Item -ErrorAction SilentlyContinue (Join-Path $mod 'plugin\*.pdb'), (Join-Path $mod 'plugin\*.lib')
"built $dll"

if ($Install) {
    $target = Join-Path $root 'testinstall\mods\hit-notifications'
    if ($target -like 'D:\Juegos*') { throw 'refusing to touch the playable install' }
    New-Item -ItemType Directory -Force -Path (Join-Path $target 'plugin') | Out-Null
    Copy-Item $dll (Join-Path $target 'plugin') -Force
    "installed in $target"
}
