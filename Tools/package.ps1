# Makes a stand-alone Windows game in Packaged\Windows.  Tools\package.ps1 [-Config Shipping] [-SkipCook]
param([string]$Config = 'Shipping', [switch]$SkipCook)
. "$PSScriptRoot\engine.ps1"
$root = Split-Path $PSScriptRoot
$cook = if ($SkipCook) { '-skipcook' } else { '-cook' }
$log = "$root\Saved\Logs\package.log"
# Few shader helpers, so 16 GB of memory is enough.
$few = '-ini:Engine:[DevOptions.Shaders]:NumUnusedShaderCompilingThreads=8,[DevOptions.Shaders]:PercentageUnusedShaderCompilingThreads=67'
& "$ue\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$root\Alpine.uproject" -noP4 -platform=Win64 "-clientconfig=$Config" -build $cook -stage -pak -iostore -compressed -prereqs -archive "-archivedirectory=$root\Packaged" -utf8output -unattended "-AdditionalCookerOptions=$few" *> $log
$code = $LASTEXITCODE
Get-Content $log | Where-Object { $_ -match 'LogAlpine|Error: |ERROR|BUILD SUCCESSFUL|BUILD FAILED|Success - |Failure - ' } | Select-Object -Unique -Last 25
"exit $code"
exit $code
