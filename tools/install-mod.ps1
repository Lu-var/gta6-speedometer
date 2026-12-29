<#
 install-mod.ps1 - copy the speedometer into the Darner and/or VODKA mods folder.
 Usage:  powershell -File tools\install-mod.ps1 [-Version Limit|Ring] [-Runner Darner|Vodka|Both] [-Build]
   Limit  the speed ring with the speed limit sign (SpeedometerLimit.asi)
   Ring   the speed ring alone (Speedometer.asi)
 Close the game first. The other version is removed, so only one is ever installed; saves and
 other mods are not touched.
#>
param([ValidateSet('Limit', 'Ring')][string]$Version = 'Limit',
      [ValidateSet('Darner', 'Vodka', 'Both')][string]$Runner = 'Darner', [switch]$Build)
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
if ($Build) {
  & (Join-Path $PSScriptRoot 'build.ps1') -Config Release
  if ($LASTEXITCODE -ne 0) { Write-Error 'Build or tests failed; nothing was copied.'; exit 1 }
}
$name, $other = if ($Version -eq 'Limit') { 'SpeedometerLimit.asi', 'Speedometer.asi' } else { 'Speedometer.asi', 'SpeedometerLimit.asi' }
$asi = Join-Path $repo "build\Release\$name"
if (-not (Test-Path -LiteralPath $asi)) { Write-Error "Not built yet: $asi (use -Build)"; exit 1 }
$folders = @{ Darner = 'darner\mods'; Vodka = 'VODKA\mods' }
$targets = if ($Runner -eq 'Both') { 'Darner', 'Vodka' } else { , $Runner }
foreach ($t in $targets) {
  $mods = Join-Path $env:LOCALAPPDATA $folders[$t]
  New-Item -ItemType Directory -Force -Path $mods | Out-Null
  Copy-Item -LiteralPath $asi -Destination (Join-Path $mods $name) -Force
  Write-Output "Installed for ${t}: $mods\$name"
  $old = Join-Path $mods $other
  if (Test-Path -LiteralPath $old) { Remove-Item -LiteralPath $old -Force; Write-Output "  replaced $other" }
  Write-Output "  log and position settings: $mods\Speedometer\"
}
