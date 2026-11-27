param(
    [string]$ServerUrl = '',
    [string[]]$ClientArguments = @(),
    [switch]$Wait
)
$ErrorActionPreference = 'Stop'
if (-not $ServerUrl) {
    $settings = Get-Content -Raw -LiteralPath (Join-Path $PSScriptRoot 'ClientConnection.json') | ConvertFrom-Json
    $ServerUrl = $settings.BaseUrl
}
$ServerUrl = $ServerUrl.TrimEnd('/')
$uri = $null
if ($ServerUrl -notmatch '^https?://[A-Za-z0-9.\-\[\]:]+/api$' -or
    -not [Uri]::TryCreate($ServerUrl,[UriKind]::Absolute,[ref]$uri) -or -not $uri.Host) {
    throw 'BaseUrl must look like http://127.0.0.1:9999/api or http://192.168.0.10:9999/api'
}
$clientDirectory = Join-Path $PSScriptRoot 'Client'
$executable = Join-Path $clientDirectory 'GridInventorySystem.exe'
if (-not (Test-Path -LiteralPath $executable)) { throw 'Packaged client is missing. Copy the complete DeltaForce folder.' }
$arguments = @("-ini:Game:[/Script/GridInventorySystem.Subsystem_Network]:BaseUrl=$ServerUrl") + $ClientArguments
Write-Output "Connecting to $ServerUrl"
$process = Start-Process -FilePath $executable -WorkingDirectory $clientDirectory -ArgumentList $arguments -PassThru
if ($Wait) { $process.WaitForExit(); exit $process.ExitCode }
