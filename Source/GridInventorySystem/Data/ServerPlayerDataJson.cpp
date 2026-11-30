#include "Data/JsonHelper.h"
#include "Dom/JsonObject.h"

namespace
{
bool StringField(const FJsonObject& Json, const TCHAR* Field, FString& Out)
{
    return Json.HasTypedField<EJson::String>(Field) && Json.TryGetStringField(Field, Out);
}

bool BoolField(const FJsonObject& Json, const TCHAR* Field, bool& Out)
{
    return Json.HasTypedField<EJson::Boolean>(Field) && Json.TryGetBoolField(Field, Out);
}

bool ObjectField(const FJsonObject& Json, const TCHAR* Field, TSharedPtr<FJsonObject>& Out)
{
    const TSharedPtr<FJsonObject>* Value = nullptr;
    if (!Json.TryGetObjectField(Field, Value) || !Value || !Value->IsValid()) return false;
    Out = *Value;
    return true;
}

bool IntField(const FJsonObject& Json, const TCHAR* Field, int32& Out, int32 Minimum = 0)
{
    double Value = 0;
    if (!Json.HasTypedField<EJson::Number>(Field) || !Json.TryGetNumberField(Field, Value) || !FMath::IsFinite(Value) || Value < Minimum
        || Value > MAX_int32 || Value != FMath::FloorToDouble(Value)) return false;
    Out = static_cast<int32>(Value);
    return true;
}

bool GuidField(const FJsonObject& Json, const TCHAR* Field, FGuid& Out, bool bNullable = false)
{
    if (bNullable && Json.HasTypedField<EJson::Null>(Field)) { Out.Invalidate(); return true; }
    FString Value;
    return StringField(Json, Field, Value) && FGuid::Parse(Value, Out) && Out.IsValid();
}

bool DateField(const FJsonObject& Json, const TCHAR* Field, FDateTime& Out)
{
    FString Value;
    return StringField(Json, Field, Value) && FDateTime::ParseIso8601(*Value, Out);
}

bool NullableStringField(const FJsonObject& Json, const TCHAR* Field, FString& Out)
{
    if (Json.HasTypedField<EJson::Null>(Field)) { Out.Reset(); return true; }
    return StringField(Json, Field, Out) && Out.Len() <= 128;
}

bool DecimalField(const FJsonObject& Json, const TCHAR* Field, FString& Out, bool bPositive = false)
{
    if (!StringField(Json, Field, Out) || Out.IsEmpty() || Out.Len() > 19
        || (Out.Len() > 1 && Out[0] == '0') || (bPositive && Out == TEXT("0"))) return false;
    for (TCHAR Digit : Out) if (Digit < '0' || Digit > '9') return false;
    return Out.Len() < 19 || Out.Compare(TEXT("9223372036854775807"), ESearchCase::CaseSensitive) <= 0;
}

bool ReadProfile(const FJsonObject& Json, const FGuid& ExpectedId, FServerPlayerProfile& Out)
{
    return GuidField(Json, TEXT("playerId"), Out.PlayerId) && Out.PlayerId == ExpectedId
        && StringField(Json, TEXT("nickname"), Out.Nickname) && Out.Nickname.Len() <= 64
        && IntField(Json, TEXT("level"), Out.Level)
        && DecimalField(Json, TEXT("experience"), Out.Experience)
        && NullableStringField(Json, TEXT("avatarId"), Out.AvatarId)
        && NullableStringField(Json, TEXT("dogtagImageId"), Out.DogtagImageId);
}

bool ReadBlackSite(const FJsonObject& Json, FBlackSiteLevels& Out)
{
    return IntField(Json, TEXT("stashLevel"), Out.StashLevel)
        && IntField(Json, TEXT("commandCenterLevel"), Out.CommandCenterLevel)
        && IntField(Json, TEXT("trainingCenterLevel"), Out.TrainingCenterLevel)
        && IntField(Json, TEXT("firingRangeLevel"), Out.FiringRangeLevel)
        && IntField(Json, TEXT("divingCenterLevel"), Out.DivingCenterLevel)
        && IntField(Json, TEXT("collectionRoomLevel"), Out.CollectionRoomLevel)
        && IntField(Json, TEXT("decontaminationRoomLevel"), Out.DecontaminationRoomLevel);
}

bool ReadCrafting(const FJsonObject& Json, TArray<FServerCraftingJob>& Out)
{
    const TArray<TSharedPtr<FJsonValue>>* Jobs = nullptr;
    if (!Json.TryGetArrayField(TEXT("crafting"), Jobs) || !Jobs) return false;
    TSet<FGuid> Seen;
    for (const auto& Value : *Jobs)
    {
        const TSharedPtr<FJsonObject>* Job = nullptr;
        FServerCraftingJob Result;
        FString Status;
        if (!Value.IsValid() || !Value->TryGetObject(Job) || !Job || !Job->IsValid()
            || !GuidField(**Job, TEXT("jobId"), Result.JobId) || Seen.Contains(Result.JobId)
            || !StringField(**Job, TEXT("facilityId"), Result.FacilityId) || Result.FacilityId.IsEmpty()
            || !StringField(**Job, TEXT("recipeId"), Result.RecipeId) || Result.RecipeId.IsEmpty()
            || !IntField(**Job, TEXT("quantity"), Result.Quantity, 1)
            || !DateField(**Job, TEXT("startedAt"), Result.StartedAt)
            || !DateField(**Job, TEXT("completesAt"), Result.CompletesAt) || Result.CompletesAt < Result.StartedAt
            || !StringField(**Job, TEXT("status"), Status)) return false;
        if (Status == TEXT("InProgress")) Result.Status = EServerCraftingStatus::InProgress;
        else if (Status == TEXT("ReadyToClaim")) Result.Status = EServerCraftingStatus::ReadyToClaim;
        else if (Status == TEXT("Claimed")) Result.Status = EServerCraftingStatus::Claimed;
        else if (Status == TEXT("Cancelled")) Result.Status = EServerCraftingStatus::Cancelled;
        else return false;
        Seen.Add(Result.JobId);
        Out.Add(MoveTemp(Result));
    }
    return true;
}

bool ReadInventory(const TSharedPtr<FJsonObject>& Json, const FString& UserID,
    FServerInventorySnapshot& Out, FPlayerData& Legacy)
{
    int64 Revision = 0;
    if (!IntField(*Json, TEXT("schemaVersion"), Out.SchemaVersion)
        || !StringField(*Json, TEXT("definitionVersion"), Out.DefinitionVersion)
        || !StringField(*Json, TEXT("rulesVersion"), Out.RulesVersion) || Out.RulesVersion.IsEmpty()
        || !StringField(*Json, TEXT("inventoryScope"), Out.InventoryScope)
        || !DecimalField(*Json, TEXT("revision"), Out.Revision, true)
        || !UJsonHelper::MakePlayerDataFromInventoryV1(Json, UserID, Legacy, Revision)) return false;

    // Reuse the existing validator/adapter and retain the server's flat item order.
    TMap<FGuid, FInventoryItem> Items;
    for (const auto& Container : Legacy.StashContainers)
    {
        for (const auto& Item : Container.Items) Items.Add(Item.ItemGUID, Item);
        if (Container.InstalledBoxItem.ItemGUID.IsValid())
            Items.Add(Container.InstalledBoxItem.ItemGUID, Container.InstalledBoxItem);
    }
    for (const auto& Item : Legacy.EquippedItems) Items.Add(Item.ItemGUID, Item);
    for (const auto& Value : Json->GetArrayField(TEXT("items")))
    {
        FGuid Id;
        if (!GuidField(*Value->AsObject(), TEXT("itemId"), Id)) return false;
        const FInventoryItem* Item = Items.Find(Id);
        if (!Item) return false;
        Out.Items.Add(*Item);
    }
    for (const auto& Value : Json->GetArrayField(TEXT("containers")))
    {
        const auto& Object = *Value->AsObject();
        FServerInventoryContainer Container;
        FString Tag;
        const TArray<TSharedPtr<FJsonValue>>* Grids = nullptr;
        if (!GuidField(Object, TEXT("containerId"), Container.ContainerId)
            || !GuidField(Object, TEXT("ownerItemId"), Container.OwnerItemId, true)
            || !StringField(Object, TEXT("layoutId"), Container.LayoutId)
            || !StringField(Object, TEXT("storageTag"), Tag)
            || !IntField(Object, TEXT("level"), Container.Level)
            || !BoolField(Object, TEXT("isAccessible"), Container.bIsAccessible)
            || !Object.TryGetArrayField(TEXT("grids"), Grids) || !Grids || Grids->IsEmpty()) return false;
        Container.StorageTag = FGameplayTag::RequestGameplayTag(FName(*Tag), false);
        for (const auto& GridValue : *Grids)
        {
            const TSharedPtr<FJsonObject>* Grid = nullptr;
            FIntPoint Size;
            if (!GridValue.IsValid() || !GridValue->TryGetObject(Grid) || !Grid || !Grid->IsValid()
                || !IntField(**Grid, TEXT("width"), Size.X, 1) || !IntField(**Grid, TEXT("height"), Size.Y, 1)) return false;
            Container.Grids.Add(Size);
        }
        Out.Containers.Add(MoveTemp(Container));
    }
    for (const auto& Value : Json->GetArrayField(TEXT("slots")))
    {
        const auto& Object = *Value->AsObject();
        FServerInventorySlot Slot;
        FString Tag;
        if (!StringField(Object, TEXT("slotTag"), Tag) || !GuidField(Object, TEXT("itemId"), Slot.ItemId, true)) return false;
        Slot.SlotTag = FGameplayTag::RequestGameplayTag(FName(*Tag), false);
        Out.Slots.Add(Slot);
    }
    return true;
}

bool ReadRuntime(const FJsonObject& Json, FServerPlayerRuntime& Out)
{
    TSharedPtr<FJsonObject> Login, Matching, Raid;
    if (!ObjectField(Json, TEXT("login"), Login) || !ObjectField(Json, TEXT("matching"), Matching)
        || !ObjectField(Json, TEXT("raid"), Raid)
        || !GuidField(Json, TEXT("currentPartyId"), Out.CurrentPartyId, true)
        || !BoolField(*Login, TEXT("isLoggedIn"), Out.Login.bIsLoggedIn) || !Out.Login.bIsLoggedIn
        || !DateField(*Login, TEXT("loggedInAt"), Out.Login.LoggedInAt)
        || !DateField(*Login, TEXT("expiresAt"), Out.Login.ExpiresAt)
        || !DateField(*Login, TEXT("lastSeenAt"), Out.Login.LastSeenAt)
        || Out.Login.ExpiresAt <= Out.Login.LoggedInAt || Out.Login.LastSeenAt < Out.Login.LoggedInAt) return false;

    FString MatchingStatus, RaidStatus;
    if (!StringField(*Matching, TEXT("status"), MatchingStatus)) return false;
    if (MatchingStatus == TEXT("Idle"))
    {
        if (!Matching->HasTypedField<EJson::Null>(TEXT("reservation"))) return false;
    }
    else if (MatchingStatus == TEXT("Matching"))
    {
        TSharedPtr<FJsonObject> Reservation;
        auto& Result = Out.Matching.Reservation;
        Out.Matching.Status = EServerMatchingStatus::Matching;
        if (!ObjectField(*Matching, TEXT("reservation"), Reservation)
            || !GuidField(*Reservation, TEXT("raidId"), Result.RaidId)
            || !GuidField(*Reservation, TEXT("entryId"), Result.EntryId)
            || !StringField(*Reservation, TEXT("mapId"), Result.MapId) || Result.MapId.IsEmpty()
            || !StringField(*Reservation, TEXT("status"), Result.Status) || Result.Status != TEXT("Reserved")
            || !DateField(*Reservation, TEXT("createdAt"), Result.CreatedAt)) return false;
    }
    else return false;
    if (!StringField(*Raid, TEXT("status"), RaidStatus) || !GuidField(*Raid, TEXT("raidId"), Out.Raid.RaidId, true)) return false;
    if (RaidStatus == TEXT("None")) Out.Raid.Status = EServerRaidStatus::None;
    else if (RaidStatus == TEXT("Preparing")) Out.Raid.Status = EServerRaidStatus::Preparing;
    else if (RaidStatus == TEXT("Joining")) Out.Raid.Status = EServerRaidStatus::Joining;
    else if (RaidStatus == TEXT("InRaid")) Out.Raid.Status = EServerRaidStatus::InRaid;
    else if (RaidStatus == TEXT("Finished")) Out.Raid.Status = EServerRaidStatus::Finished;
    else return false;
    return (Out.Raid.Status == EServerRaidStatus::None) == !Out.Raid.RaidId.IsValid();
}
}

bool UJsonHelper::MakePlayerDataFromServer(const TSharedPtr<FJsonObject>& Json,
    const FString& UserID, const FGuid& ExpectedPlayerId,
    FServerPlayerData& OutResult, FPlayerData& OutInventoryPlayerData)
{
    if (!Json.IsValid() || UserID.IsEmpty() || !ExpectedPlayerId.IsValid()) return false;
    FServerPlayerData Result;
    FPlayerData Legacy;
    TSharedPtr<FJsonObject> Profile, BlackSite, Inventory, Runtime;
    if (!IntField(*Json, TEXT("schemaVersion"), Result.SchemaVersion) || Result.SchemaVersion != 1
        || !ObjectField(*Json, TEXT("profile"), Profile) || !ReadProfile(*Profile, ExpectedPlayerId, Result.Profile)
        || !ObjectField(*Json, TEXT("blackSite"), BlackSite) || !ReadBlackSite(*BlackSite, Result.BlackSite)
        || !ReadCrafting(*Json, Result.Crafting)
        || !ObjectField(*Json, TEXT("inventory"), Inventory) || !ReadInventory(Inventory, UserID, Result.Inventory, Legacy)
        || !ObjectField(*Json, TEXT("runtime"), Runtime) || !ReadRuntime(*Runtime, Result.Runtime)) return false;
    Legacy.Level = Result.Profile.Level;
    Legacy.BlackSiteLevels = Result.BlackSite;
    OutResult = MoveTemp(Result);
    OutInventoryPlayerData = MoveTemp(Legacy);
    return true;
}
