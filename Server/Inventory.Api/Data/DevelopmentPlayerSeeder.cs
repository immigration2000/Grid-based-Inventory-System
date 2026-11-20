using Inventory.Api.Models;
using Microsoft.AspNetCore.Identity;
using Microsoft.EntityFrameworkCore;

namespace Inventory.Api.Data;

// Development accounts are inserted once. Logging in or restarting never resets saved inventory.
public static class DevelopmentPlayerSeeder
{
    public static async Task<int> EnsureAsync(ApplicationDbContext db, PasswordHasher<PlayerAccount> hasher,
        IConfiguration configuration, string seedDirectory, CancellationToken ct = default)
    {
        var accounts = new List<(string UserID, string Fixture)>
        {
            (configuration["Seed:UserID"] ?? "demo-player-001", "PlayerData.json")
        };
        foreach (var account in configuration.GetSection("Seed:Accounts").GetChildren())
        {
            accounts.Add((account["UserID"] ?? throw new InvalidOperationException("Seed account UserID required"),
                account["Fixture"] ?? throw new InvalidOperationException("Seed account Fixture required")));
        }

        foreach (var (userID, fixture) in accounts)
        {
            if (await db.Players.AnyAsync(p => p.UserID == userID, ct)) continue;
            var data = PlayerJson.Read(await File.ReadAllTextAsync(Path.Combine(seedDirectory, fixture), ct));
            data["UserID"] = userID;
            data["EquippedItems"] ??= new System.Text.Json.Nodes.JsonArray();
            string? error = PlayerJson.Validate(data, userID);
            if (error != null) throw new InvalidOperationException($"Invalid seed for {userID}: {error}");
            string password = configuration["Seed:Password"] ?? throw new InvalidOperationException("Seed password required");
            var player = new PlayerAccount { UserID = userID, PlayerJson = data.ToJsonString() };
            player.PasswordHash = hasher.HashPassword(player, password);
            db.Players.Add(player);
        }
        return await db.SaveChangesAsync(ct);
    }
}
