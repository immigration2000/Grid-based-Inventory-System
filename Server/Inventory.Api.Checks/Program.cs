using System.Net;
using System.Net.Http.Headers;
using System.Net.Http.Json;
using System.Text.Json;
using System.Text.Json.Nodes;
using Inventory.Api.Controllers;
using Inventory.Api.Data;
using Inventory.Api.Models;
using Microsoft.AspNetCore.Builder;
using Microsoft.AspNetCore.Identity;
using Microsoft.AspNetCore.Hosting;
using Microsoft.EntityFrameworkCore;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Configuration;
using Microsoft.Extensions.Logging;
using Microsoft.Data.Sqlite;

// GRID_CHECK_SQLITE=1 runs these same HTTP contracts against the real SQLite engine.
var builder = WebApplication.CreateBuilder(args);
builder.Logging.ClearProviders();
builder.Logging.AddSimpleConsole().SetMinimumLevel(LogLevel.Error);
builder.WebHost.UseUrls("http://127.0.0.1:0");
builder.Services.AddControllers().AddApplicationPart(typeof(LoginController).Assembly)
    .AddJsonOptions(o => { o.JsonSerializerOptions.PropertyNamingPolicy = null; o.JsonSerializerOptions.PropertyNameCaseInsensitive = true; });
bool useSqlite = Environment.GetEnvironmentVariable("GRID_CHECK_SQLITE") == "1";
using var sqliteConnection = new SqliteConnection("Data Source=:memory:");
if (useSqlite) await sqliteConnection.OpenAsync();
builder.Services.AddDbContext<ApplicationDbContext>(o =>
{
    if (useSqlite) o.UseSqlite(sqliteConnection);
    else o.UseInMemoryDatabase("inventory-contract-check");
});
builder.Services.AddMemoryCache();
builder.Services.AddSingleton<SessionStore>();
builder.Services.AddSingleton<PasswordHasher<PlayerAccount>>();
await using var app = builder.Build();
app.MapControllers();
var seed = PlayerJson.Read(await File.ReadAllTextAsync(Path.Combine(AppContext.BaseDirectory, "Seed", "PlayerData.json")));
seed["EquippedItems"] ??= new JsonArray();
const string userID = "demo-player-001";
const string password = "CheckOnly!123";
Assert(PlayerJson.Validate(seed, userID) == null, "seed snapshot validates");
using (var scope = app.Services.CreateScope())
{
    var db = scope.ServiceProvider.GetRequiredService<ApplicationDbContext>();
    await db.Database.EnsureCreatedAsync();
    var account = new PlayerAccount { UserID = userID, PlayerJson = seed.ToJsonString() };
    account.PasswordHash = scope.ServiceProvider.GetRequiredService<PasswordHasher<PlayerAccount>>().HashPassword(account, password);
    db.Players.Add(account);
    await db.SaveChangesAsync();
    var settings = new Dictionary<string, string?> { ["Seed:UserID"] = userID, ["Seed:Password"] = password };
    for (int i = 0; i < 3; i++)
    {
        string id = $"test-player-{i + 1:000}";
        settings[$"Seed:Accounts:{i}:UserID"] = id;
        settings[$"Seed:Accounts:{i}:Fixture"] = $"Players/{id}.json";
    }
    var config = new ConfigurationBuilder().AddInMemoryCollection(settings).Build();
    var hasher = scope.ServiceProvider.GetRequiredService<PasswordHasher<PlayerAccount>>();
    string seedDirectory = Path.Combine(AppContext.BaseDirectory, "Seed");
    Assert(await DevelopmentPlayerSeeder.EnsureAsync(db, hasher, config, seedDirectory) == 3, "three additional accounts inserted");
    var profiles = await db.Players.Where(p => p.UserID.StartsWith("test-player-")).ToListAsync();
    Assert(profiles.All(p => PlayerJson.Validate(PlayerJson.Read(p.PlayerJson), p.UserID) == null), "all account snapshots validate");
    Assert(profiles.All(p => hasher.VerifyHashedPassword(p, p.PasswordHash, password) != PasswordVerificationResult.Failed), "all accounts use hashed passwords");
    var edited = profiles[0];
    var editedData = PlayerJson.Read(edited.PlayerJson);
    editedData["StashContainers"]![0]!["Items"]![0]!["Location"]!["CellPosition"]!["Y"] = 10;
    edited.PlayerJson = editedData.ToJsonString();
    edited.InventoryVersion++;
    await db.SaveChangesAsync();
    string savedJson = edited.PlayerJson;
    string savedHash = edited.PasswordHash;
    Assert(await DevelopmentPlayerSeeder.EnsureAsync(db, hasher, config, seedDirectory) == 0, "seeding twice creates no duplicates");
    await db.Entry(edited).ReloadAsync();
    Assert(edited.PlayerJson == savedJson && edited.InventoryVersion == 2 && edited.PasswordHash == savedHash,
        "restart seeding preserves saved inventory, version and password");
}
await app.StartAsync();
using var client = new HttpClient { BaseAddress = new Uri(app.Urls.Single()) };
await CheckStatus(await client.GetAsync("/api/inventory"), HttpStatusCode.Unauthorized, "missing session rejected");
await CheckStatus(await client.PostAsJsonAsync("/api/login", new { UserID = userID, UserPW = "wrong" }), HttpStatusCode.Unauthorized, "wrong password rejected");
await CheckStatus(await client.PostAsJsonAsync("/api/login", new { UserID = userID.ToUpperInvariant(), UserPW = password }), HttpStatusCode.Unauthorized, "account IDs remain case-sensitive");
await CheckStatus(await client.PostAsJsonAsync("/api/login", new { UserID = userID, UserPW = "" }), HttpStatusCode.BadRequest, "empty password rejected");
var login = await Login();
string token = login["AccessToken"]!.GetValue<string>();
client.DefaultRequestHeaders.Authorization = new AuthenticationHeaderValue("Bearer", token);
var loaded = await GetInventory();
Assert(loaded["StashContainers"]!.AsArray().Count == seed["StashContainers"]!.AsArray().Count, "all containers loaded");
long version = loaded["InventoryVersion"]!.GetValue<long>();

// UE uses camel-case reflected field names, compact GUIDs, string enums and exported tags.
var snapshot = PlayerJson.Read(CamelCase(seed).ToJsonString());
snapshot["mainStashContainerGuId"] = Guid.Parse(seed["MainStashContainerGUID"]!.GetValue<string>()).ToString("N");
var main = snapshot["stashContainers"]!.AsArray()[0]!;
var first = main["items"]!.AsArray()[0]!;
first["location"]!["locationType"] = "Grid";
first["location"]!["cellPosition"]!["x"] = 1;
first["location"]!["cellPosition"]!["y"] = 10;
snapshot["level"] = 999; // Must not overwrite server-owned progression.
var saved = await Save(snapshot, version);
await CheckStatus(saved, HttpStatusCode.OK, "UE-shaped snapshot saves");
var saveResponse = PlayerJson.Read(await saved.Content.ReadAsStringAsync());
Assert(saveResponse["InventoryVersion"]!.GetValue<long>() == version + 1, "version increments once");
await CheckStatus(await Save(snapshot, version), HttpStatusCode.Conflict, "stale save rejected");
var relogged = await Login();
Assert(relogged["InventoryVersion"]!.GetValue<long>() == version + 1, "version survives re-login");
var restored = PlayerJson.Read(relogged.ToJsonString());
Assert(restored["StashContainers"]![0]!["Items"]![0]!["Location"]!["CellPosition"]!["Y"]!.GetValue<int>() == 10, "moved position survives re-login");
Assert(restored["Level"]!.GetValue<int>() == seed["Level"]!.GetValue<int>(), "progression is server-owned");

// Move a real helmet from its crate into the equipment array, then reload it.
var equipped = PlayerJson.Read(relogged.ToJsonString());
var gearItems = equipped["StashContainers"]!.AsArray().SelectMany(c => c!["Items"]!.AsArray().Select(i => (Container: c!, Item: i!)))
    .First(pair => pair.Item["ItemDefinitionID"]!.GetValue<string>().StartsWith("1101", StringComparison.Ordinal));
var helmet = gearItems.Item.DeepClone();
gearItems.Container["Items"]!.AsArray().Remove(gearItems.Item);
helmet["Location"] = new JsonObject { ["LocationType"] = "EquipmentSlot", ["EquipmentSlotTag"] = "Slot.Helmet" };
equipped["EquippedItems"] = new JsonArray(helmet);
await CheckStatus(await Save(equipped, version + 1), HttpStatusCode.OK, "equipment saves");
var equippedAgain = await Login();
Assert(equippedAgain["EquippedItems"]!.AsArray().Count == 1 && equippedAgain["EquippedItems"]![0]!["ItemGUID"]!.GetValue<string>() == helmet["ItemGUID"]!.GetValue<string>(), "equipped item survives re-login");
version++;

string? nativePath = Environment.GetEnvironmentVariable("GRID_NATIVE_SNAPSHOT");
if (!string.IsNullOrEmpty(nativePath))
{
    var native = PlayerJson.Read(await File.ReadAllTextAsync(nativePath));
    await CheckStatus(await Save(native, version + 1), HttpStatusCode.OK, "actual native UE snapshot saves");
    version++;
}

var invalid = seed.DeepClone().AsObject();
invalid["UserID"] = "another-player";
await CheckStatus(await Save(invalid, version + 1), HttpStatusCode.BadRequest, "other account rejected");
invalid = seed.DeepClone().AsObject();
invalid["StashContainers"]![0]!["Items"]![1]!["ItemGUID"] = invalid["StashContainers"]![0]!["Items"]![0]!["ItemGUID"]!.GetValue<string>();
await CheckStatus(await Save(invalid, version + 1), HttpStatusCode.BadRequest, "duplicate item GUID rejected");
invalid = seed.DeepClone().AsObject();
invalid["StashContainers"]![0]!["Items"]![0]!["Quantity"] = 0;
await CheckStatus(await Save(invalid, version + 1), HttpStatusCode.BadRequest, "zero quantity rejected");
invalid = seed.DeepClone().AsObject();
invalid["StashContainers"]![0]!["Items"]![0]!["Location"]!["ContainerGUID"] = Guid.NewGuid().ToString();
await CheckStatus(await Save(invalid, version + 1), HttpStatusCode.BadRequest, "wrong source container rejected");
invalid = PlayerJson.Read(seed.ToJsonString());
var expansionWithoutItem = invalid["StashContainers"]!.AsArray()
    .First(c => c!["InstalledSlotIndex"]!.GetValue<int>() > 0)!.AsObject();
expansionWithoutItem.Remove("InstalledBoxItem");
await CheckStatus(await Save(invalid, version + 1), HttpStatusCode.BadRequest, "installed expansion requires its box item");
invalid = PlayerJson.Read(seed.ToJsonString());
var negativeLevel = invalid["StashContainers"]!.AsArray()
    .First(c => c!["InstalledSlotIndex"]!.GetValue<int>() > 0)!;
negativeLevel["ContainerLevel"] = -1;
await CheckStatus(await Save(invalid, version + 1), HttpStatusCode.BadRequest, "negative container level rejected");
invalid = PlayerJson.Read(seed.ToJsonString());
invalid["StashContainers"]![1]!["InstalledSlotIndex"] = -2;
await CheckStatus(await Save(invalid, version + 1), HttpStatusCode.BadRequest, "invalid detached slot rejected");
invalid = PlayerJson.Read(seed.ToJsonString());
var stackedBox = invalid["StashContainers"]!.AsArray()
    .First(c => c!["InstalledSlotIndex"]!.GetValue<int>() > 0)!;
stackedBox["InstalledBoxItem"]!["Quantity"] = 2;
await CheckStatus(await Save(invalid, version + 1), HttpStatusCode.BadRequest, "installed box quantity must be one");
invalid = PlayerJson.Read(seed.ToJsonString());
var equippedExpansion = invalid["StashContainers"]!.AsArray()
    .First(c => c!["InstalledSlotIndex"]!.GetValue<int>() > 0)!;
equippedExpansion["InstalledBoxItem"]!["Location"] = new JsonObject
    { ["LocationType"] = "EquipmentSlot", ["EquipmentSlotTag"] = "Slot.Backpack" };
await CheckStatus(await Save(invalid, version + 1), HttpStatusCode.BadRequest, "expansion cannot also occupy an equipment slot");
invalid = PlayerJson.Read(seed.ToJsonString());
var unequippedBox = invalid["StashContainers"]!.AsArray()
    .First(c => c!["InstalledSlotIndex"]!.GetValue<int>() > 0)!;
unequippedBox["InstalledSlotIndex"] = -1;
await CheckStatus(await Save(invalid, version + 1), HttpStatusCode.BadRequest, "retained container item requires an equipment slot outside stash");
Assert((await GetInventory())["InventoryVersion"]!.GetValue<long>() == version + 1, "failed saves do not change version");
var logoutData = await GetInventory();
long logoutVersion = logoutData["InventoryVersion"]!.GetValue<long>();
logoutData["StashContainers"]![0]!["Items"]![0]!["Location"]!["CellPosition"]!["Y"] = 12;
Task<HttpResponseMessage> Logout(long expected) => client.PostAsJsonAsync("/api/logout", new { InventoryVersion = expected, PlayerData = logoutData });
await CheckStatus(await Logout(logoutVersion - 1), HttpStatusCode.Conflict, "stale logout rejected");
Assert((await GetInventory())["InventoryVersion"]!.GetValue<long>() == logoutVersion, "failed logout retains session and version");
var parallelSession = await Login();
await CheckStatus(await Logout(logoutVersion), HttpStatusCode.OK, "logout saves current inventory");
await CheckStatus(await client.GetAsync("/api/inventory"), HttpStatusCode.Unauthorized, "logged-out token cannot read");
await CheckStatus(await Save(logoutData, logoutVersion + 1), HttpStatusCode.Unauthorized, "logged-out token cannot save");
await CheckStatus(await Logout(logoutVersion + 1), HttpStatusCode.Unauthorized, "logged-out token cannot logout again");
client.DefaultRequestHeaders.Authorization = new AuthenticationHeaderValue("Bearer", parallelSession["AccessToken"]!.GetValue<string>());
Assert((await GetInventory())["InventoryVersion"]!.GetValue<long>() == logoutVersion + 1, "other sessions survive logout");
var afterLogout = await Login();
Assert(afterLogout["InventoryVersion"]!.GetValue<long>() == logoutVersion + 1
    && afterLogout["StashContainers"]![0]!["Items"]![0]!["Location"]!["CellPosition"]!["Y"]!.GetValue<int>() == 12,
    "login after logout restores last saved coordinate");
Console.WriteLine(useSqlite ? "PASS: HTTP contracts with actual SQLite engine." : "PASS: HTTP contracts with EF InMemory test double.");
await app.StopAsync();

async Task<JsonObject> Login()
{
    var response = await client.PostAsJsonAsync("/api/login", new { UserID = userID, UserPW = password });
    response.EnsureSuccessStatusCode();
    return PlayerJson.Read(await response.Content.ReadAsStringAsync());
}
async Task<JsonObject> GetInventory()
{
    var response = await client.GetAsync("/api/inventory");
    response.EnsureSuccessStatusCode();
    return PlayerJson.Read(await response.Content.ReadAsStringAsync());
}
Task<HttpResponseMessage> Save(JsonObject data, long expected) => client.PutAsJsonAsync("/api/inventory", new { InventoryVersion = expected, PlayerData = data });
static async Task CheckStatus(HttpResponseMessage response, HttpStatusCode expected, string label)
{
    if (response.StatusCode != expected) throw new Exception(label + ": HTTP " + response.StatusCode + " " + await response.Content.ReadAsStringAsync());
    Console.WriteLine("PASS: " + label);
}
static void Assert(bool condition, string label)
{
    if (!condition) throw new Exception(label);
    Console.WriteLine("PASS: " + label);
}
static JsonObject CamelCase(JsonObject data)
{
    JsonNode? ConvertNode(JsonNode? node) => node switch
    {
        JsonObject obj => new JsonObject(obj.Select(pair => KeyValuePair.Create(JsonNamingPolicy.CamelCase.ConvertName(pair.Key).Replace("ID", "Id", StringComparison.Ordinal), ConvertNode(pair.Value)))),
        JsonArray array => new JsonArray(array.Select(ConvertNode).ToArray()),
        _ => node?.DeepClone()
    };
    return ConvertNode(data)!.AsObject();
}
