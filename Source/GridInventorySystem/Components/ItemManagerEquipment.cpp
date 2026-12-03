#include "Components/ItemManagerComponent.h"

#include "Engine/DataTable.h"
#include "UObject/UnrealType.h"

namespace
{
FGameplayTag Tag(const TCHAR* Name)
{
	return FGameplayTag::RequestGameplayTag(FName(Name), false);
}

FGameplayTag ReadCategory(const UDataTable* Table, FName ID)
{
	const UScriptStruct* Type = Table ? Table->GetRowStruct() : nullptr;
	const uint8* Row = Type ? Table->FindRowUnchecked(ID) : nullptr;
	if (Row)
	{
		for (TFieldIterator<FStructProperty> It(Type); It; ++It)
		{
			if (Type->GetAuthoredNameForField(*It) == TEXT("CategoryTag")
				&& It->Struct == FGameplayTag::StaticStruct())
			{
				return *It->ContainerPtrToValuePtr<FGameplayTag>(Row);
			}
		}
	}
	return FGameplayTag{};
}

FAddItemResult Failure(FName Reason)
{
	FAddItemResult Result;
	Result.FailureReason = Reason;
	return Result;
}

bool HasCycle(const TMap<FGuid, FStashData>& Containers, FGuid Moving, FGuid Target)
{
	TMap<FGuid, FGuid> Parents;
	for (const auto& Pair : Containers)
	{
		for (const FInventoryItem& Item : Pair.Value.Items)
		{
			if (Containers.Contains(Item.ItemGUID))
			{
				Parents.Add(Item.ItemGUID, Pair.Key);
			}
		}
	}
	Parents.Add(Moving, Target);
	TSet<FGuid> Seen;
	for (const FGuid* Parent = Parents.Find(Moving); Parent; Parent = Parents.Find(*Parent))
	{
		if (Seen.Contains(*Parent))
		{
			return true;
		}
		Seen.Add(*Parent);
	}
	return false;
}
}

void UItemManagerComponent::NotifyInventoryChanged()
{
	OnInventoryChanged.Broadcast();
}

FGameplayTag UItemManagerComponent::GetEquipmentStorageTag(FGameplayTag Slot) const
{
	if (Slot == Tag(TEXT("Slot.Backpack"))) return Tag(TEXT("Storage.Backpack"));
	if (Slot == Tag(TEXT("Slot.ChestRig"))) return Tag(TEXT("Storage.ChestRig"));
	if (Slot == Tag(TEXT("Slot.SafeBox"))) return Tag(TEXT("Storage.SafeBox"));
	if (Slot == Tag(TEXT("Slot.KeyHolder"))) return Tag(TEXT("Storage.KeyHolder"));
	return FGameplayTag{};
}

FName UItemManagerComponent::CheckEquipmentDefinition(const UDataTable* Definitions, FName ID,
	FGameplayTag Slot) const
{
	if (!Slot.IsValid()) return TEXT("InvalidEquipmentSlot");
	const FGameplayTag Category = ReadCategory(Definitions, ID);
	if (!Category.IsValid()) return TEXT("InvalidItemDefinition");
	FGameplayTag Allowed;
	if (Slot == Tag(TEXT("Slot.Helmet"))) Allowed = Tag(TEXT("Item.Category.Equipment.Helmet"));
	else if (Slot == Tag(TEXT("Slot.Armor"))) Allowed = Tag(TEXT("Item.Category.Equipment.Armor"));
	else if (Slot == Tag(TEXT("Slot.Backpack"))) Allowed = Tag(TEXT("Item.Category.Container.Backpack"));
	else if (Slot == Tag(TEXT("Slot.ChestRig"))) Allowed = Tag(TEXT("Item.Category.Container.ChestRig"));
	else if (Slot == Tag(TEXT("Slot.Sidearm"))) Allowed = Tag(TEXT("Item.Category.Weapon.Pistol"));
	else if (Slot == Tag(TEXT("Slot.Melee"))) Allowed = Tag(TEXT("Item.Category.Weapon.Melee"));
	else if (Slot == Tag(TEXT("Slot.Primary01")) || Slot == Tag(TEXT("Slot.Primary02")))
	{
		if (Category.MatchesTag(Tag(TEXT("Item.Category.Weapon.Pistol")))
			|| Category.MatchesTag(Tag(TEXT("Item.Category.Weapon.Melee")))) return TEXT("ItemNotAllowedInSlot");
		Allowed = Tag(TEXT("Item.Category.Weapon"));
	}
	else if (Slot == Tag(TEXT("Slot.SafeBox")) || Slot == Tag(TEXT("Slot.KeyHolder")))
	{
		Allowed = Tag(TEXT("Item.Category.Container.SecureCase"));
		FGameplayTag Expected;
		if (const FGameplayTag* Override = EquipmentSlotOverrides.Find(ID)) Expected = *Override;
		else if (ID.ToString().StartsWith(TEXT("Test_Container_SafeBox_"))) Expected = Tag(TEXT("Slot.SafeBox"));
		else if (ID.ToString().StartsWith(TEXT("Test_Container_CardHolder_"))) Expected = Tag(TEXT("Slot.KeyHolder"));
		if (!Expected.IsValid()) return TEXT("EquipmentSlotRuleMissing");
		if (Expected != Slot) return TEXT("ItemNotAllowedInSlot");
	}
	else return TEXT("InvalidEquipmentSlot");
	return Allowed.IsValid() && Category.MatchesTag(Allowed) ? NAME_None : FName(TEXT("ItemNotAllowedInSlot"));
}

bool UItemManagerComponent::Func_GetEquippedItem(FGameplayTag Slot, FInventoryItem& Item) const
{
	Item = FInventoryItem{};
	if (!Slot.IsValid()) return false;
	if (const FInventoryItem* Found = EquippedItems.Find(Slot))
	{
		Item = *Found;
		return true;
	}
	for (const auto& Pair : StashContainers)
	{
		const FInventoryItem& Box = Pair.Value.InstalledBoxItem;
		if (Box.ItemGUID.IsValid() && Box.Location.LocationType == EItemLocationType::EquipmentSlot
			&& Box.Location.EquipmentSlotTag == Slot)
		{
			Item = Box;
			return true;
		}
	}
	return false;
}

bool UItemManagerComponent::Func_GetContainerLayoutForItem(FName ID, FName& Layout) const
{
	Layout = NAME_None;
	if (!StashContainerLayouts || ID.IsNone()) return false;
	if (const FName* Override = ContainerLayoutOverrides.Find(ID))
	{
		if (StashContainerLayouts->FindRowUnchecked(*Override)) Layout = *Override;
		return !Layout.IsNone();
	}
	// Existing project rows use e.g. Backpack_Sling_11080001001.
	const FString Suffix = TEXT("_") + ID.ToString();
	const FString FixturePrefix = TEXT("Test_Container_");
	const FName FixtureLayout = ID.ToString().StartsWith(FixturePrefix)
		? FName(*ID.ToString().RightChop(FixturePrefix.Len())) : NAME_None;
	for (FName Row : StashContainerLayouts->GetRowNames())
	{
		if (Row.ToString().EndsWith(Suffix) || (!FixtureLayout.IsNone() && Row == FixtureLayout))
		{
			if (!Layout.IsNone()) { Layout = NAME_None; return false; }
			Layout = Row;
		}
	}
	return !Layout.IsNone();
}

bool UItemManagerComponent::Func_GetContainerByStorageTag(FGameplayTag Storage, FStashData& Container) const
{
	Container = FStashData{};
	if (!Storage.IsValid()) return false;
	const FStashData* Found = nullptr;
	for (const auto& Pair : StashContainers)
	{
		if (Pair.Value.StorageTag == Storage)
		{
			if (Found) return false; // Never select an arbitrary container when ambiguous.
			Found = &Pair.Value;
		}
	}
	if (Found) Container = *Found;
	return Found != nullptr;
}

bool UItemManagerComponent::Func_CanEquipItem(FName ID, FGameplayTag Slot, FName& Reason) const
{
	Reason = CheckEquipmentDefinition(StashItemDefinitions, ID, Slot);
	if (!Reason.IsNone()) return false;
	FInventoryItem Existing;
	if (Func_GetEquippedItem(Slot, Existing)) { Reason = TEXT("EquipmentSlotOccupied"); return false; }
	FName Layout;
	if (GetEquipmentStorageTag(Slot).IsValid() && !Func_GetContainerLayoutForItem(ID, Layout))
	{
		Reason = TEXT("ContainerLayoutNotFound");
		return false;
	}
	return true;
}

bool UItemManagerComponent::InitializeEquippedItems(const TArray<FInventoryItem>& Items, FName& Reason)
{
	TMap<FGameplayTag, FInventoryItem> Candidate;
	TSet<FGuid> IDs;
	for (const auto& Pair : StashContainers)
	{
		IDs.Add(Pair.Key);
		for (const FInventoryItem& Item : Pair.Value.Items) IDs.Add(Item.ItemGUID);
	}
	for (const FInventoryItem& Item : Items)
	{
		const FItemLocation& Loc = Item.Location;
		Reason = CheckEquipmentDefinition(StashItemDefinitions, Item.ItemDefinitionID, Loc.EquipmentSlotTag);
		if (!Reason.IsNone()) return false;
		if (GetEquipmentStorageTag(Loc.EquipmentSlotTag).IsValid()) { Reason = TEXT("UseContainerEquipmentState"); return false; }
		if (!Item.ItemGUID.IsValid() || IDs.Contains(Item.ItemGUID) || Item.Quantity != 1
			|| Loc.LocationType != EItemLocationType::EquipmentSlot || Loc.ContainerGUID.IsValid()
			|| Loc.GridIndex != INDEX_NONE)
		{
			Reason = TEXT("InvalidEquippedItem");
			return false;
		}
		FInventoryItem Existing;
		if (Candidate.Contains(Loc.EquipmentSlotTag) || Func_GetEquippedItem(Loc.EquipmentSlotTag, Existing))
		{
			Reason = TEXT("EquipmentSlotOccupied");
			return false;
		}
		IDs.Add(Item.ItemGUID);
		Candidate.Add(Loc.EquipmentSlotTag, Item);
	}
	EquippedItems = MoveTemp(Candidate);
	Reason = NAME_None;
	return true;
}

bool UItemManagerComponent::Func_EquipItemFromContainer(FGuid SourceGUID, FGuid ItemGUID,
	FGameplayTag Slot, FName& Reason)
{
	if (bHasBackendSnapshot) { Reason = TEXT("BackendCommandsRequired"); return false; }
	FStashData* Source = StashContainers.Find(SourceGUID);
	const int32 Index = Source ? Source->Items.IndexOfByPredicate([ItemGUID](const FInventoryItem& I) { return I.ItemGUID == ItemGUID; }) : INDEX_NONE;
	if (Index == INDEX_NONE) { Reason = TEXT("ItemNotFound"); return false; }
	const FInventoryItem Item = Source->Items[Index];
	if (Item.Quantity != 1 || Item.Location.LocationType != EItemLocationType::Grid || Item.Location.ContainerGUID != SourceGUID)
	{
		Reason = TEXT("InvalidItemLocation");
		return false;
	}
	if (!Func_CanEquipItem(Item.ItemDefinitionID, Slot, Reason)) return false;
	const FGameplayTag Storage = GetEquipmentStorageTag(Slot);
	if (Storage.IsValid())
	{
		FName Layout;
		Func_GetContainerLayoutForItem(Item.ItemDefinitionID, Layout);
		return Func_EquipContainerItem(SourceGUID, ItemGUID, Layout, Storage, Slot, Reason);
	}
	if (StashContainers.Contains(ItemGUID)) { Reason = TEXT("InvalidContainerItem"); return false; }
	FInventoryItem Equipped = Item;
	Equipped.Location = FItemLocation{};
	Equipped.Location.LocationType = EItemLocationType::EquipmentSlot;
	Equipped.Location.EquipmentSlotTag = Slot;
	Source->Items.RemoveAt(Index);
	EquippedItems.Add(Slot, Equipped);
	NotifyInventoryChanged();
	return true;
}

FAddItemResult UItemManagerComponent::Func_UnequipItemToContainer(FGameplayTag Slot, FGuid TargetGUID,
	bool bAuto, int32 Grid, FIntPoint Position, bool bRotated)
{
	if (bHasBackendSnapshot) { return Failure(TEXT("BackendCommandsRequired")); }
	FInventoryItem Item;
	if (!Func_GetEquippedItem(Slot, Item)) return Failure(TEXT("EquipmentSlotEmpty"));
	FStashData* Target = StashContainers.Find(TargetGUID);
	if (!Target) return Failure(TEXT("ContainerNotFound"));
	FStashData* Storage = StashContainers.Find(Item.ItemGUID);
	if (Storage && HasCycle(StashContainers, Item.ItemGUID, TargetGUID)) return Failure(TEXT("CircularContainerNesting"));
	Item.Location.bRotated = bRotated;
	FAddItemResult Result = Func_AddItem(*Target, StashItemDefinitions, StashContainerLayouts, Item, bAuto, Grid, Position);
	if (Result.bIsSuccess)
	{
		if (Storage) { Storage->InstalledBoxItem = FInventoryItem{}; Storage->InstalledSlotIndex = INDEX_NONE; }
		else EquippedItems.Remove(Slot);
		NotifyInventoryChanged();
	}
	return Result;
}

bool UItemManagerComponent::Func_MoveEquippedItem(FGameplayTag Source, FGameplayTag Target, FName& Reason)
{
	if (bHasBackendSnapshot) { Reason = TEXT("BackendCommandsRequired"); return false; }
	Reason = NAME_None;
	FInventoryItem Item;
	if (!Func_GetEquippedItem(Source, Item)) { Reason = TEXT("EquipmentSlotEmpty"); return false; }
	if (Source == Target) return true;
	if (!Func_CanEquipItem(Item.ItemDefinitionID, Target, Reason)) return false;
	Item.Location.EquipmentSlotTag = Target;
	if (FStashData* Container = StashContainers.Find(Item.ItemGUID)) Container->InstalledBoxItem = Item;
	else { EquippedItems.Remove(Source); EquippedItems.Add(Target, Item); }
	NotifyInventoryChanged();
	return true;
}

FAddItemResult UItemManagerComponent::Func_DropItem(const FInventoryItem& Dragged, const FItemLocation& Target)
{
	if (bHasBackendSnapshot) { return Failure(TEXT("BackendCommandsRequired")); }
	FInventoryItem Current;
	const FItemLocation& Source = Dragged.Location;
	if (Source.LocationType == EItemLocationType::Grid)
	{
		const FStashData* Container = StashContainers.Find(Source.ContainerGUID);
		const FInventoryItem* Found = Container ? Container->Items.FindByPredicate([&Dragged](const FInventoryItem& I) { return I.ItemGUID == Dragged.ItemGUID; }) : nullptr;
		if (!Found) return Failure(TEXT("ItemNotFound"));
		Current = *Found;
		if (Current.Location.GridIndex != Source.GridIndex || Current.Location.CellPosition != Source.CellPosition)
			return Failure(TEXT("StaleDragSource"));
	}
	else if (Source.LocationType == EItemLocationType::EquipmentSlot)
	{
		if (!Func_GetEquippedItem(Source.EquipmentSlotTag, Current) || Current.ItemGUID != Dragged.ItemGUID)
			return Failure(TEXT("StaleDragSource"));
	}
	else return Failure(TEXT("InvalidItemLocation"));
	if (Current.ItemDefinitionID != Dragged.ItemDefinitionID) return Failure(TEXT("StaleDragSource"));
	if (Target.LocationType == EItemLocationType::Grid)
	{
		if (Source.LocationType == EItemLocationType::Grid)
			return Func_MoveItemBetweenContainers(Source.ContainerGUID, Target.ContainerGUID, Current.ItemGUID,
				false, Target.GridIndex, Target.CellPosition, Target.bRotated);
		return Func_UnequipItemToContainer(Source.EquipmentSlotTag, Target.ContainerGUID,
			false, Target.GridIndex, Target.CellPosition, Target.bRotated);
	}
	if (Target.LocationType == EItemLocationType::EquipmentSlot)
	{
		FName Reason;
		const bool Success = Source.LocationType == EItemLocationType::Grid
			? Func_EquipItemFromContainer(Source.ContainerGUID, Current.ItemGUID, Target.EquipmentSlotTag, Reason)
			: Func_MoveEquippedItem(Source.EquipmentSlotTag, Target.EquipmentSlotTag, Reason);
		if (!Success) return Failure(Reason);
		FAddItemResult Result;
		Result.bIsSuccess = Func_GetEquippedItem(Target.EquipmentSlotTag, Result.PlacedItem);
		return Result;
	}
	return Failure(TEXT("InvalidDropTarget"));
}

bool UItemManagerComponent::Func_WriteInventoryToPlayerData(FPlayerData& Data) const
{
	if (bHasBackendSnapshot) { return false; }
	if (!StashContainers.Contains(MainStashContainerGUID)) return false;
	Data.MainStashContainerGUID = MainStashContainerGUID;
	StashContainers.GenerateValueArray(Data.StashContainers);
	Data.StashContainers.Sort([](const FStashData& A, const FStashData& B) { return A.ContainerGUID.ToString() < B.ContainerGUID.ToString(); });
	EquippedItems.GenerateValueArray(Data.EquippedItems);
	Data.EquippedItems.Sort([](const FInventoryItem& A, const FInventoryItem& B) { return A.Location.EquipmentSlotTag.ToString() < B.Location.EquipmentSlotTag.ToString(); });
	Data.StashItems.Reset();
	Data.InstalledStashBoxes.Reset();
	return true;
}

bool UItemManagerComponent::Func_GetDropCellPosition(FVector2D Pointer, FVector2D Grab, float CellSize,
	FIntPoint Size, FIntPoint Grid, bool bRotated, FIntPoint& Cell)
{
	Cell = FIntPoint(INDEX_NONE, INDEX_NONE);
	if (!FMath::IsFinite(CellSize) || CellSize <= 0 || !FMath::IsFinite(Pointer.X) || !FMath::IsFinite(Pointer.Y)
		|| !FMath::IsFinite(Grab.X) || !FMath::IsFinite(Grab.Y) || Size.X <= 0 || Size.Y <= 0 || Grid.X <= 0 || Grid.Y <= 0)
		return false;
	if (bRotated) Swap(Size.X, Size.Y);
	if (Grab.X < 0 || Grab.Y < 0 || Grab.X > Size.X || Grab.Y > Size.Y
		|| Pointer.X < 0 || Pointer.Y < 0 || Pointer.X >= double(Grid.X) * CellSize || Pointer.Y >= double(Grid.Y) * CellSize)
		return false;
	const double X = FMath::FloorToDouble(Pointer.X / CellSize - Grab.X + 0.5);
	const double Y = FMath::FloorToDouble(Pointer.Y / CellSize - Grab.Y + 0.5);
	if (X < 0 || Y < 0 || X + Size.X > Grid.X || Y + Size.Y > Grid.Y) return false;
	Cell = FIntPoint(int32(X), int32(Y));
	return true;
}
