# Builds the distribution plugin and packs the GameBanana ZIP (mod manager layout: hit-notifications/...).
#   tools/package.ps1 -Version 1.0.1-rc.1
# Only the plugin, the readmes, the changelog and MKW Recomp's plugin header license: no dev tools, test mods, logs,
# saves or game files.
param([Parameter(Mandatory)][string]$Version)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$src = Get-Content (Join-Path $root 'src\hit_notifications.c') -Raw
if ($src -notmatch "#define HN_VERSION `"$([regex]::Escape($Version))`"") { throw "HN_VERSION is not $Version" }
& (Join-Path $PSScriptRoot 'build.ps1')
if ($LASTEXITCODE) { throw 'build failed' }
$stage = Join-Path $root 'build\stage'
Remove-Item -Recurse -Force $stage -ErrorAction SilentlyContinue
$mod = Join-Path $stage 'hit-notifications'
New-Item -ItemType Directory -Force (Join-Path $mod 'plugin') | Out-Null
Copy-Item (Join-Path $root 'build\mod\hit-notifications\plugin\hit-notifications.dll') (Join-Path $mod 'plugin')
foreach ($f in 'README.txt', 'LEEME.txt', 'CHANGELOG.txt') { Copy-Item (Join-Path $root "package\$f") $mod }
Copy-Item (Join-Path $root 'include\LICENSE-mkw-recomp.txt') (Join-Path $mod 'MKW-Recomp-LICENSE.txt')
$dist = Join-Path $root 'dist'
New-Item -ItemType Directory -Force $dist | Out-Null
$zip = Join-Path $dist "hit-notifications-everywhere-$Version-world-1.8.0-1.9.0-win-x64.zip"
Remove-Item $zip -ErrorAction SilentlyContinue
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$z = [IO.Compression.ZipFile]::Open($zip, 'Create')
try {
    foreach ($f in Get-ChildItem $mod -Recurse -File) {
        $name = 'hit-notifications/' + $f.FullName.Substring($mod.Length + 1).Replace('\', '/')   # forward slashes
        [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($z, $f.FullName, $name, 'Optimal') | Out-Null
    }
} finally { $z.Dispose() }
Get-FileHash $zip -Algorithm SHA256 | ForEach-Object { "$($_.Hash)  $(Split-Path -Leaf $zip)" }
$zip
