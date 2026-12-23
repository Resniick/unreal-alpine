# Packs the game made by package.ps1 into Packaged\Alpine-Windows.zip, ready to give to players.
param([string]$Config = 'Shipping')
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$game = "$root\Packaged\Windows"; $file = "$root\Packaged\Alpine-Windows.zip"
Copy-Item "$root\Tools\release-readme.txt" "$game\Read me first.txt"
Copy-Item "$root\Content\Slate\Fonts\OFL.txt" "$game\Barlow font licence.txt"

# Unreal writes the folder it was built from into the program. Blank out the name of your user folder, keeping the length the same.
$exe = "$game\Alpine\Binaries\Win64\Alpine-Win64-$Config.exe"
$latin = [Text.Encoding]::GetEncoding(28591); $wide = [Text.Encoding]::Unicode; $name = Split-Path $env:USERPROFILE -Leaf
$text = $latin.GetString([IO.File]::ReadAllBytes($exe))
foreach ($slash in '\', '/') {
  $old = "Users$slash$name$slash"; $new = "Users$slash$('x' * $name.Length)$slash"
  $text = $text.Replace($old, $new).Replace($latin.GetString($wide.GetBytes($old)), $latin.GetString($wide.GetBytes($new)))
}
[IO.File]::WriteAllBytes($exe, $latin.GetBytes($text))

# Without debug files. Everything goes in one folder called Alpine.
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
if (Test-Path $file) { Remove-Item $file }
$zip = [IO.Compression.ZipFile]::Open($file, 'Create')
try {
  Get-ChildItem $game -Recurse -File | Where-Object { $_.Name -notlike '*.pdb' -and $_.Name -notlike 'Manifest_*.txt' } | ForEach-Object {
    $inside = 'Alpine' + $_.FullName.Substring($game.Length).Replace('\', '/')
    [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $_.FullName, $inside)
  }
} finally { $zip.Dispose() }
"{0}  {1:N0} MB" -f $file, ((Get-Item $file).Length / 1MB)
