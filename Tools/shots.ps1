# Lets the autopilot ski a track off screen and saves pictures to Saved\Shots.
#   Tools\shots.ps1 -Track Sonnenhang -At '4,10,20'        a race
#   Tools\shots.ps1 -Track Adlerhorst -At '6,20' -Menu     the menu with its demo skier
#   Tools\shots.ps1 -Menu -At '3,9' -Keys '1:Down,4:Enter'   press keys, see AlpineCapture.h
param([string]$Track = 'Sonnenhang', [string]$At = '4,10,20', [int]$Camera = 0, [switch]$Menu, [string]$Name = '', [string]$Extra = '', [string]$Keys = '', [int]$TimeoutSec = 240, [int]$W = 1600, [int]$H = 900)
. "$PSScriptRoot\engine.ps1"
$root = Split-Path $PSScriptRoot
$dir = "$root\Saved\Shots"
if (-not $Name) { $Name = if ($Menu) { "$Track-menu" } else { $Track } }
New-Item -ItemType Directory -Force $dir | Out-Null
Get-ChildItem $dir -Filter "$Name-*.png" | Remove-Item
$log = "$root\Saved\Logs\shots-$Name.log"
$auto = if ($Menu) { '' } else { '-AlpineAuto' }
if ($Keys) { $auto += " -AlpineKeys=$Keys" }
$p = Start-Process "$ue\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" -PassThru -WindowStyle Hidden -ArgumentList "`"$root\Alpine.uproject`" /Game/Alpine/Maps/L_$Track -game -RenderOffscreen -windowed -ResX=$W -ResY=$H -ForceRes -unattended -nosplash -nosound $auto -AlpineShots=$At `"-AlpineShotPrefix=$($dir -replace '\\','/')/$Name-`" -AlpineCamera=$Camera `"-ini:Engine:[DevOptions.Shaders]:NumUnusedShaderCompilingThreads=8,[DevOptions.Shaders]:NumUnusedShaderCompilingThreadsDuringGame=8,[DevOptions.Shaders]:PercentageUnusedShaderCompilingThreads=67`" $Extra `"-abslog=$log`""
$null = $p.Handle
if (-not $p.WaitForExit($TimeoutSec * 1000)) { $p.Kill(); "TIMED OUT after $TimeoutSec s" }
Get-Content $log | ForEach-Object { $_ -replace '^\[[^\]]*\]\[[^\]]*\]', '' } | Where-Object { $_ -cmatch '^LogAlpine|Error: |Assertion failed|Fatal error|^LogMaterial: Warning' } | Select-Object -First 60
Get-ChildItem $dir -Filter "$Name-*.png" | ForEach-Object { $_.FullName }
"exit $($p.ExitCode)"
