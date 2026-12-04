param([switch]$SkipBuild, [string]$SimulationBaseUrl = '', [string]$ClientProject = '')
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$serverRoot = [IO.Path]::GetFullPath((Join-Path $root '../DeltaForceServer'))
$engine = 'C:/Program Files/Epic Games/UE_5.8/Engine'
if (-not $ClientProject) { $ClientProject = Join-Path $root 'GridInventorySystem.uproject' }
$ClientProject = (Resolve-Path -LiteralPath $ClientProject).Path
$dotnet = Join-Path $engine 'Binaries/ThirdParty/DotNet/10.0/win-x64/dotnet.exe'
$api = Join-Path $serverRoot 'Server/src/DeltaForce.Api/bin/Debug/net10.0/DeltaForce.Api.dll'
if (-not (Test-Path -LiteralPath $api)) { throw 'Build DeltaForceServer first; this check never restarts the running user API.' }
if (-not $SkipBuild) {
    & (Join-Path $engine 'Build/BatchFiles/Build.bat') GridInventorySystemEditor Win64 Development "-Project=$ClientProject" -WaitMutex -NoHotReloadFromIDE
    if ($LASTEXITCODE -ne 0) { throw 'Unreal build failed' }
}
$database = 'Before_Matching_Entry_' + [guid]::NewGuid().ToString('N')
$master = [System.Data.SqlClient.SqlConnection]::new('Server=.\SQLEXPRESS;Database=master;Integrated Security=True;Encrypt=True;TrustServerCertificate=True')
$listener = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback, 0)
$listener.Start(); $port = $listener.LocalEndpoint.Port; $listener.Stop()
$report = Join-Path $root ('Saved/MatchingEntryVerification/' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $report -Force | Out-Null
$apiProcess = $null; $created = $false
$keys = @('ASPNETCORE_ENVIRONMENT','ConnectionStrings__Inventory','Development__SeedPassword','Development__ResetDemoPasswords','Database__Initialize')
$oldEnv = @{}; foreach ($key in $keys) { $oldEnv[$key] = [Environment]::GetEnvironmentVariable($key, 'Process') }
try {
    $master.Open(); $create = $master.CreateCommand(); $create.CommandText = "CREATE DATABASE [$database]"; [void]$create.ExecuteNonQuery(); $created = $true; $master.Close()
    $env:ASPNETCORE_ENVIRONMENT = 'Development'
    $env:ConnectionStrings__Inventory = "Server=.\SQLEXPRESS;Database=$database;Integrated Security=True;Encrypt=True;TrustServerCertificate=True"
    $env:Development__SeedPassword = '1234'; $env:Development__ResetDemoPasswords = 'false'; $env:Database__Initialize = 'true'
    $apiProcess = Start-Process -FilePath $dotnet -ArgumentList @(( '"{0}"' -f $api), '--urls', "http://127.0.0.1:$port") -WorkingDirectory (Split-Path -Parent $api) -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $report api.stdout.log) -RedirectStandardError (Join-Path $report api.stderr.log)
    $ready = $false
    for ($attempt = 0; $attempt -lt 100; $attempt++) {
        if ($apiProcess.HasExited) { break }
        try { if ((Invoke-RestMethod "http://127.0.0.1:$port/health/ready" -TimeoutSec 2).status -eq 'Ready') { $ready = $true; break } } catch {}
        Start-Sleep -Milliseconds 250
    }
    if (-not $ready) { throw "Isolated matching API not ready: $report" }
    $tests = 'GridInventory.BackendState+GridInventory.BackendCodec+GridInventory.Inventory+GridInventory.Network.SnapshotContract+GridInventory.Network.MatchingLive+GridInventory.Network.MatchingEntryState+GridInventory.Network.MatchingReadyLive+GridInventory.Network.MatchingLegacyLive+GridInventory.Network.BackendInventoryLive'
    $expected = 22
    $arguments = @($ClientProject, '-unattended', '-NullRHI', '-nosound', '-NoSaveConfig', "-ExecCmds=Automation RunTests $tests", '-TestExit=Automation Test Queue Empty', "-MatchingTestBaseUrl=http://127.0.0.1:$port/api", "-ReportExportPath=$report", "-abslog=$report/Unreal.log")
    if ($SimulationBaseUrl) {
        $arguments[5] += '+GridInventory.Network.MatchingSimulation'
        $arguments += "-MatchingSimulationBaseUrl=$SimulationBaseUrl"; $expected++
    }
    & (Join-Path $engine 'Binaries/Win64/UnrealEditor-Cmd.exe') @arguments *> (Join-Path $report process.log)
    if ($LASTEXITCODE -ne 0) { throw "UE test process failed: $report" }
    $result = Get-Content -LiteralPath (Join-Path $report index.json) -Raw | ConvertFrom-Json
    if ($result.succeeded -ne $expected -or $result.failed -ne 0 -or $result.succeededWithWarnings -ne 0 -or $result.notRun -ne 0 -or $result.inProcess -ne 0) { throw "Checks failed or incomplete: $report" }
    Write-Output "MATCHING_ENTRY_VERIFIED $expected/$expected (native delegates + isolated HTTP/MSSQL). Report: $report"
    Set-Content -LiteralPath (Join-Path $root 'Saved/MatchingEntryVerification/latest-report.txt') -Value $report
}
finally {
    if ($apiProcess -and -not $apiProcess.HasExited) { Stop-Process -Id $apiProcess.Id; $apiProcess.WaitForExit() }
    if ($created) {
        if ($database -notmatch '^Before_Matching_Entry_[a-f0-9]{32}$') { throw 'Unsafe test database cleanup' }
        [System.Data.SqlClient.SqlConnection]::ClearAllPools()
        if ($master.State -ne 'Open') { $master.Open() }
        $drop = $master.CreateCommand(); $drop.CommandText = "ALTER DATABASE [$database] SET SINGLE_USER WITH ROLLBACK IMMEDIATE; DROP DATABASE [$database]"; [void]$drop.ExecuteNonQuery()
        Write-Output 'Removed isolated matching-entry test database.'
    }
    $master.Dispose()
    foreach ($key in $keys) { [Environment]::SetEnvironmentVariable($key, $oldEnv[$key], 'Process') }
}
