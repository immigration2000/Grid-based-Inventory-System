using System.Text.Json;
using System.Text.Json.Nodes;

namespace Inventory.Api.Data;

public static class PlayerJson
{
    public static JsonObject Read(string json) => JsonNode.Parse(json,
        new JsonNodeOptions { PropertyNameCaseInsensitive = true }) as JsonObject
        ?? throw new JsonException("Player data must be an object");

    public static JsonObject Response(Models.PlayerAccount player, string? accessToken = null)
    {
        JsonObject result = Read(player.PlayerJson);
        result["InventoryVersion"] = player.InventoryVersion;
        if (accessToken != null) result["AccessToken"] = accessToken;
        return result;
    }

    // Structural checks only. Gameplay placement/equipment rules still run in UE.
    public static string? Validate(JsonObject data, string userID)
    {
        try
        {
            if (data["UserID"]?.GetValue<string>() != userID) return "PlayerMismatch";
            Guid main = GuidValue(data["MainStashContainerGUID"]);
            if (main == Guid.Empty || data["StashContainers"] is not JsonArray containers || containers.Count == 0)
                return "MissingStashContainers";
            if (data["EquippedItems"] is not JsonArray equipment) return "MissingEquippedItems";
            var containerIDs = new HashSet<Guid>();
            var itemIDs = new HashSet<Guid>();
            var slots = new HashSet<string>();
            var installedSlots = new HashSet<int>();
            foreach (JsonNode? node in containers)
            {
                if (node is not JsonObject container) return "InvalidContainer";
                Guid id = GuidValue(container["ContainerGUID"]);
                if (id == Guid.Empty || !containerIDs.Add(id)) return "DuplicateOrInvalidContainerGUID";
                if (string.IsNullOrWhiteSpace(container["LayoutRowName"]?.GetValue<string>())) return "MissingLayout";
                int installedSlot = container["InstalledSlotIndex"]?.GetValue<int>() ?? -1;
                int level = container["ContainerLevel"]?.GetValue<int>() ?? 0;
                if (level < 0 || installedSlot < -1 || (id != main && installedSlot == 0))
                    return "InvalidStorageState";
                if (installedSlot >= 0 && !installedSlots.Add(installedSlot)) return "DuplicateInstalledSlot";
                if (id == main && installedSlot != 0) return "InvalidMainStashSlot";
                if (container["Items"] is not JsonArray items) return "MissingItems";
                foreach (JsonNode? item in items)
                {
                    if (!ValidItem(item, itemIDs) || item?["Location"] is not JsonObject location
                        || !IsType(location, "Grid", 1) || GuidValue(location["ContainerGUID"]) != id
                        || location["GridIndex"]?.GetValue<int>() is not >= 0
                        || location["CellPosition"]?["X"]?.GetValue<int>() is not >= 0
                        || location["CellPosition"]?["Y"]?.GetValue<int>() is not >= 0)
                        return "InvalidGridItem";
                }
                JsonNode? box = container["InstalledBoxItem"];
                bool hasBox = box != null && GuidValue(box["ItemGUID"]) != Guid.Empty;
                if (installedSlot > 0 && !hasBox) return "MissingInstalledBoxItem";
                if (hasBox)
                {
                    if (id == main || !ValidItem(box, itemIDs) || GuidValue(box!["ItemGUID"]) != id
                        || box["Quantity"]!.GetValue<int>() != 1) return "InvalidContainerItem";
                    if (box["Location"] is not JsonObject loc) return "InvalidContainerItemLocation";
                    if (installedSlot > 0)
                    {
                        if (!IsType(loc, "Unplaced", 0)) return "InvalidContainerItemLocation";
                    }
                    else if (!IsType(loc, "EquipmentSlot", 2) || !ValidSlot(loc, slots))
                        return "DuplicateOrInvalidSlot";
                }
            }
            if (!containerIDs.Contains(main)) return "MainStashNotFound";
            if (itemIDs.Contains(main)) return "InvalidContainerItem";
            foreach (JsonNode? item in equipment)
            {
                if (!ValidItem(item, itemIDs) || containerIDs.Contains(GuidValue(item?["ItemGUID"]))
                    || item?["Location"] is not JsonObject loc || !IsType(loc, "EquipmentSlot", 2)
                    || !ValidSlot(loc, slots)) return "InvalidEquippedItem";
            }
            return null;
        }
        catch (Exception ex) when (ex is InvalidOperationException or FormatException or JsonException or OverflowException)
        {
            return "InvalidPlayerData";
        }
    }

    private static bool ValidItem(JsonNode? item, HashSet<Guid> ids)
    {
        if (item is not JsonObject) return false;
        Guid id = GuidValue(item["ItemGUID"]);
        if (id == Guid.Empty || !ids.Add(id) || string.IsNullOrWhiteSpace(item["ItemDefinitionID"]?.GetValue<string>())
            || item["ItemDefinitionID"]?.GetValue<string>() == "None"
            || item["Quantity"]?.GetValue<int>() is not > 0) return false;
        double max = item["MaxDurability"]?.GetValue<double>() ?? 0;
        double current = item["CurrentDurability"]?.GetValue<double>() ?? 0;
        return double.IsFinite(max) && double.IsFinite(current) && max >= 0 && current >= 0 && current <= max;
    }
    private static bool IsType(JsonObject loc, string name, int number)
        => loc["LocationType"] is JsonValue value && ((value.TryGetValue<int>(out int n) && n == number)
            || (value.TryGetValue<string>(out string? s) && (s == name || s == "EItemLocationType::" + name)));
    private static bool ValidSlot(JsonObject loc, HashSet<string> slots)
    {
        JsonNode? tag = loc["EquipmentSlotTag"];
        string? name = tag is JsonObject obj ? obj["TagName"]?.GetValue<string>() : tag?.GetValue<string>();
        return name != null && name.StartsWith("Slot.", StringComparison.Ordinal) && slots.Add(name);
    }
    private static Guid GuidValue(JsonNode? value)
        => Guid.TryParse(value?.GetValue<string>(), out Guid guid) ? guid : Guid.Empty;
}
