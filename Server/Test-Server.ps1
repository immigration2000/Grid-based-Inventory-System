param([string]$DotNetPath,[switch]$SkipIntegration,[switch]$KeepDatabase,[ValidateSet('Debug','Release')][string]$Configuration='Debug')
$ErrorActionPreference='Stop'
& (Join-Path $PSScriptRoot '../../DeltaForceServer/Server/Test-Server.ps1') @PSBoundParameters
