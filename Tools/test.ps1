# Runs the automated tests without opening a window. -Filter narrows them, e.g. Alpine.Sim
param([string]$Filter = 'Alpine')
. "$PSScriptRoot\engine.ps1"
$root = Split-Path $PSScriptRoot
$log = Join-Path $root 'Saved\Logs\Tests.log'
$p = Start-Process "$ue\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" -PassThru -WindowStyle Hidden -ArgumentList "`"$root\Alpine.uproject`" `"-ExecCmds=Automation RunTests $Filter;Quit`" -unattended -nullrhi -nosound -nosplash -nop4 `"-abslog=$log`""
if (-not $p.WaitForExit(150000)) { $p.Kill(); 'TIMED OUT after 150 s' }
$lines = Get-Content $log | ForEach-Object { $_ -replace '^\[[^\]]*\]\[[^\]]*\]', '' }
$lines | Where-Object { $_ -match 'LogAutomationController: (Error|Warning)|LogAutomationController: .*(km/h|points|cm/s)|LogAutomationController: .*Result=\{(?!Success)|appError|Assertion failed' } | Select-Object -Unique -First 70
$pass = @($lines | Where-Object { $_ -match 'Test Completed\. Result=\{Success' }).Count
$fail = @($lines | Where-Object { $_ -match 'Test Completed\. Result=\{Fail' }).Count
"passed $pass, failed $fail"
if ($fail -or -not $pass) { exit 1 }
