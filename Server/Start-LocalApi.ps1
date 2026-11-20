param(
    [string]$ConnectionString = '',
    [string]$DotnetPath = ''
)
$ErrorActionPreference = 'Stop'
$projectPath = Join-Path $PSScriptRoot 'Inventory.Api\Inventory.Api.csproj'
$engineVersion = (Get-Content -Raw (Join-Path $PSScriptRoot '../GridInventorySystem.uproject') | ConvertFrom-Json).EngineAssociation
$candidates = if ($DotnetPath) { @($DotnetPath) } else {
    @(
        (Join-Path $env:LOCALAPPDATA 'GridInventory/dotnet/dotnet.exe'),
        'dotnet',
        (Join-Path $env:ProgramFiles "Epic Games/UE_$engineVersion/Engine/Binaries/ThirdParty/DotNet/10.0/win-x64/dotnet.exe")
    )
}
$selectedDotnet = $null
foreach ($candidate in $candidates) {
    $command = Get-Command $candidate -ErrorAction SilentlyContinue
    if (-not $command) { continue }
    $sdks = & $command.Source --list-sdks
    $runtimes = & $command.Source --list-runtimes
    if (($sdks -match '^10\.') -and ($runtimes -match '^Microsoft.AspNetCore.App 10\.')) {
        $selectedDotnet = $command.Source
        break
    }
}
if (-not $selectedDotnet) {
    throw '.NET 10 SDK and ASP.NET Core 10 runtime are required. Install .NET 10 SDK or pass -DotnetPath.'
}
Write-Output "Using .NET 10 SDK: $selectedDotnet"
$env:ASPNETCORE_ENVIRONMENT = 'Development'
$env:DOTNET_CLI_TELEMETRY_OPTOUT = '1'
if ($ConnectionString) { $env:ConnectionStrings__Inventory = $ConnectionString }
& $selectedDotnet run --project $projectPath --no-launch-profile
exit $LASTEXITCODE
