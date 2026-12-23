# Compiles the game. Close the Unreal Editor first.
param([string]$Target = 'AlpineEditor', [string]$Config = 'Development')
. "$PSScriptRoot\engine.ps1"
$proj = Join-Path (Split-Path $PSScriptRoot) 'Alpine.uproject'
& "$ue\Engine\Build\BatchFiles\Build.bat" $Target Win64 $Config "-Project=$proj" -WaitMutex -NoHotReloadFromIDE |
  Where-Object { $_ -match 'error|warning|Result:|Total time|fatal|unresolved' }
exit $LASTEXITCODE
