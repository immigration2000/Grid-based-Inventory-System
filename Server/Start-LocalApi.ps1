param([string]$ConnectionString = '')
$ErrorActionPreference = 'Stop'
$projectPath = Join-Path $PSScriptRoot 'Inventory.Api\Inventory.Api.csproj'
$localDotnet = Join-Path $env:LOCALAPPDATA 'GridInventory\dotnet\dotnet.exe'
$dotnetPath = if (Test-Path -LiteralPath $localDotnet) { $localDotnet } else { 'dotnet' }
$env:ASPNETCORE_ENVIRONMENT = 'Development'
$env:DOTNET_CLI_TELEMETRY_OPTOUT = '1'
if ($ConnectionString) { $env:ConnectionStrings__Inventory = $ConnectionString }
& $dotnetPath run --project $projectPath --no-launch-profile
exit $LASTEXITCODE
