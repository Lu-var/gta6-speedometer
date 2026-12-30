<#
 install-mod.ps1 - copy the speedometer into the Darner and/or VODKA mods folder.
 Usage:  powershell -File tools\install-mod.ps1 [-Version Phone|Mph|MphLimit|Kmh|KmhLimit] [-Runner Darner|Vodka|Both] [-Build]
   Phone     with the settings app on the in-game phone (SpeedometerPhone.asi)
   Mph       mph without the speed limit sign (Speedometer.asi)
   MphLimit  mph with it (SpeedometerLimit.asi)
   Kmh       km/h without it (SpeedometerKmh.asi)
   KmhLimit  km/h with it (SpeedometerKmhLimit.asi)
 Close the game first. Any other version is removed, so only one is ever installed; saves and
 other mods are not touched.
#>
param([ValidateSet('Phone', 'Mph', 'MphLimit', 'Kmh', 'KmhLimit')][string]$Version = 'Phone',
      [ValidateSet('Darner', 'Vodka', 'Both')][string]$Runner = 'Darner', [switch]$Build)
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
if ($Build) {
  & (Join-Path $PSScriptRoot 'build.ps1') -Config Release
  if ($LASTEXITCODE -ne 0) { Write-Error 'Build or tests failed; nothing was copied.'; exit 1 }
}
$names = @{ Phone = 'SpeedometerPhone.asi'; Mph = 'Speedometer.asi'; MphLimit = 'SpeedometerLimit.asi'
            Kmh = 'SpeedometerKmh.asi'; KmhLimit = 'SpeedometerKmhLimit.asi' }
$name = $names[$Version]
$asi = Join-Path $repo "build\Release\$name"
if (-not (Test-Path -LiteralPath $asi)) { Write-Error "Not built yet: $asi (use -Build)"; exit 1 }
$folders = @{ Darner = 'darner\mods'; Vodka = 'VODKA\mods' }
$targets = if ($Runner -eq 'Both') { 'Darner', 'Vodka' } else { , $Runner }
foreach ($t in $targets) {
  $mods = Join-Path $env:LOCALAPPDATA $folders[$t]
  New-Item -ItemType Directory -Force -Path $mods | Out-Null
  Copy-Item -LiteralPath $asi -Destination (Join-Path $mods $name) -Force
  Write-Output "Installed for ${t}: $mods\$name"
  foreach ($other in $names.Values | Where-Object { $_ -ne $name }) {
    $old = Join-Path $mods $other
    if (Test-Path -LiteralPath $old) { Remove-Item -LiteralPath $old -Force; Write-Output "  replaced $other" }
  }
  Write-Output "  log and position settings: $mods\Speedometer\"
}
