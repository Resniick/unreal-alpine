# Runs one of the Python scripts inside a windowless Unreal Editor.  Tools\ue-python.ps1 Tools\Bake\import_assets.py
param([string]$Script, [int]$TimeoutSec = 560, [string]$Extra = '')
. "$PSScriptRoot\engine.ps1"
$root = Split-Path $PSScriptRoot
$log = Join-Path $root ("Saved\Logs\" + [IO.Path]::GetFileNameWithoutExtension($Script) + '.log')
$full = (Resolve-Path (Join-Path $root $Script)).Path -replace '\\', '/'
$p = Start-Process "$ue\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" -PassThru -WindowStyle Hidden -ArgumentList "`"$root\Alpine.uproject`" -run=pythonscript `"-script=$full`" -unattended -nosound -nosplash -nop4 -AllowCommandletRendering `"-ini:Engine:[DevOptions.Shaders]:NumUnusedShaderCompilingThreads=8,[DevOptions.Shaders]:PercentageUnusedShaderCompilingThreads=67`" $Extra `"-abslog=$log`""
$null = $p.Handle
if (-not $p.WaitForExit($TimeoutSec * 1000)) { $p.Kill(); "TIMED OUT after $TimeoutSec s" }
Get-Content $log | ForEach-Object { $_ -replace '^\[[^\]]*\]\[[^\]]*\]', '' } | Where-Object { $_ -cmatch '^LogPython: (ALPINE|Error|Warning)|^LogMaterial: (Error|Warning)|appError|Assertion failed|^LogInterchange\w*: (Error|Warning)|^LogAlpine|Fatal error' } | Select-Object -First 160
"exit $($p.ExitCode)"
