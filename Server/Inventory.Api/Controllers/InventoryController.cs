using Inventory.Api.Data;
using Inventory.Api.Models;
using Microsoft.AspNetCore.Mvc;
using Microsoft.EntityFrameworkCore;

namespace Inventory.Api.Controllers;

[ApiController]
[Route("api/inventory")]
public class InventoryController : ControllerBase
{
    private readonly ApplicationDbContext context;
    private readonly SessionStore sessions;

    public InventoryController(ApplicationDbContext context, SessionStore sessions)
    {
        this.context = context;
        this.sessions = sessions;
    }

    [HttpGet]
    public async Task<IActionResult> Get(CancellationToken ct)
    {
        string? userID = sessions.GetUserID(Request);
        if (userID == null) return Unauthorized();
        PlayerAccount? player = await context.Players.AsNoTracking().SingleOrDefaultAsync(p => p.UserID == userID, ct);
        return player == null ? NotFound() : Ok(PlayerJson.Response(player));
    }

    [HttpPut]
    public Task<IActionResult> Save([FromBody] SaveInventoryRequest request, CancellationToken ct)
        => SaveSnapshot(request, false, ct);

    [HttpPost("/api/logout")]
    public Task<IActionResult> Logout([FromBody] SaveInventoryRequest request, CancellationToken ct)
        => SaveSnapshot(request, true, ct);

    // Only revoke the used session after the database commit succeeds.
    private async Task<IActionResult> SaveSnapshot(SaveInventoryRequest request, bool logout, CancellationToken ct)
    {
        string? userID = sessions.GetUserID(Request);
        if (userID == null) return Unauthorized();
        string? error = PlayerJson.Validate(request.PlayerData, userID);
        if (error != null) return BadRequest(new { Error = error });

        PlayerAccount? player = await context.Players.SingleOrDefaultAsync(p => p.UserID == userID, ct);
        if (player == null) return NotFound();
        if (player.InventoryVersion != request.InventoryVersion) return Conflict(new { Error = "InventoryVersionConflict" });

        // Keep account/progression fields from SQL. Only inventory fields come from this request.
        var data = PlayerJson.Read(player.PlayerJson);
        if (Guid.Parse(data["MainStashContainerGUID"]!.GetValue<string>())
            != Guid.Parse(request.PlayerData["MainStashContainerGUID"]!.GetValue<string>()))
            return BadRequest(new { Error = "MainStashMismatch" });
        data["StashContainers"] = request.PlayerData["StashContainers"]!.DeepClone();
        data["EquippedItems"] = request.PlayerData["EquippedItems"]!.DeepClone();
        data["StashItems"] = new System.Text.Json.Nodes.JsonArray();
        data["InstalledStashBoxes"] = new System.Text.Json.Nodes.JsonArray();
        player.PlayerJson = data.ToJsonString();
        player.InventoryVersion++;
        player.UpdatedAt = DateTime.UtcNow;
        try { await context.SaveChangesAsync(ct); }
        catch (DbUpdateConcurrencyException) { return Conflict(new { Error = "InventoryVersionConflict" }); }
        if (logout) sessions.Remove(Request);
        return Ok(new { player.InventoryVersion });
    }
}
