param(
    [string]$BaseUrl = 'http://127.0.0.1:9999',
    [string]$Password = 'DevInventory!123',
    [ValidateSet('MSSQL','SQLite')][string]$ExpectedDatabase = 'MSSQL'
)
$ErrorActionPreference = 'Stop'
function Login-Player([string]$UserID) {
    $credentials = @{ UserID = $UserID; UserPW = $Password } | ConvertTo-Json
    Invoke-RestMethod "$BaseUrl/api/login" -Method Post -ContentType 'application/json' -Body $credentials
}
function Inventory-Text($Player) {
    [ordered]@{ StashContainers = $Player.StashContainers; EquippedItems = $Player.EquippedItems } | ConvertTo-Json -Depth 100 -Compress
}
function Assert-Check([bool]$Condition, [string]$Message) {
    if (-not $Condition) { throw $Message }
    Write-Output "PASS: $Message"
}

$ready = Invoke-RestMethod "$BaseUrl/health/ready"
Assert-Check ($ready.Database -eq $ExpectedDatabase -and $ready.Status -eq 'Ready') "real $ExpectedDatabase is ready"
$players = @()
$allGUIDs = [Collections.Generic.HashSet[Guid]]::new()
$signatures = [Collections.Generic.HashSet[string]]::new()
foreach ($id in @('test-player-001', 'test-player-002', 'test-player-003')) {
    $login = Login-Player $id
    $headers = @{ Authorization = 'Bearer ' + $login.AccessToken }
    $loaded = Invoke-RestMethod "$BaseUrl/api/inventory" -Headers $headers
    Assert-Check ($loaded.UserID -ceq $id) "$id loads its own account"
    Assert-Check ((Inventory-Text $loaded) -ceq (Inventory-Text $login)) "$id login and inventory response agree"
    $owned = [Collections.Generic.HashSet[Guid]]::new()
    $items = @($loaded.StashContainers | ForEach-Object {
        [void]$owned.Add([Guid]$_.ContainerGUID)
        $_.Items
        if ($_.InstalledBoxItem) { $_.InstalledBoxItem }
    }; $loaded.EquippedItems)
    foreach ($item in $items) {
        if ($item -and ([Guid]$item.ItemGUID) -ne [Guid]::Empty) { [void]$owned.Add([Guid]$item.ItemGUID) }
    }
    $uniqueAcrossAccounts = $true
    foreach ($guid in $owned) { if (-not $allGUIDs.Add($guid)) { $uniqueAcrossAccounts = $false } }
    Assert-Check $uniqueAcrossAccounts "$id has independent item and container GUIDs"
    $signature = ($items.ItemDefinitionID | Sort-Object) -join ','
    Assert-Check ($signatures.Add($signature)) "$id has a distinct item composition"
    $players += [pscustomobject]@{ ID = $id; Headers = $headers; Data = $loaded; Text = (Inventory-Text $loaded) }
}

$a = $players[0]
$original = $a.Data | ConvertTo-Json -Depth 100 -Compress
$changed = $original | ConvertFrom-Json
$main = $changed.StashContainers | Where-Object { ([Guid]$_.ContainerGUID) -eq ([Guid]$changed.MainStashContainerGUID) }
$item = $main.Items[0]
$itemGUID = [Guid]$item.ItemGUID
$expectedY = if ($item.Location.CellPosition.Y -eq 10) { 12 } else { 10 }
$item.Location.CellPosition.Y = $expectedY
$body = @{ InventoryVersion = $a.Data.InventoryVersion; PlayerData = $changed } | ConvertTo-Json -Depth 100
$saved = $null
try {
    $rejected = $false
    try {
        Invoke-RestMethod "$BaseUrl/api/inventory" -Method Put -Headers $players[1].Headers -ContentType 'application/json' -Body $body | Out-Null
    } catch {
        if ([int]$_.Exception.Response.StatusCode -ne 400) { throw }
        $errorData = $_.ErrorDetails.Message | ConvertFrom-Json
        if ($errorData.Error -ne 'PlayerMismatch') { throw }
        $rejected = $true
    }
    Assert-Check $rejected 'account B cannot save account A snapshot'
    $saved = Invoke-RestMethod "$BaseUrl/api/inventory" -Method Put -Headers $a.Headers -ContentType 'application/json' -Body $body
    Assert-Check ($saved.InventoryVersion -eq $a.Data.InventoryVersion + 1) 'only account A save version advances'
    $again = Login-Player $a.ID
    $restoredMain = $again.StashContainers | Where-Object { ([Guid]$_.ContainerGUID) -eq ([Guid]$again.MainStashContainerGUID) }
    $restoredItem = $restoredMain.Items | Where-Object { ([Guid]$_.ItemGUID) -eq $itemGUID }
    Assert-Check ($restoredItem.Location.CellPosition.Y -eq $expectedY) 'account A changed position survives re-login'
    foreach ($other in $players[1..2]) {
        $unchanged = Login-Player $other.ID
        Assert-Check ($unchanged.InventoryVersion -eq $other.Data.InventoryVersion -and (Inventory-Text $unchanged) -ceq $other.Text) "$($other.ID) inventory and version remain unchanged"
    }
} finally {
    if ($saved) {
        $restoreBody = @{ InventoryVersion = $saved.InventoryVersion; PlayerData = ($original | ConvertFrom-Json) } | ConvertTo-Json -Depth 100
        $restored = Invoke-RestMethod "$BaseUrl/api/inventory" -Method Put -Headers $a.Headers -ContentType 'application/json' -Body $restoreBody
        $again = Login-Player $a.ID
        Assert-Check ((Inventory-Text $again) -ceq $a.Text) 'test changes restored to original inventory'
        Write-Output "Account A final version: $($restored.InventoryVersion)"
    }
}
Write-Output "PASS: three-account login, GUID ownership, distinct items, save isolation and re-login checked against $ExpectedDatabase."
