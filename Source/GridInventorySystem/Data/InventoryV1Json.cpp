#include "Data/JsonHelper.h"
#include "Dom/JsonObject.h"
#include "String/LexFromString.h"

namespace
{
bool GuidField(const FJsonObject& Json, const TCHAR* Field, FGuid& Out)
{
    FString Text;
    return Json.TryGetStringField(Field, Text) && FGuid::Parse(Text, Out) && Out.IsValid();
}
bool IntField(const FJsonObject& Json, const TCHAR* Field, int32& Out, int32 Minimum = 0)
{
    double Value;
    if (!Json.TryGetNumberField(Field, Value) || !FMath::IsFinite(Value) || Value < Minimum
        || Value > MAX_int32 || Value != FMath::FloorToDouble(Value)) return false;
    Out = static_cast<int32>(Value);
    return true;
}
bool TagField(const FJsonObject& Json, const TCHAR* Field, FGameplayTag& Out)
{
    FString Text;
    if (!Json.TryGetStringField(Field, Text)) return false;
    Out = FGameplayTag::RequestGameplayTag(FName(*Text), false);
    return Out.IsValid();
}
bool ReadLocation(const FJsonObject& Json, FItemLocation& Out)
{
    FString Type;
    if (!Json.TryGetStringField(TEXT("type"), Type)) return false;
    if (Type == TEXT("EquipmentSlot"))
    {
        Out.LocationType = EItemLocationType::EquipmentSlot;
        return TagField(Json, TEXT("slotTag"), Out.EquipmentSlotTag);
    }
    if (Type != TEXT("Grid")) return false;
    Out.LocationType = EItemLocationType::Grid;
    const TSharedPtr<FJsonObject>* Point;
    return GuidField(Json, TEXT("containerId"), Out.ContainerGUID)
        && IntField(Json, TEXT("gridIndex"), Out.GridIndex)
        && Json.TryGetObjectField(TEXT("cellPosition"), Point) && Point && Point->IsValid()
        && IntField(**Point, TEXT("x"), Out.CellPosition.X)
        && IntField(**Point, TEXT("y"), Out.CellPosition.Y)
        && Json.TryGetBoolField(TEXT("rotated"), Out.bRotated);
}
}

bool UJsonHelper::MakePlayerDataFromInventoryV1(const TSharedPtr<FJsonObject>& Json,
    const FString& UserID, FPlayerData& OutResult, int64& OutRevision)
{
    if (!Json.IsValid() || UserID.IsEmpty()) return false;
    int32 Schema;
    FString RevisionText, Scope, DefinitionVersion;
    int64 Revision = 0;
    if (!IntField(*Json, TEXT("schemaVersion"), Schema) || Schema != 1
        || !Json->TryGetStringField(TEXT("inventoryScope"), Scope) || Scope != TEXT("persistent:self")
        || !Json->TryGetStringField(TEXT("definitionVersion"), DefinitionVersion) || DefinitionVersion.IsEmpty()
        || !Json->TryGetStringField(TEXT("revision"), RevisionText) || RevisionText.IsEmpty()
        || RevisionText.Len() > 19) return false;
    for (TCHAR Character : RevisionText) if (Character < '0' || Character > '9') return false;
    if (!LexTryParseString(Revision, *RevisionText) || Revision <= 0) return false;
    const TArray<TSharedPtr<FJsonValue>>* Containers;
    const TArray<TSharedPtr<FJsonValue>>* Items;
    const TArray<TSharedPtr<FJsonValue>>* Slots;
    if (!Json->TryGetArrayField(TEXT("containers"), Containers) || !Containers
        || !Json->TryGetArrayField(TEXT("items"), Items) || !Items
        || !Json->TryGetArrayField(TEXT("slots"), Slots) || !Slots) return false;

    FPlayerData Result;
    Result.UserID = UserID; // M1 has no account progression endpoint; retain native zero defaults.
    TMap<FGuid, int32> ContainerIndices;
    TMap<FGuid, FGuid> ContainerOwners;
    for (const auto& Value : *Containers)
    {
        const TSharedPtr<FJsonObject>* Object;
        if (!Value.IsValid() || !Value->TryGetObject(Object) || !Object || !Object->IsValid()) return false;
        FStashData Container;
        FString Layout;
        if (!GuidField(**Object, TEXT("containerId"), Container.ContainerGUID)
            || ContainerIndices.Contains(Container.ContainerGUID)
            || !(*Object)->TryGetStringField(TEXT("layoutId"), Layout) || Layout.IsEmpty()
            || !TagField(**Object, TEXT("storageTag"), Container.StorageTag)
            || !IntField(**Object, TEXT("level"), Container.ContainerLevel)) return false;
        Container.LayoutRowName = FName(*Layout);
        FGuid Owner;
        if ((*Object)->HasTypedField<EJson::String>(TEXT("ownerItemId")))
        {
            if (!GuidField(**Object, TEXT("ownerItemId"), Owner) || Owner != Container.ContainerGUID) return false;
            ContainerOwners.Add(Container.ContainerGUID, Owner);
        }
        else if (!(*Object)->HasTypedField<EJson::Null>(TEXT("ownerItemId"))) return false;
        if (Container.StorageTag.MatchesTagExact(FGameplayTag::RequestGameplayTag(TEXT("Storage.Stash.Main"), false)))
        {
            if (Owner.IsValid() || Result.MainStashContainerGUID.IsValid()) return false;
            Result.MainStashContainerGUID = Container.ContainerGUID;
            Container.InstalledSlotIndex = 0;
        }
        else if (!Owner.IsValid()) return false; // Expansion installation needs a separate v1 contract.
        ContainerIndices.Add(Container.ContainerGUID, Result.StashContainers.Add(Container));
    }
    if (!Result.MainStashContainerGUID.IsValid()) return false;
    TMap<FGuid, FInventoryItem> ParsedItems;
    for (const auto& Value : *Items)
    {
        const TSharedPtr<FJsonObject>* Object;
        if (!Value.IsValid() || !Value->TryGetObject(Object) || !Object || !Object->IsValid()) return false;
        FInventoryItem Item;
        FString Definition;
        const TSharedPtr<FJsonObject>* Location;
        if (!GuidField(**Object, TEXT("itemId"), Item.ItemGUID) || ParsedItems.Contains(Item.ItemGUID)
            || !(*Object)->TryGetStringField(TEXT("definitionId"), Definition) || Definition.IsEmpty()
            || !IntField(**Object, TEXT("quantity"), Item.Quantity, 1)
            || !(*Object)->TryGetNumberField(TEXT("maxDurability"), Item.MaxDurability)
            || !(*Object)->TryGetNumberField(TEXT("currentDurability"), Item.CurrentDurability)
            || !FMath::IsFinite(Item.MaxDurability) || !FMath::IsFinite(Item.CurrentDurability)
            || Item.CurrentDurability < 0 || Item.CurrentDurability > Item.MaxDurability
            || !(*Object)->TryGetObjectField(TEXT("location"), Location) || !Location || !Location->IsValid()
            || !ReadLocation(**Location, Item.Location)) return false;
        Item.ItemDefinitionID = FName(*Definition);
        ParsedItems.Add(Item.ItemGUID, Item);
        if (Item.Location.LocationType == EItemLocationType::Grid)
        {
            const int32* Index = ContainerIndices.Find(Item.Location.ContainerGUID);
            if (!Index) return false;
            Result.StashContainers[*Index].Items.Add(Item);
        }
        else if (const int32* Index = ContainerIndices.Find(Item.ItemGUID))
        {
            if (!ContainerOwners.Contains(Item.ItemGUID)) return false;
            Result.StashContainers[*Index].InstalledBoxItem = Item;
        }
        else Result.EquippedItems.Add(Item);
    }
    for (const auto& Pair : ContainerOwners) if (!ParsedItems.Contains(Pair.Value)) return false;
    TSet<FGameplayTag> SeenSlots;
    TSet<FGuid> SlottedItems;
    for (const auto& Value : *Slots)
    {
        const TSharedPtr<FJsonObject>* Object;
        FGameplayTag Tag;
        if (!Value.IsValid() || !Value->TryGetObject(Object) || !Object || !Object->IsValid()
            || !TagField(**Object, TEXT("slotTag"), Tag) || SeenSlots.Contains(Tag)) return false;
        SeenSlots.Add(Tag);
        if ((*Object)->HasTypedField<EJson::Null>(TEXT("itemId"))) continue;
        FGuid Id;
        if (!GuidField(**Object, TEXT("itemId"), Id) || SlottedItems.Contains(Id)) return false;
        const FInventoryItem* Item = ParsedItems.Find(Id);
        if (!Item || Item->Location.LocationType != EItemLocationType::EquipmentSlot || Item->Location.EquipmentSlotTag != Tag) return false;
        SlottedItems.Add(Id);
    }
    for (const auto& Pair : ParsedItems)
        if (Pair.Value.Location.LocationType == EItemLocationType::EquipmentSlot && !SlottedItems.Contains(Pair.Key)) return false;
    Result.StashItems = Result.StashContainers[ContainerIndices[Result.MainStashContainerGUID]].Items;
    OutResult = MoveTemp(Result);
    OutRevision = Revision;
    return true;
}
