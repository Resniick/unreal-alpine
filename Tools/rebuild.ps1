# Everything after a code or art change, one heavy step at a time: compile, materials, bake.  Tools\rebuild.ps1 [-Tracks Sonnenhang] [-KeepMeshes] [-SkipMaterials]
param([string]$Tracks = '', [switch]$KeepMeshes, [switch]$SkipMaterials, [switch]$SkipCode)
$run = { param($File, $More) & powershell -ExecutionPolicy Bypass -File "$PSScriptRoot\$File" @More }
if (-not $SkipCode) { & $run 'build.ps1' @() | Select-Object -Unique | ForEach-Object { $_ -replace '^.*?\\Source\\', '' }; if ($LASTEXITCODE -ne 0) { exit 1 } }
if (-not $SkipMaterials) { $env:ALPINE_ONLY = 'materials'; & $run 'ue-python.ps1' @('Tools\Bake\import_assets.py', '-TimeoutSec', '300') | Where-Object { $_ -notmatch 'ALPINE material|exit 0' }; Remove-Item Env:ALPINE_ONLY }
$env:ALPINE_TRACKS = $Tracks; $env:ALPINE_KEEP_MESHES = if ($KeepMeshes) { '1' } else { '' }
& $run 'ue-python.ps1' @('Tools\Bake\make_levels.py', '-TimeoutSec', '400') | Where-Object { $_ -notmatch ' course |exit 0' }
Remove-Item Env:ALPINE_TRACKS, Env:ALPINE_KEEP_MESHES -ErrorAction SilentlyContinue
