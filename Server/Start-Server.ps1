param([string]$DotNetPath,[string]$Urls='http://127.0.0.1:5099',[switch]$SeedDemoAccounts,[switch]$Background,[string]$ConnectionString)
$ErrorActionPreference='Stop'
& (Join-Path $PSScriptRoot '../../DeltaForceServer/Server/Start-Server.ps1') @PSBoundParameters
