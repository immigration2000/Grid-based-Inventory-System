param(
    [ValidateRange(1,65535)][int]$Port = 9999,
    [switch]$LocalOnly
)
$ErrorActionPreference = 'Stop'
$env:ASPNETCORE_ENVIRONMENT = 'Development'
$env:DOTNET_ENVIRONMENT = 'Development'
$listenAddress = if ($LocalOnly) { '127.0.0.1' } else { '0.0.0.0' }
Write-Output "Local address: http://127.0.0.1:$Port"
Write-Output "SQLite file: $PSScriptRoot\Data\Inventory.db"
Write-Output 'Keep this window open. Press Ctrl+C to stop.'
Push-Location -LiteralPath $PSScriptRoot
try {
    & (Join-Path $PSScriptRoot 'Inventory.Api.exe') --contentRoot $PSScriptRoot --urls "http://${listenAddress}:$Port" --AllowedHosts '*'
    $serverExitCode = $LASTEXITCODE
} finally { Pop-Location }
exit $serverExitCode
