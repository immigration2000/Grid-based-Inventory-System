using Inventory.Api.Data;
using Inventory.Api.Models;
using Microsoft.AspNetCore.Identity;
using Microsoft.AspNetCore.Mvc;
using Microsoft.EntityFrameworkCore;

namespace Inventory.Api.Controllers;

[ApiController]
[Route("api/login")]
public class LoginController : ControllerBase
{
    private readonly ApplicationDbContext context;
    private readonly SessionStore sessions;
    private readonly PasswordHasher<PlayerAccount> hasher;

    public LoginController(ApplicationDbContext context, SessionStore sessions, PasswordHasher<PlayerAccount> hasher)
    {
        this.context = context;
        this.sessions = sessions;
        this.hasher = hasher;
    }

    [HttpPost]
    public async Task<IActionResult> Login([FromBody] LoginRequest request, CancellationToken ct)
    {
        PlayerAccount? player = await context.Players.AsNoTracking()
            .SingleOrDefaultAsync(p => p.UserID == request.UserID, ct);
        if (player == null || hasher.VerifyHashedPassword(player, player.PasswordHash, request.UserPW)
            == PasswordVerificationResult.Failed)
            return Unauthorized(new { Error = "InvalidCredentials" });

        string token = sessions.Create(player.UserID);
        return Ok(PlayerJson.Response(player, token));
    }
}
