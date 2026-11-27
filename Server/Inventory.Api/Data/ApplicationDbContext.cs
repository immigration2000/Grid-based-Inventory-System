using Inventory.Api.Models;
using Microsoft.EntityFrameworkCore;

namespace Inventory.Api.Data;

public class ApplicationDbContext : DbContext
{
    public DbSet<PlayerAccount> Players => Set<PlayerAccount>();

    public ApplicationDbContext(DbContextOptions<ApplicationDbContext> options) : base(options) { }

    protected override void OnModelCreating(ModelBuilder modelBuilder)
    {
        // Match UE's account string exactly, including case.
        // SQLite already uses case-sensitive BINARY collation by default.
        if (Database.IsSqlServer())
            modelBuilder.Entity<PlayerAccount>().Property(p => p.UserID)
                .UseCollation("Latin1_General_100_BIN2");
    }
}
