<#
 package.ps1 - make the five release zips in <repo>\dist from build\Release.
 Usage:  powershell -File tools\build.ps1 -Config Release; powershell -File tools\package.ps1
 Each zip holds one .asi and the licenses.
#>
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$dist = Join-Path $repo 'dist'
New-Item -ItemType Directory -Force -Path $dist | Out-Null
# The names the downloads have on the release page.
$zips = [ordered]@{
  SpeedometerPhone = 'SpeedometerPhoneApp'; SpeedometerLimit = 'SpeedometerMphLimit'; Speedometer = 'SpeedometerMph'
  SpeedometerKmhLimit = 'SpeedometerKmhLimit'; SpeedometerKmh = 'SpeedometerKmh'
}
foreach ($name in $zips.Keys) {
  $files = @("build\Release\$name.asi", 'LICENSE', 'THIRD_PARTY_NOTICES.txt') | ForEach-Object { Join-Path $repo $_ }
  $zip = Join-Path $dist "$($zips[$name]).zip"
  Compress-Archive -LiteralPath $files -DestinationPath $zip -Force
  Write-Output $zip
}
