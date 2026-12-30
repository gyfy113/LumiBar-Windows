$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot '..\VersionSwitch.ps1')
Get-LumiBuild $package | Select-Object Version,Digest | ConvertTo-Json |
    Set-Content -LiteralPath (Join-Path $package 'runtime.json') -Encoding ASCII
