using System.ComponentModel.DataAnnotations;
using System.Text.Json.Nodes;

namespace Inventory.Api.Models;

// One account owns one inventory snapshot. Item-level tables can be added later.
public class PlayerAccount
{
    [Key, MaxLength(64)]
    public string UserID { get; set; } = "";
    [MaxLength(512)]
    public string PasswordHash { get; set; } = "";
    public string PlayerJson { get; set; } = "{}";
    [ConcurrencyCheck]
    public long InventoryVersion { get; set; } = 1;
    public DateTime UpdatedAt { get; set; } = DateTime.UtcNow;
}

public class LoginRequest
{
    [Required, StringLength(64, MinimumLength = 1)]
    public string UserID { get; set; } = "";
    [Required, StringLength(128, MinimumLength = 1)]
    public string UserPW { get; set; } = "";
}

public class SaveInventoryRequest
{
    [Range(1, long.MaxValue)]
    public long InventoryVersion { get; set; }
    [Required]
    public JsonObject PlayerData { get; set; } = null!;
}
