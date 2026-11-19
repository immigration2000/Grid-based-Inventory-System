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
using Microsoft.Extensions.Logging;

// Exercise the actual API controllers over HTTP; this database is a TEST DOUBLE.
var builder = WebApplication.CreateBuilder(args);
builder.Logging.ClearProviders();
builder.Logging.AddSimpleConsole().SetMinimumLevel(LogLevel.Error);
builder.WebHost.UseUrls("http://127.0.0.1:0");
builder.Services.AddControllers().AddApplicationPart(typeof(LoginController).Assembly)
    .AddJsonOptions(o => { o.JsonSerializerOptions.PropertyNamingPolicy = null; o.JsonSerializerOptions.PropertyNameCaseInsensitive = true; });
builder.Services.AddDbContext<ApplicationDbContext>(o => o.UseInMemoryDatabase("inventory-contract-check"));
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
    var account = new PlayerAccount { UserID = userID, PlayerJson = seed.ToJsonString() };
    account.PasswordHash = scope.ServiceProvider.GetRequiredService<PasswordHasher<PlayerAccount>>().HashPassword(account, password);
    db.Players.Add(account);
    await db.SaveChangesAsync();
}
await app.StartAsync();
using var client = new HttpClient { BaseAddress = new Uri(app.Urls.Single()) };
await CheckStatus(await client.GetAsync("/api/inventory"), HttpStatusCode.Unauthorized, "missing session rejected");
await CheckStatus(await client.PostAsJsonAsync("/api/login", new { UserID = userID, UserPW = "wrong" }), HttpStatusCode.Unauthorized, "wrong password rejected");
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
Assert((await GetInventory())["InventoryVersion"]!.GetValue<long>() == version + 1, "failed saves do not change version");
Console.WriteLine("PASS: HTTP contract checks. Database provider: EF InMemory test double, not MSSQL.");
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
