# Used by the other scripts. Sets $ue to the Unreal Engine folder, and copies the skier's body from the engine if it is missing.
# Set the environment variable UE_ROOT to use a particular copy of the engine.
$root = Split-Path $PSScriptRoot
$version = (Get-Content "$root\Alpine.uproject" -Raw | ConvertFrom-Json).EngineAssociation
$quiet = @{ ErrorAction = 'SilentlyContinue' }
$places = @($env:UE_ROOT)
$places += (Get-ItemProperty 'HKCU:\Software\Epic Games\Unreal Engine\Builds' @quiet).$version
$places += (Get-ItemProperty "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$version" @quiet).InstalledDirectory
$list = "$env:ProgramData\Epic\UnrealEngineLauncher\LauncherInstalled.dat"
if (Test-Path $list) { $places += (Get-Content $list -Raw | ConvertFrom-Json).InstallationList | Where-Object { $_.AppName -eq "UE_$version" } | ForEach-Object { $_.InstallLocation } }
$places += "$env:ProgramFiles\Epic Games\UE_$version"
$ue = $places | Where-Object { $_ -and (Test-Path "$_\Engine\Build\BatchFiles\Build.bat") } | Select-Object -First 1
if (-not $ue) { throw "Unreal Engine $version was not found. Install it, or set the environment variable UE_ROOT to its folder." }

# The body is Epic's mannequin. It comes with the engine, so it is not stored in this repository.
$body = "$root\Content\Characters\Mannequins"
if (-not (Test-Path "$body\Meshes\SKM_Manny_Simple.uasset")) {
  $from = "$ue\Templates\TemplateResources\High\Characters\Content\Mannequins"
  if (-not (Test-Path $from)) { throw "The mannequin is missing from the engine. Install 'Templates and Feature Packs' for Unreal Engine $version." }
  New-Item -ItemType Directory -Force $body | Out-Null
  'Materials', 'Meshes', 'Rigs', 'Textures' | ForEach-Object { Copy-Item "$from\$_" $body -Recurse -Force }  # not the animations
  Write-Host "Copied the skier's body from the engine."
}
