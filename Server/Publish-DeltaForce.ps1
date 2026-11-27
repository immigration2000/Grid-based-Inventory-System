param([string]$ClientPackagePath = '', [string]$DotnetPath = '')
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
if (-not $ClientPackagePath) {
    $candidates = @((Join-Path $projectRoot 'Windows'), (Join-Path $projectRoot 'Saved/RestoreStage/Windows'))
    $ClientPackagePath = $candidates | Where-Object { Test-Path -LiteralPath (Join-Path $_ 'GridInventorySystem.exe') } | Select-Object -First 1
}
if (-not $ClientPackagePath) { throw 'Package the Windows client first, or pass -ClientPackagePath.' }
$clientSource = (Resolve-Path -LiteralPath $ClientPackagePath).Path
if (-not (Test-Path -LiteralPath (Join-Path $clientSource 'GridInventorySystem.exe'))) { throw 'Packaged client executable is missing.' }
$bundle = Join-Path $projectRoot 'DeltaForce'
$serverOutput = Join-Path $bundle 'Server'
if (-not $DotnetPath) {
    $engine = (Get-Content -Raw -LiteralPath (Join-Path $projectRoot 'GridInventorySystem.uproject') | ConvertFrom-Json).EngineAssociation
    foreach ($candidate in @('dotnet',(Join-Path $env:ProgramFiles "Epic Games/UE_$engine/Engine/Binaries/ThirdParty/DotNet/10.0/win-x64/dotnet.exe"))) {
        $command = Get-Command $candidate -ErrorAction SilentlyContinue
        if ($command -and ((& $command.Source --list-sdks) -match '^10\.')) { $DotnetPath = $command.Source; break }
    }
}
if (-not $DotnetPath) { throw '.NET 10 SDK is required to build the server bundle.' }
& $DotnetPath publish (Join-Path $PSScriptRoot 'Inventory.Api/Inventory.Api.csproj') -c Release -r win-x64 --self-contained true -p:PublishSingleFile=false -p:DebugType=None -p:DebugSymbols=false -o $serverOutput
if ($LASTEXITCODE -ne 0) { throw 'Server publish failed.' }
$configPath = Join-Path $serverOutput 'appsettings.json'
$config = Get-Content -Raw -LiteralPath $configPath | ConvertFrom-Json
$config.Database.Provider = 'SQLite'
$config.ConnectionStrings.Inventory = 'Data Source=Data/Inventory.db'
$config.Urls = 'http://0.0.0.0:9999'
$config.AllowedHosts = '*'
$config | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath $configPath -Encoding utf8
& robocopy.exe $clientSource (Join-Path $bundle 'Client') /E /R:1 /W:1 /NFL /NDL /NJH /NJS
if ($LASTEXITCODE -gt 7) { throw 'Client copy failed.' }
$templates = Join-Path $PSScriptRoot 'Portable'
foreach ($name in @('Start-Server.bat','Start-Client.bat','Start-Client.ps1','README.ko.md')) {
    Copy-Item -LiteralPath (Join-Path $templates $name) -Destination (Join-Path $bundle $name) -Force
}
Copy-Item -LiteralPath (Join-Path $templates 'Start-PortableServer.ps1') -Destination $serverOutput -Force
$clientSettings = Join-Path $bundle 'ClientConnection.json'
if (-not (Test-Path -LiteralPath $clientSettings)) { Copy-Item -LiteralPath (Join-Path $templates 'ClientConnection.json') -Destination $clientSettings }
Write-Output "Bundle ready: $bundle"
