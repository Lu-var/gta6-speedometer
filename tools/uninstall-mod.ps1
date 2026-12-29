<#
 uninstall-mod.ps1 - remove the speedometer (either version) from the Darner and VODKA mods folders.
 Usage:  powershell -File tools\uninstall-mod.ps1
 Close the game first. The small Speedometer folder (log, ini) is left; delete it if you like.
#>
$ErrorActionPreference = 'Stop'
foreach ($f in 'darner\mods', 'VODKA\mods') {
  foreach ($name in 'Speedometer.asi', 'SpeedometerLimit.asi') {
    $asi = Join-Path $env:LOCALAPPDATA "$f\$name"
    if (Test-Path -LiteralPath $asi) { Remove-Item -LiteralPath $asi -Force; Write-Output "Removed $asi" }
  }
}
