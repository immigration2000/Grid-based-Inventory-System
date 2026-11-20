param(
    [string]$BaseUrl = 'http://127.0.0.1:9999',
    [string]$UserID = 'demo-player-001',
    [string]$Password = 'DevInventory!123'
)
$ErrorActionPreference = 'Stop'
$ready = Invoke-RestMethod "$BaseUrl/health/ready"
if ($ready.Status -ne 'Ready' -or $ready.Database -ne 'MSSQL') { throw 'Database not ready' }
$credentials = @{ UserID = $UserID; UserPW = $Password } | ConvertTo-Json
$login = Invoke-RestMethod "$BaseUrl/api/login" -Method Post -ContentType 'application/json' -Body $credentials
if (-not $login.AccessToken -or -not $login.StashContainers) { throw 'Invalid login response' }
$headers = @{ Authorization = 'Bearer ' + $login.AccessToken }
$loaded = Invoke-RestMethod "$BaseUrl/api/inventory" -Headers $headers
if ($loaded.UserID -ne $UserID) { throw 'Wrong player returned' }
# Save the same snapshot; the stored contents are unchanged and the version advances once.
$body = @{ InventoryVersion = $login.InventoryVersion; PlayerData = $loaded } | ConvertTo-Json -Depth 100
$saved = Invoke-RestMethod "$BaseUrl/api/inventory" -Method Put -Headers $headers -ContentType 'application/json' -Body $body
if ($saved.InventoryVersion -ne $login.InventoryVersion + 1) { throw 'Save version did not advance' }
$again = Invoke-RestMethod "$BaseUrl/api/login" -Method Post -ContentType 'application/json' -Body $credentials
if ($again.InventoryVersion -ne $saved.InventoryVersion) { throw 'Saved version did not survive re-login' }
$expectedInventory = [ordered]@{ StashContainers = $loaded.StashContainers; EquippedItems = $loaded.EquippedItems } | ConvertTo-Json -Depth 100 -Compress
$actualInventory = [ordered]@{ StashContainers = $again.StashContainers; EquippedItems = $again.EquippedItems } | ConvertTo-Json -Depth 100 -Compress
if ($expectedInventory -ne $actualInventory) { throw 'Inventory contents changed during SQL save/re-login' }
$staleRejected = $false
try {
    Invoke-RestMethod "$BaseUrl/api/inventory" -Method Put -Headers $headers -ContentType 'application/json' -Body $body | Out-Null
} catch {
    if ([int]$_.Exception.Response.StatusCode -ne 409) { throw }
    $staleRejected = $true
}
if (-not $staleRejected) { throw 'Stale SQL save was accepted' }
Write-Output ('MSSQL login/load/save/re-login passed. User={0}, Version={1}, Containers={2}' -f $again.UserID,$again.InventoryVersion,$again.StashContainers.Count)
