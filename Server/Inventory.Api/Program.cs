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
    await DevelopmentPlayerSeeder.EnsureAsync(db,
        scope.ServiceProvider.GetRequiredService<PasswordHasher<PlayerAccount>>(), builder.Configuration,
        Path.Combine(AppContext.BaseDirectory, "Seed"));
}
await app.RunAsync();

public partial class Program { }
