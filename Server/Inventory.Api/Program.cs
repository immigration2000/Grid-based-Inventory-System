using Inventory.Api.Data;
using Inventory.Api.Models;
using Microsoft.AspNetCore.Identity;
using Microsoft.EntityFrameworkCore;

var builder = WebApplication.CreateBuilder(args);
builder.Services.AddControllers().AddJsonOptions(options =>
{
    options.JsonSerializerOptions.PropertyNamingPolicy = null;
    options.JsonSerializerOptions.PropertyNameCaseInsensitive = true;
});
builder.Services.AddDbContext<ApplicationDbContext>(options =>
    options.UseSqlServer(builder.Configuration.GetConnectionString("Inventory")
        ?? throw new InvalidOperationException("ConnectionStrings:Inventory is required")));
builder.Services.AddMemoryCache();
builder.Services.AddSingleton<SessionStore>();
builder.Services.AddSingleton<PasswordHasher<PlayerAccount>>();
builder.WebHost.ConfigureKestrel(options => options.Limits.MaxRequestBodySize = 2 * 1024 * 1024);
var app = builder.Build();

// Snapshot upload is a local development feature, not an authoritative game server.
if (!app.Environment.IsDevelopment())
    throw new InvalidOperationException("Run this study API with ASPNETCORE_ENVIRONMENT=Development");

app.UseExceptionHandler(handler => handler.Run(async context =>
{
    context.Response.StatusCode = StatusCodes.Status503ServiceUnavailable;
    await context.Response.WriteAsJsonAsync(new { Error = "ServerUnavailable" });
}));
app.MapGet("/health/live", () => Results.Ok(new { Status = "Alive" }));
app.MapGet("/health/ready", async (ApplicationDbContext db, CancellationToken ct) =>
{
    await db.Players.AsNoTracking().Select(p => p.UserID).Take(1).ToListAsync(ct);
    return Results.Ok(new { Status = "Ready", Database = "MSSQL" });
});
app.MapControllers();

if (builder.Configuration.GetValue("Database:Initialize", true))
{
    using var scope = app.Services.CreateScope();
    var db = scope.ServiceProvider.GetRequiredService<ApplicationDbContext>();
    await db.Database.EnsureCreatedAsync();
    string userID = builder.Configuration["Seed:UserID"] ?? "demo-player-001";
    if (!await db.Players.AnyAsync(p => p.UserID == userID))
    {
        var data = PlayerJson.Read(await File.ReadAllTextAsync(Path.Combine(AppContext.BaseDirectory, "Seed", "PlayerData.json")));
        data["UserID"] = userID;
        // Older fixtures omit the new normal-equipment array.
        data["EquippedItems"] ??= new System.Text.Json.Nodes.JsonArray();
        string? error = PlayerJson.Validate(data, userID);
        if (error != null) throw new InvalidOperationException("Invalid seed: " + error);
        var player = new PlayerAccount { UserID = userID, PlayerJson = data.ToJsonString() };
        string password = builder.Configuration["Seed:Password"] ?? throw new InvalidOperationException("Seed password required");
        player.PasswordHash = scope.ServiceProvider.GetRequiredService<PasswordHasher<PlayerAccount>>().HashPassword(player, password);
        db.Players.Add(player);
        await db.SaveChangesAsync();
    }
}
await app.RunAsync();

public partial class Program { }
