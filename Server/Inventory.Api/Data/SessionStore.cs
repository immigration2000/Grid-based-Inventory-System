using System.Security.Cryptography;
using Microsoft.Extensions.Caching.Memory;

namespace Inventory.Api.Data;

// Local study server: sessions expire after 8 hours and are cleared on restart.
public class SessionStore
{
    private readonly IMemoryCache cache;

    public SessionStore(IMemoryCache cache)
    {
        this.cache = cache;
    }

    public string Create(string userID)
    {
        string token = Convert.ToHexString(RandomNumberGenerator.GetBytes(32));
        cache.Set("session:" + token, userID, TimeSpan.FromHours(8));
        return token;
    }

    public string? GetUserID(HttpRequest request)
    {
        string header = request.Headers.Authorization.ToString();
        if (!header.StartsWith("Bearer ", StringComparison.OrdinalIgnoreCase)) return null;
        string token = header[7..];
        if (token.Length != 64 || !token.All(Uri.IsHexDigit)) return null;
        return cache.Get<string>("session:" + token);
    }

    public void Remove(HttpRequest request)
    {
        string header = request.Headers.Authorization.ToString();
        if (header.StartsWith("Bearer ", StringComparison.OrdinalIgnoreCase))
            cache.Remove("session:" + header[7..]);
    }
}
