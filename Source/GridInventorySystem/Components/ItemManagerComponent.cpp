// Fill out your copyright notice in the Description page of Project Settings.


#include "Components/ItemManagerComponent.h"

#include "Engine/DataTable.h"
#include "Math/IntRect.h"
#include "UObject/UnrealType.h"

namespace
{
template <typename PropertyType>
const PropertyType* FindRowProperty(const UScriptStruct* RowType, const TCHAR* Name)
{
	// User-defined struct properties have generated names in saved DataTables.
	for (TFieldIterator<PropertyType> Property(RowType); Property; ++Property)
	{
		if (RowType->GetAuthoredNameForField(*Property) == Name)
		{
			return *Property;
		}
	}
	return nullptr;
}

FIntPoint ReadPoint(const FStructProperty* Property, const void* Row)
{
	if (!Property)
	{
		return FIntPoint::ZeroValue;
	}

	const FIntProperty* X = FindFProperty<FIntProperty>(Property->Struct, TEXT("X"));
	const FIntProperty* Y = FindFProperty<FIntProperty>(Property->Struct, TEXT("Y"));
	if (!X || !Y)
	{
		return FIntPoint::ZeroValue;
	}

	const void* Value = Property->ContainerPtrToValuePtr<void>(Row);
	return FIntPoint(X->GetPropertyValue_InContainer(Value), Y->GetPropertyValue_InContainer(Value));
}

bool FitsInGrid(FIntPoint Position, FIntPoint Size, FIntPoint GridSize)
{
	return Size.X > 0 && Size.Y > 0 && Position.X >= 0 && Position.Y >= 0
		&& Position.X <= GridSize.X - Size.X && Position.Y <= GridSize.Y - Size.Y;
}

bool Overlaps(const FIntRect& A, const FIntRect& B)
{
	return A.Min.X < B.Max.X && B.Min.X < A.Max.X && A.Min.Y < B.Max.Y && B.Min.Y < A.Max.Y;
}

bool ReadGridSizes(const UDataTable* ContainerLayouts, FName LayoutRowName, TArray<FIntPoint>& GridSizes)
{
	const UScriptStruct* LayoutType = ContainerLayouts ? ContainerLayouts->GetRowStruct() : nullptr;
	const uint8* Layout = LayoutType ? ContainerLayouts->FindRowUnchecked(LayoutRowName) : nullptr;
	const FArrayProperty* GridsField = Layout ? FindRowProperty<FArrayProperty>(LayoutType, TEXT("Grids")) : nullptr;
	const FStructProperty* GridField = GridsField ? CastField<FStructProperty>(GridsField->Inner) : nullptr;
	const FStructProperty* GridSizeField = GridField ? FindRowProperty<FStructProperty>(GridField->Struct, TEXT("GridSize")) : nullptr;
	if (!GridSizeField)
	{
		return false;
	}

	FScriptArrayHelper GridRows(GridsField, GridsField->ContainerPtrToValuePtr<void>(Layout));
	for (int32 Index = 0; Index < GridRows.Num(); ++Index)
	{
		const FIntPoint GridSize = ReadPoint(GridSizeField, GridRows.GetRawPtr(Index));
		if (GridSize.X <= 0 || GridSize.Y <= 0)
		{
			return false;
		}
		GridSizes.Add(GridSize);
	}
	return !GridSizes.IsEmpty();
}

FAddItemResult ItemFailure(FName Reason)
{
	FAddItemResult Result;
	Result.FailureReason = Reason;
	return Result;
}

int32 FindItemIndex(const FStashData& Container, FGuid ItemGUID)
{
	if (!ItemGUID.IsValid())
	{
		return INDEX_NONE;
	}
	return Container.Items.IndexOfByPredicate([ItemGUID](const FInventoryItem& Item) { return Item.ItemGUID == ItemGUID; });
}

bool IsStoredIn(const FInventoryItem& Item, const FStashData& Container)
{
	return Container.ContainerGUID.IsValid() && Item.Location.LocationType == EItemLocationType::Grid
		&& Item.Location.ContainerGUID == Container.ContainerGUID;
}

bool IsDuplicateContainer(const FStashData& Source, const FStashData& Target)
{
	return &Source != &Target && Source.ContainerGUID.IsValid() && Source.ContainerGUID == Target.ContainerGUID;
}

bool IsEquippedContainer(const FStashData& Container)
{
	return Container.InstalledBoxItem.ItemGUID.IsValid()
		&& Container.InstalledBoxItem.Location.LocationType == EItemLocationType::EquipmentSlot
		&& Container.InstalledBoxItem.Location.EquipmentSlotTag.IsValid();
}

int32 FindOpenStashSlot(const TMap<FGuid, FStashData>& Containers)
{
	TSet<int32> UsedSlots;
	for (const auto& Entry : Containers)
	{
		UsedSlots.Add(Entry.Value.InstalledSlotIndex);
	}
	int32 Slot = 1;
	while (UsedSlots.Contains(Slot))
	{
		++Slot;
	}
	return Slot;
}

TMap<FGuid, FGuid> FindStashContainerParents(const TMap<FGuid, FStashData>& Containers)
{
	TMap<FGuid, FGuid> Parents;
	for (const auto& Entry : Containers)
	{
		for (const FInventoryItem& Item : Entry.Value.Items)
		{
			if (Containers.Contains(Item.ItemGUID))
			{
				Parents.Add(Item.ItemGUID, Entry.Key);
			}
		}
	}
	return Parents;
}

bool HasStashContainerCycle(const TMap<FGuid, FGuid>& Parents)
{
	for (const auto& Entry : Parents)
	{
		TSet<FGuid> Visited;
		for (const FGuid* Parent = Parents.Find(Entry.Key); Parent; Parent = Parents.Find(*Parent))
		{
			if (Visited.Contains(*Parent))
			{
				return true;
			}
			Visited.Add(*Parent);
		}
	}
	return false;
}

// Placement can fail after removing the original item. Commit only after all placements succeed.
struct FContainerEdit
{
	FContainerEdit(FStashData& Source, FStashData& Target)
		: SourceData(Source), TargetData(Target), WorkingSource(Source),
		  WorkingTarget(&Source == &Target ? FStashData{} : Target)
	{
	}

	FStashData& Target()
	{
		return &SourceData == &TargetData ? WorkingSource : WorkingTarget;
	}

	void Commit()
	{
		SourceData = MoveTemp(WorkingSource);
		if (&SourceData != &TargetData)
		{
			TargetData = MoveTemp(WorkingTarget);
		}
	}

	FStashData& SourceData;
	FStashData& TargetData;
	FStashData WorkingSource;
	FStashData WorkingTarget;
};
}

// Sets default values for this component's properties
UItemManagerComponent::UItemManagerComponent()
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryComponentTick.bCanEverTick = true;

	// ...
}


// Called when the game starts
void UItemManagerComponent::BeginPlay()
{
	Super::BeginPlay();

	// ...
	
}


// Called every frame
void UItemManagerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// ...
}

FAddItemResult UItemManagerComponent::Func_AddItem(FStashData& InOutStashData,
	const UDataTable* ItemDefinitions, const UDataTable* ContainerLayouts,
	const FInventoryItem& NewItem, bool bIsAutoPlace, int32 TargetGridIndex, FIntPoint TargetPosition)
{
	const FName Failure = CheckContainerInsert(InOutStashData, ItemDefinitions, NewItem.ItemDefinitionID);
	if (!Failure.IsNone())
	{
		return ItemFailure(Failure);
	}
	return AddItemToGrid(InOutStashData, ItemDefinitions, ContainerLayouts, NewItem,
		bIsAutoPlace, TargetGridIndex, TargetPosition);
}

FName UItemManagerComponent::CheckContainerInsert(const FStashData& Container, const UDataTable* ItemDefinitions,
	FName ItemDefinitionID) const
{
	const FStashData* Managed = StashContainers.Find(Container.ContainerGUID);
	const FStashData& State = Managed ? *Managed : Container;
	const bool bIsPocket = State.StorageTag.GetTagName() == FName(TEXT("Storage.Pocket"));
	if ((Managed || State.StorageTag.IsValid()) && State.InstalledSlotIndex < 0
		&& !bIsPocket && !IsEquippedContainer(State))
	{
		return TEXT("ContainerNotInstalled");
	}
	if (!StorageRules || State.InstalledSlotIndex == 0 || bIsPocket)
	{
		return NAME_None;
	}
	if (!State.StorageTag.IsValid())
	{
		return Managed ? FName(TEXT("StorageTagMissing")) : NAME_None;
	}
	const FStorageRuleRow* Rule = StorageRules->FindRow<FStorageRuleRow>(State.StorageTag.GetTagName(),
		TEXT("Inventory storage rules"), false);
	if (!Rule)
	{
		return TEXT("StorageRuleNotFound");
	}
	if (Rule->bAllowAnyItem)
	{
		return NAME_None;
	}

	const UScriptStruct* RowType = ItemDefinitions ? ItemDefinitions->GetRowStruct() : nullptr;
	const uint8* Row = RowType ? ItemDefinitions->FindRowUnchecked(ItemDefinitionID) : nullptr;
	if (!Row)
	{
		return TEXT("InvalidItemDefinition");
	}
	FGameplayTagContainer Tags;
	const FStructProperty* ItemTags = FindRowProperty<FStructProperty>(RowType, TEXT("ItemTags"));
	if (ItemTags && ItemTags->Struct == FGameplayTagContainer::StaticStruct())
	{
		Tags = *ItemTags->ContainerPtrToValuePtr<FGameplayTagContainer>(Row);
	}
	const FStructProperty* Category = FindRowProperty<FStructProperty>(RowType, TEXT("CategoryTag"));
	if (Category && Category->Struct == FGameplayTag::StaticStruct())
	{
		Tags.AddTag(*Category->ContainerPtrToValuePtr<FGameplayTag>(Row));
	}
	return Tags.HasAny(Rule->AllowedItemTags) ? NAME_None : FName(TEXT("ItemTagNotAllowed"));
}

FAddItemResult UItemManagerComponent::AddItemToGrid(FStashData& InOutStashData,
	const UDataTable* ItemDefinitions, const UDataTable* ContainerLayouts,
	const FInventoryItem& NewItem, bool bIsAutoPlace, int32 TargetGridIndex, FIntPoint TargetPosition)
{
	const UScriptStruct* DefinitionType = ItemDefinitions ? ItemDefinitions->GetRowStruct() : nullptr;
	const uint8* Definition = DefinitionType ? ItemDefinitions->FindRowUnchecked(NewItem.ItemDefinitionID) : nullptr;
	if (!Definition)
	{
		return ItemFailure(TEXT("InvalidItemDefinition"));
	}

	const FStructProperty* ItemSizeField = FindRowProperty<FStructProperty>(DefinitionType, TEXT("ItemSize"));
	const FIntProperty* StackField = FindRowProperty<FIntProperty>(DefinitionType, TEXT("MaxStack"));
	const auto GetSize = [ItemSizeField](const FInventoryItem& Item, const uint8* Row)
	{
		FIntPoint Size = ReadPoint(ItemSizeField, Row);
		if (Item.Location.bRotated)
		{
			Swap(Size.X, Size.Y);
		}
		return Size;
	};
	const FIntPoint Size = GetSize(NewItem, Definition);
	if (Size.X <= 0 || Size.Y <= 0)
	{
		return ItemFailure(TEXT("InvalidItemSize"));
	}
	if (!StackField || NewItem.Quantity < 1 || NewItem.Quantity > StackField->GetPropertyValue_InContainer(Definition))
	{
		return ItemFailure(TEXT("InvalidQuantity"));
	}

	if (NewItem.ItemGUID.IsValid() && NewItem.ItemGUID == InOutStashData.ContainerGUID)
	{
		return ItemFailure(TEXT("CannotContainSelf"));
	}

	TArray<FIntPoint> GridSizes;
	if (!ReadGridSizes(ContainerLayouts, InOutStashData.LayoutRowName, GridSizes))
	{
		return ItemFailure(TEXT("InvalidLayout"));
	}

	TArray<TArray<FIntRect>> Occupied;
	Occupied.SetNum(GridSizes.Num());
	const auto IsFree = [&Occupied](int32 GridIndex, const FIntRect& Rect)
	{
		return !Occupied[GridIndex].ContainsByPredicate([&Rect](const FIntRect& Other) { return Overlaps(Rect, Other); });
	};
	for (const FInventoryItem& Item : InOutStashData.Items)
	{
		if (NewItem.ItemGUID.IsValid() && Item.ItemGUID == NewItem.ItemGUID)
		{
			return ItemFailure(TEXT("DuplicateItem"));
		}

		const FItemLocation& Location = Item.Location;
		const uint8* Row = ItemDefinitions->FindRowUnchecked(Item.ItemDefinitionID);
		if (!Row || !IsStoredIn(Item, InOutStashData) || !GridSizes.IsValidIndex(Location.GridIndex))
		{
			return ItemFailure(TEXT("InvalidStashState"));
		}
		const FIntPoint ItemSize = GetSize(Item, Row);
		if (!FitsInGrid(Location.CellPosition, ItemSize, GridSizes[Location.GridIndex]))
		{
			return ItemFailure(TEXT("InvalidStashState"));
		}
		Occupied[Location.GridIndex].Emplace(Location.CellPosition, Location.CellPosition + ItemSize);
	}

	if (bIsAutoPlace)
	{
		TargetGridIndex = INDEX_NONE;
		for (int32 GridIndex = 0; GridIndex < GridSizes.Num() && TargetGridIndex == INDEX_NONE; ++GridIndex)
		{
			const FIntPoint LastPosition = GridSizes[GridIndex] - Size;
			if (LastPosition.X < 0 || LastPosition.Y < 0)
			{
				continue;
			}
			for (int32 Y = 0; Y <= LastPosition.Y && TargetGridIndex == INDEX_NONE; ++Y)
			{
				for (int32 X = 0; X <= LastPosition.X; ++X)
				{
					const FIntPoint Position(X, Y);
					if (IsFree(GridIndex, FIntRect(Position, Position + Size)))
					{
						TargetGridIndex = GridIndex;
						TargetPosition = Position;
						break;
					}
				}
			}
		}
		if (TargetGridIndex == INDEX_NONE)
		{
			return ItemFailure(TEXT("NoSpace"));
		}
	}
	else
	{
		if (!GridSizes.IsValidIndex(TargetGridIndex)
			|| !FitsInGrid(TargetPosition, Size, GridSizes[TargetGridIndex]))
		{
			return ItemFailure(TEXT("InvalidTargetPosition"));
		}
		if (!IsFree(TargetGridIndex, FIntRect(TargetPosition, TargetPosition + Size)))
		{
			return ItemFailure(TEXT("PositionOccupied"));
		}
	}

	FAddItemResult Result;
	Result.bIsSuccess = true;
	Result.PlacedItem = NewItem;
	if (!Result.PlacedItem.ItemGUID.IsValid())
	{
		Result.PlacedItem.ItemGUID = FGuid::NewGuid();
	}
	if (!InOutStashData.ContainerGUID.IsValid())
	{
		InOutStashData.ContainerGUID = FGuid::NewGuid();
	}

	FItemLocation& Location = Result.PlacedItem.Location;
	Location.LocationType = EItemLocationType::Grid;
	Location.ContainerGUID = InOutStashData.ContainerGUID;
	Location.GridIndex = TargetGridIndex;
	Location.CellPosition = TargetPosition;
	Location.EquipmentSlotTag = FGameplayTag();
	InOutStashData.Items.Add(Result.PlacedItem);
	return Result;
}

bool UItemManagerComponent::Func_InitContainer(FStashData& InOutContainer, FGuid ContainerGUID,
	FName LayoutRowName, const TArray<FInventoryItem>& InitialItems, const UDataTable* ItemDefinitions,
	const UDataTable* ContainerLayouts, FName& FailureReason)
{
	FailureReason = NAME_None;
	TArray<FIntPoint> GridSizes;
	if (!ReadGridSizes(ContainerLayouts, LayoutRowName, GridSizes))
	{
		FailureReason = TEXT("InvalidLayout");
		return false;
	}

	FStashData Candidate;
	Candidate.LayoutRowName = LayoutRowName;
	Candidate.ContainerGUID = ContainerGUID;
	if (!Candidate.ContainerGUID.IsValid())
	{
		Candidate.ContainerGUID = InitialItems.IsEmpty()
			? InOutContainer.ContainerGUID : InitialItems[0].Location.ContainerGUID;
	}
	if (!Candidate.ContainerGUID.IsValid() && InitialItems.IsEmpty())
	{
		Candidate.ContainerGUID = FGuid::NewGuid();
	}
	if (Candidate.ContainerGUID == InOutContainer.ContainerGUID)
	{
		Candidate.StorageTag = InOutContainer.StorageTag;
		Candidate.ContainerLevel = InOutContainer.ContainerLevel;
		Candidate.InstalledSlotIndex = InOutContainer.InstalledSlotIndex;
		Candidate.InstalledBoxItem = InOutContainer.InstalledBoxItem;
	}

	for (const FInventoryItem& Item : InitialItems)
	{
		if (!Item.ItemGUID.IsValid() || !IsStoredIn(Item, Candidate))
		{
			FailureReason = TEXT("InvalidSnapshotItem");
			return false;
		}
		const FAddItemResult Result = AddItemToGrid(Candidate, ItemDefinitions, ContainerLayouts,
			Item, false, Item.Location.GridIndex, Item.Location.CellPosition);
		if (!Result.bIsSuccess)
		{
			FailureReason = Result.FailureReason;
			return false;
		}
	}

	InOutContainer = MoveTemp(Candidate);
	return true;
}

bool UItemManagerComponent::Func_RemoveItem(FStashData& InOutContainer, FGuid ItemGUID, FInventoryItem& RemovedItem)
{
	const int32 Index = FindItemIndex(InOutContainer, ItemGUID);
	if (Index == INDEX_NONE)
	{
		RemovedItem = FInventoryItem{};
		return false;
	}

	RemovedItem = InOutContainer.Items[Index];
	InOutContainer.Items.RemoveAt(Index);
	return true;
}

FAddItemResult UItemManagerComponent::Func_MoveItem(FStashData& Source, FStashData& Target,
	const UDataTable* ItemDefinitions, const UDataTable* ContainerLayouts, FGuid ItemGUID,
	bool bIsAutoPlace, int32 TargetGridIndex, FIntPoint TargetPosition, bool bRotated)
{
	if (IsDuplicateContainer(Source, Target))
	{
		return ItemFailure(TEXT("DuplicateContainer"));
	}
	const int32 Index = FindItemIndex(Source, ItemGUID);
	if (Index == INDEX_NONE)
	{
		return ItemFailure(TEXT("ItemNotFound"));
	}
	if (!IsStoredIn(Source.Items[Index], Source))
	{
		return ItemFailure(TEXT("InvalidItemLocation"));
	}

	FContainerEdit Edit(Source, Target);
	FInventoryItem Item = Source.Items[Index];
	Edit.WorkingSource.Items.RemoveAt(Index);
	Item.Location.bRotated = bRotated;
	FAddItemResult Result = Func_AddItem(Edit.Target(), ItemDefinitions, ContainerLayouts,
		Item, bIsAutoPlace, TargetGridIndex, TargetPosition);
	if (Result.bIsSuccess)
	{
		Edit.Commit();
	}
	return Result;
}

bool UItemManagerComponent::Func_SwapItem(FStashData& Source, FStashData& Target,
	const UDataTable* ItemDefinitions, const UDataTable* ContainerLayouts,
	FGuid SourceItemGUID, FGuid TargetItemGUID, FName& FailureReason)
{
	FailureReason = NAME_None;
	if (IsDuplicateContainer(Source, Target) || SourceItemGUID == TargetItemGUID)
	{
		FailureReason = TEXT("InvalidSwapPair");
		return false;
	}
	const int32 SourceIndex = FindItemIndex(Source, SourceItemGUID);
	const int32 TargetIndex = FindItemIndex(Target, TargetItemGUID);
	if (SourceIndex == INDEX_NONE || TargetIndex == INDEX_NONE)
	{
		FailureReason = TEXT("ItemNotFound");
		return false;
	}
	const FInventoryItem& SourceItem = Source.Items[SourceIndex];
	const FInventoryItem& TargetItem = Target.Items[TargetIndex];
	if (!IsStoredIn(SourceItem, Source) || !IsStoredIn(TargetItem, Target))
	{
		FailureReason = TEXT("InvalidItemLocation");
		return false;
	}

	FContainerEdit Edit(Source, Target);
	Edit.WorkingSource.Items.RemoveAt(SourceIndex);
	Edit.Target().Items.RemoveAt(FindItemIndex(Edit.Target(), TargetItemGUID));
	const FAddItemResult SourceResult = Func_AddItem(Edit.Target(), ItemDefinitions, ContainerLayouts,
		SourceItem, false, TargetItem.Location.GridIndex, TargetItem.Location.CellPosition);
	if (!SourceResult.bIsSuccess)
	{
		FailureReason = SourceResult.FailureReason;
		return false;
	}
	const FAddItemResult TargetResult = Func_AddItem(Edit.WorkingSource, ItemDefinitions, ContainerLayouts,
		TargetItem, false, SourceItem.Location.GridIndex, SourceItem.Location.CellPosition);
	if (!TargetResult.bIsSuccess)
	{
		FailureReason = TargetResult.FailureReason;
		return false;
	}

	Edit.Commit();
	return true;
}

bool UItemManagerComponent::Func_MergeStack(FStashData& Source, FStashData& Target,
	const UDataTable* ItemDefinitions, FGuid SourceItemGUID, FGuid TargetItemGUID,
	int32& MovedQuantity, FName& FailureReason)
{
	MovedQuantity = 0;
	FailureReason = NAME_None;
	if (IsDuplicateContainer(Source, Target) || SourceItemGUID == TargetItemGUID)
	{
		FailureReason = TEXT("InvalidMergePair");
		return false;
	}
	const int32 SourceIndex = FindItemIndex(Source, SourceItemGUID);
	const int32 TargetIndex = FindItemIndex(Target, TargetItemGUID);
	if (SourceIndex == INDEX_NONE || TargetIndex == INDEX_NONE)
	{
		FailureReason = TEXT("ItemNotFound");
		return false;
	}
	FInventoryItem& SourceItem = Source.Items[SourceIndex];
	FInventoryItem& TargetItem = Target.Items[TargetIndex];
	if (!IsStoredIn(SourceItem, Source) || !IsStoredIn(TargetItem, Target))
	{
		FailureReason = TEXT("InvalidItemLocation");
		return false;
	}
	if (SourceItem.ItemDefinitionID != TargetItem.ItemDefinitionID
		|| SourceItem.MaxDurability != TargetItem.MaxDurability || SourceItem.CurrentDurability != TargetItem.CurrentDurability)
	{
		FailureReason = TEXT("IncompatibleStacks");
		return false;
	}
	FailureReason = CheckContainerInsert(Target, ItemDefinitions, TargetItem.ItemDefinitionID);
	if (!FailureReason.IsNone())
	{
		return false;
	}

	const UScriptStruct* RowType = ItemDefinitions ? ItemDefinitions->GetRowStruct() : nullptr;
	const uint8* Row = RowType ? ItemDefinitions->FindRowUnchecked(TargetItem.ItemDefinitionID) : nullptr;
	const FIntProperty* StackField = Row ? FindRowProperty<FIntProperty>(RowType, TEXT("MaxStack")) : nullptr;
	if (!StackField)
	{
		FailureReason = TEXT("InvalidItemDefinition");
		return false;
	}
	const int32 MaxStack = StackField->GetPropertyValue_InContainer(Row);
	if (SourceItem.Quantity < 1 || TargetItem.Quantity < 1
		|| SourceItem.Quantity > MaxStack || TargetItem.Quantity > MaxStack)
	{
		FailureReason = TEXT("InvalidQuantity");
		return false;
	}
	MovedQuantity = FMath::Min(SourceItem.Quantity, MaxStack - TargetItem.Quantity);
	if (MovedQuantity == 0)
	{
		FailureReason = TEXT("StackFull");
		return false;
	}

	TargetItem.Quantity += MovedQuantity;
	SourceItem.Quantity -= MovedQuantity;
	if (SourceItem.Quantity == 0)
	{
		Source.Items.RemoveAt(SourceIndex);
	}
	return true;
}

bool UItemManagerComponent::Func_InitStashContainers(const FStashData& MainStash,
	const TArray<FStashData>& ExpansionContainers, const TArray<FInventoryItem>& InstalledBoxes,
	UDataTable* ItemDefinitions, UDataTable* ContainerLayouts, FName& FailureReason)
{
	if (bHasBackendSnapshot) { FailureReason = TEXT("BackendCommandsRequired"); return false; }
	FailureReason = NAME_None;
	if (!ItemDefinitions || !ItemDefinitions->GetRowStruct())
	{
		FailureReason = TEXT("InvalidItemDefinitions");
		return false;
	}

	FStashData ValidatedMain;
	if (!Func_InitContainer(ValidatedMain, MainStash.ContainerGUID, MainStash.LayoutRowName,
		MainStash.Items, ItemDefinitions, ContainerLayouts, FailureReason))
	{
		return false;
	}
	const FGuid MainGUID = ValidatedMain.ContainerGUID;
	ValidatedMain.StorageTag = FGameplayTag::RequestGameplayTag(FName(TEXT("Storage.Stash.Main")), false);
	ValidatedMain.ContainerLevel = MainStash.ContainerLevel;
	ValidatedMain.InstalledSlotIndex = 0;
	TMap<FGuid, FStashData> CandidateContainers;
	CandidateContainers.Add(MainGUID, MoveTemp(ValidatedMain));
	for (const FStashData& Container : ExpansionContainers)
	{
		if (!Container.ContainerGUID.IsValid() || CandidateContainers.Contains(Container.ContainerGUID))
		{
			FailureReason = TEXT("InvalidExpansionContainerGUID");
			return false;
		}
		FStashData ValidatedContainer;
		if (!Func_InitContainer(ValidatedContainer, Container.ContainerGUID, Container.LayoutRowName,
			Container.Items, ItemDefinitions, ContainerLayouts, FailureReason))
		{
			return false;
		}
		ValidatedContainer.StorageTag = Container.StorageTag;
		ValidatedContainer.ContainerLevel = Container.ContainerLevel;
		ValidatedContainer.InstalledSlotIndex = Container.InstalledSlotIndex;
		ValidatedContainer.InstalledBoxItem = Container.InstalledBoxItem;
		CandidateContainers.Add(Container.ContainerGUID, MoveTemp(ValidatedContainer));
	}

	TSet<FGuid> ItemGUIDs;
	for (const auto& Entry : CandidateContainers)
	{
		for (const FInventoryItem& Item : Entry.Value.Items)
		{
			if (Item.ItemGUID == MainGUID || ItemGUIDs.Contains(Item.ItemGUID))
			{
				FailureReason = TEXT("DuplicateItem");
				return false;
			}
			ItemGUIDs.Add(Item.ItemGUID);
		}
	}

	// Older login responses list mounted items separately, in their display order.
	for (const FInventoryItem& Box : InstalledBoxes)
	{
		FStashData* Container = CandidateContainers.Find(Box.ItemGUID);
		if (!Container || Box.ItemGUID == MainGUID || Container->InstalledBoxItem.ItemGUID.IsValid())
		{
			FailureReason = TEXT("InvalidInstalledBox");
			return false;
		}
		Container->InstalledSlotIndex = FindOpenStashSlot(CandidateContainers);
		Container->InstalledBoxItem = Box;
		Container->InstalledBoxItem.Location = FItemLocation{};
	}

	TSet<int32> StashSlots;
	TSet<FGameplayTag> EquipmentSlots;
	for (const auto& Entry : CandidateContainers)
	{
		if (Entry.Key == MainGUID)
		{
			continue;
		}
		const FStashData& Container = Entry.Value;
		if (Container.ContainerLevel < 0 || Container.InstalledSlotIndex < INDEX_NONE || Container.InstalledSlotIndex == 0)
		{
			FailureReason = TEXT("InvalidStorageState");
			return false;
		}
		const FInventoryItem& Box = Container.InstalledBoxItem;
		const bool bInstalledInStash = Container.InstalledSlotIndex > 0;
		const bool bEquipped = IsEquippedContainer(Container);
		if (!bInstalledInStash && !Box.ItemGUID.IsValid())
		{
			continue;
		}
		if (bInstalledInStash == bEquipped || Box.ItemGUID != Entry.Key || Box.Quantity != 1
			|| ItemGUIDs.Contains(Box.ItemGUID) || !ItemDefinitions->FindRowUnchecked(Box.ItemDefinitionID))
		{
			FailureReason = TEXT("InvalidInstalledBox");
			return false;
		}
		if (bInstalledInStash)
		{
			if (StashSlots.Contains(Container.InstalledSlotIndex))
			{
				FailureReason = TEXT("DuplicateStashSlot");
				return false;
			}
			StashSlots.Add(Container.InstalledSlotIndex);
		}
		else
		{
			const FGameplayTag Slot = Box.Location.EquipmentSlotTag;
			FailureReason = CheckEquipmentDefinition(ItemDefinitions, Box.ItemDefinitionID, Slot);
			if (!FailureReason.IsNone()) return false;
			const FGameplayTag ExpectedStorage = GetEquipmentStorageTag(Slot);
			if (!ExpectedStorage.IsValid() || Container.StorageTag != ExpectedStorage)
			{
				FailureReason = TEXT("StorageTagMismatch");
				return false;
			}
			if (EquipmentSlots.Contains(Slot))
			{
				FailureReason = TEXT("EquipmentSlotOccupied");
				return false;
			}
			EquipmentSlots.Add(Slot);
		}
	}
	if (HasStashContainerCycle(FindStashContainerParents(CandidateContainers)))
	{
		FailureReason = TEXT("CircularContainerNesting");
		return false;
	}

	StashContainers = MoveTemp(CandidateContainers);
	MainStashContainerGUID = MainGUID;
	StashItemDefinitions = ItemDefinitions;
	StashContainerLayouts = ContainerLayouts;
	EquippedItems.Reset();
	NotifyInventoryChanged();
	return true;
}

bool UItemManagerComponent::Func_InitStashFromPlayerData(const FPlayerData& PlayerData,
	UDataTable* ItemDefinitions, UDataTable* ContainerLayouts, FName& FailureReason)
{
	if (bHasBackendSnapshot) { FailureReason = TEXT("BackendCommandsRequired"); return false; }
	// Validate on an isolated component so a bad load never replaces the live inventory.
	UItemManagerComponent* Candidate = NewObject<UItemManagerComponent>();
	Candidate->StorageRules = StorageRules;
	Candidate->ContainerLayoutOverrides = ContainerLayoutOverrides;
	Candidate->EquipmentSlotOverrides = EquipmentSlotOverrides;
	FStashData MainStash;
	TArray<FStashData> ExpansionContainers;
	if (PlayerData.StashContainers.IsEmpty())
	{
		MainStash.ContainerGUID = PlayerData.MainStashContainerGUID;
		MainStash.LayoutRowName = FName(*FString::Printf(TEXT("Stash_Main_%02d"), PlayerData.BlackSiteLevels.StashLevel));
		MainStash.Items = PlayerData.StashItems;
	}
	else
	{
		const FStashData* Main = nullptr;
		for (const FStashData& Container : PlayerData.StashContainers)
		{
			if (Container.ContainerGUID == PlayerData.MainStashContainerGUID && !Main) Main = &Container;
			else ExpansionContainers.Add(Container);
		}
		if (!Main || !Main->ContainerGUID.IsValid())
		{
			FailureReason = TEXT("MainStashNotFound");
			return false;
		}
		MainStash = *Main;
	}
	MainStash.ContainerLevel = PlayerData.BlackSiteLevels.StashLevel;
	if (!Candidate->Func_InitStashContainers(MainStash, ExpansionContainers, PlayerData.InstalledStashBoxes,
		ItemDefinitions, ContainerLayouts, FailureReason)
		|| !Candidate->InitializeEquippedItems(PlayerData.EquippedItems, FailureReason)) return false;
	StashContainers = MoveTemp(Candidate->StashContainers);
	EquippedItems = MoveTemp(Candidate->EquippedItems);
	MainStashContainerGUID = Candidate->MainStashContainerGUID;
	StashItemDefinitions = ItemDefinitions;
	StashContainerLayouts = ContainerLayouts;
	NotifyInventoryChanged();
	return true;
}

void UItemManagerComponent::Func_ClearInventory()
{
	Func_ClearBackendInventory();
	StashContainers.Reset();
	EquippedItems.Reset();
	MainStashContainerGUID.Invalidate();
	StashItemDefinitions = nullptr;
	StashContainerLayouts = nullptr;
	// The old session UI is being removed; do not rebuild it with empty data.
}

bool UItemManagerComponent::Func_GetStashContainer(FGuid ContainerGUID, FStashData& Container) const
{
	const FStashData* Found = StashContainers.Find(ContainerGUID);
	Container = Found ? *Found : FStashData{};
	return Found != nullptr;
}

TArray<FGuid> UItemManagerComponent::Func_GetVisibleStashContainerGUIDs() const
{
	TArray<FGuid> Visible;
	for (const auto& Entry : StashContainers)
	{
		if (Entry.Value.InstalledSlotIndex >= 0)
		{
			Visible.Add(Entry.Key);
		}
	}
	Visible.Sort([this](const FGuid& A, const FGuid& B)
	{
		return StashContainers.FindChecked(A).InstalledSlotIndex < StashContainers.FindChecked(B).InstalledSlotIndex;
	});
	return Visible;
}

bool UItemManagerComponent::Func_CanInsertIntoContainer(FGuid ContainerGUID, FName ItemDefinitionID, FName& FailureReason) const
{
	const FStashData* Container = StashContainers.Find(ContainerGUID);
	FailureReason = Container ? CheckContainerInsert(*Container, StashItemDefinitions, ItemDefinitionID)
		: FName(TEXT("ContainerNotFound"));
	return FailureReason.IsNone();
}

FAddItemResult UItemManagerComponent::Func_AddItemToContainer(FGuid ContainerGUID,
	const FInventoryItem& NewItem, bool bIsAutoPlace, int32 TargetGridIndex, FIntPoint TargetPosition)
{
	if (bHasBackendSnapshot) { return ItemFailure(TEXT("BackendCommandsRequired")); }
	FStashData* Container = StashContainers.Find(ContainerGUID);
	if (!Container)
	{
		return ItemFailure(TEXT("ContainerNotFound"));
	}
	if (NewItem.ItemGUID.IsValid())
	{
		for (const auto& Entry : EquippedItems)
		{
			if (Entry.Value.ItemGUID == NewItem.ItemGUID) return ItemFailure(TEXT("DuplicateItem"));
		}
		const FStashData* Owner = StashContainers.Find(NewItem.ItemGUID);
		if (NewItem.ItemGUID == MainStashContainerGUID || (Owner && Owner->InstalledBoxItem.ItemGUID.IsValid()))
		{
			return ItemFailure(TEXT("DuplicateItem"));
		}
		for (const auto& Entry : StashContainers)
		{
			if (FindItemIndex(Entry.Value, NewItem.ItemGUID) != INDEX_NONE)
			{
				return ItemFailure(TEXT("DuplicateItem"));
			}
		}
		if (StashContainers.Contains(NewItem.ItemGUID))
		{
			TMap<FGuid, FGuid> Parents = FindStashContainerParents(StashContainers);
			Parents.Add(NewItem.ItemGUID, ContainerGUID);
			if (HasStashContainerCycle(Parents))
			{
				return ItemFailure(TEXT("CircularContainerNesting"));
			}
		}
	}
	FAddItemResult Result = Func_AddItem(*Container, StashItemDefinitions, StashContainerLayouts,
		NewItem, bIsAutoPlace, TargetGridIndex, TargetPosition);
	if (Result.bIsSuccess) NotifyInventoryChanged();
	return Result;
}

FAddItemResult UItemManagerComponent::Func_MoveItemBetweenContainers(FGuid SourceContainerGUID, FGuid TargetContainerGUID,
	FGuid ItemGUID, bool bIsAutoPlace, int32 TargetGridIndex, FIntPoint TargetPosition, bool bRotated)
{
	if (bHasBackendSnapshot) { return ItemFailure(TEXT("BackendCommandsRequired")); }
	FStashData* Source = StashContainers.Find(SourceContainerGUID);
	FStashData* Target = StashContainers.Find(TargetContainerGUID);
	if (!Source || !Target)
	{
		return ItemFailure(TEXT("ContainerNotFound"));
	}
	if (Source != Target && StashContainers.Contains(ItemGUID) && FindItemIndex(*Source, ItemGUID) != INDEX_NONE)
	{
		TMap<FGuid, FGuid> Parents = FindStashContainerParents(StashContainers);
		Parents.Add(ItemGUID, TargetContainerGUID);
		if (HasStashContainerCycle(Parents))
		{
			return ItemFailure(TEXT("CircularContainerNesting"));
		}
	}
	FAddItemResult Result = Func_MoveItem(*Source, *Target, StashItemDefinitions, StashContainerLayouts,
		ItemGUID, bIsAutoPlace, TargetGridIndex, TargetPosition, bRotated);
	if (Result.bIsSuccess) NotifyInventoryChanged();
	return Result;
}

bool UItemManagerComponent::Func_RemoveItemFromContainer(FGuid ContainerGUID, FGuid ItemGUID,
	FInventoryItem& RemovedItem, FName& FailureReason)
{
	if (bHasBackendSnapshot) { RemovedItem = FInventoryItem{}; FailureReason = TEXT("BackendCommandsRequired"); return false; }
	RemovedItem = FInventoryItem{};
	FailureReason = NAME_None;
	FStashData* Container = StashContainers.Find(ContainerGUID);
	if (!Container)
	{
		FailureReason = TEXT("ContainerNotFound");
		return false;
	}
	const FStashData* ItemContainer = StashContainers.Find(ItemGUID);
	if (ItemContainer && !ItemContainer->Items.IsEmpty())
	{
		FailureReason = TEXT("ContainerNotEmpty");
		return false;
	}
	if (!Func_RemoveItem(*Container, ItemGUID, RemovedItem))
	{
		FailureReason = TEXT("ItemNotFound");
		return false;
	}
	StashContainers.Remove(ItemGUID);
	NotifyInventoryChanged();
	return true;
}

bool UItemManagerComponent::Func_SwapItemsBetweenContainers(FGuid SourceContainerGUID, FGuid TargetContainerGUID,
	FGuid SourceItemGUID, FGuid TargetItemGUID, FName& FailureReason)
{
	if (bHasBackendSnapshot) { FailureReason = TEXT("BackendCommandsRequired"); return false; }
	FStashData* Source = StashContainers.Find(SourceContainerGUID);
	FStashData* Target = StashContainers.Find(TargetContainerGUID);
	if (!Source || !Target)
	{
		FailureReason = TEXT("ContainerNotFound");
		return false;
	}
	if (Source != Target && SourceItemGUID != TargetItemGUID
		&& (StashContainers.Contains(SourceItemGUID) || StashContainers.Contains(TargetItemGUID))
		&& FindItemIndex(*Source, SourceItemGUID) != INDEX_NONE && FindItemIndex(*Target, TargetItemGUID) != INDEX_NONE)
	{
		TMap<FGuid, FGuid> Parents = FindStashContainerParents(StashContainers);
		if (StashContainers.Contains(SourceItemGUID))
		{
			Parents.Add(SourceItemGUID, TargetContainerGUID);
		}
		if (StashContainers.Contains(TargetItemGUID))
		{
			Parents.Add(TargetItemGUID, SourceContainerGUID);
		}
		if (HasStashContainerCycle(Parents))
		{
			FailureReason = TEXT("CircularContainerNesting");
			return false;
		}
	}
	const bool Success = Func_SwapItem(*Source, *Target, StashItemDefinitions, StashContainerLayouts,
		SourceItemGUID, TargetItemGUID, FailureReason);
	if (Success) NotifyInventoryChanged();
	return Success;
}

bool UItemManagerComponent::Func_MergeStacksBetweenContainers(FGuid SourceContainerGUID, FGuid TargetContainerGUID,
	FGuid SourceItemGUID, FGuid TargetItemGUID, int32& MovedQuantity, FName& FailureReason)
{
	if (bHasBackendSnapshot) { MovedQuantity = 0; FailureReason = TEXT("BackendCommandsRequired"); return false; }
	MovedQuantity = 0;
	FStashData* Source = StashContainers.Find(SourceContainerGUID);
	FStashData* Target = StashContainers.Find(TargetContainerGUID);
	if (!Source || !Target)
	{
		FailureReason = TEXT("ContainerNotFound");
		return false;
	}
	if (StashContainers.Contains(SourceItemGUID) || StashContainers.Contains(TargetItemGUID))
	{
		FailureReason = TEXT("ContainerCannotStack");
		return false;
	}
	const bool Success = Func_MergeStack(*Source, *Target, StashItemDefinitions, SourceItemGUID, TargetItemGUID,
		MovedQuantity, FailureReason);
	if (Success) NotifyInventoryChanged();
	return Success;
}

bool UItemManagerComponent::Func_InstallStashBox(FGuid BoxItemGUID, FName BoxLayoutRowName,
	FGameplayTag StorageTag, int32 ContainerLevel, FName& FailureReason)
{
	if (bHasBackendSnapshot) { FailureReason = TEXT("BackendCommandsRequired"); return false; }
	FailureReason = NAME_None;
	FStashData* Main = StashContainers.Find(MainStashContainerGUID);
	const int32 ItemIndex = Main ? FindItemIndex(*Main, BoxItemGUID) : INDEX_NONE;
	FStashData* Existing = StashContainers.Find(BoxItemGUID);
	if (ItemIndex == INDEX_NONE || Main->Items[ItemIndex].Quantity != 1 || ContainerLevel < 0
		|| (Existing && Existing->InstalledBoxItem.ItemGUID.IsValid()))
	{
		FailureReason = TEXT("InvalidStashBox");
		return false;
	}

	if (Existing && !BoxLayoutRowName.IsNone() && Existing->LayoutRowName != BoxLayoutRowName)
	{
		FailureReason = TEXT("ContainerLayoutMismatch");
		return false;
	}
	if (Existing && StorageTag.IsValid() && Existing->StorageTag.IsValid() && Existing->StorageTag != StorageTag)
	{
		FailureReason = TEXT("StorageTagMismatch");
		return false;
	}
	FStashData NewContainer;
	if (!Existing && !Func_InitContainer(NewContainer, BoxItemGUID, BoxLayoutRowName, {},
		StashItemDefinitions, StashContainerLayouts, FailureReason))
	{
		return false;
	}

	FInventoryItem Installed = Main->Items[ItemIndex];
	Installed.Location = FItemLocation{};
	const int32 SlotIndex = FindOpenStashSlot(StashContainers);
	Main->Items.RemoveAt(ItemIndex);
	if (!Existing)
	{
		NewContainer.ContainerLevel = ContainerLevel;
		Existing = &StashContainers.Add(BoxItemGUID, MoveTemp(NewContainer));
	}
	if (!Existing->StorageTag.IsValid())
	{
		Existing->StorageTag = StorageTag.IsValid() ? StorageTag
			: FGameplayTag::RequestGameplayTag(FName(TEXT("Storage.Stash.Expansion")), false);
	}
	Existing->InstalledBoxItem = MoveTemp(Installed);
	Existing->InstalledSlotIndex = SlotIndex;
	NotifyInventoryChanged();
	return true;
}

FAddItemResult UItemManagerComponent::Func_UninstallStashBox(FGuid BoxItemGUID, bool bRotated)
{
	if (bHasBackendSnapshot) { return ItemFailure(TEXT("BackendCommandsRequired")); }
	FStashData* Container = StashContainers.Find(BoxItemGUID);
	if (!Container || Container->InstalledSlotIndex <= 0 || !Container->InstalledBoxItem.ItemGUID.IsValid())
	{
		return ItemFailure(TEXT("StashBoxNotInstalled"));
	}
	return ReturnContainerItemToMain(*Container, bRotated);
}

bool UItemManagerComponent::Func_EquipContainerItem(FGuid SourceContainerGUID, FGuid ContainerItemGUID,
	FName LayoutRowName, FGameplayTag StorageTag, FGameplayTag EquipmentSlotTag, FName& FailureReason)
{
	if (bHasBackendSnapshot) { FailureReason = TEXT("BackendCommandsRequired"); return false; }
	FailureReason = NAME_None;
	if (!EquipmentSlotTag.IsValid())
	{
		FailureReason = TEXT("InvalidEquipmentSlot");
		return false;
	}
	FInventoryItem Occupant;
	if (Func_GetEquippedItem(EquipmentSlotTag, Occupant))
	{
		FailureReason = TEXT("EquipmentSlotOccupied");
		return false;
	}

	FStashData* Source = StashContainers.Find(SourceContainerGUID);
	const int32 ItemIndex = Source ? FindItemIndex(*Source, ContainerItemGUID) : INDEX_NONE;
	FStashData* Container = StashContainers.Find(ContainerItemGUID);
	if (ItemIndex == INDEX_NONE || Source->Items[ItemIndex].Quantity != 1
		|| (Container && Container->InstalledBoxItem.ItemGUID.IsValid()))
	{
		FailureReason = TEXT("InvalidContainerItem");
		return false;
	}
	const FInventoryItem& SourceItem = Source->Items[ItemIndex];
	FailureReason = CheckEquipmentDefinition(StashItemDefinitions, SourceItem.ItemDefinitionID, EquipmentSlotTag);
	if (!FailureReason.IsNone()) return false;
	const FGameplayTag ExpectedStorage = GetEquipmentStorageTag(EquipmentSlotTag);
	if (!ExpectedStorage.IsValid() || StorageTag != ExpectedStorage)
	{
		FailureReason = TEXT("StorageTagMismatch");
		return false;
	}
	if (!IsStoredIn(SourceItem, *Source))
	{
		FailureReason = TEXT("InvalidItemLocation");
		return false;
	}
	FName ExpectedLayout;
	if (!Func_GetContainerLayoutForItem(SourceItem.ItemDefinitionID, ExpectedLayout))
	{
		FailureReason = TEXT("ContainerLayoutNotFound");
		return false;
	}
	if (!LayoutRowName.IsNone() && LayoutRowName != ExpectedLayout)
	{
		FailureReason = TEXT("ContainerLayoutMismatch");
		return false;
	}
	LayoutRowName = ExpectedLayout;
	if (Container && Container->LayoutRowName != LayoutRowName)
	{
		FailureReason = TEXT("ContainerLayoutMismatch");
		return false;
	}
	if (Container && StorageTag.IsValid() && Container->StorageTag.IsValid() && Container->StorageTag != StorageTag)
	{
		FailureReason = TEXT("StorageTagMismatch");
		return false;
	}
	FStashData NewContainer;
	if (!Container && !Func_InitContainer(NewContainer, ContainerItemGUID, LayoutRowName, {},
		StashItemDefinitions, StashContainerLayouts, FailureReason))
	{
		return false;
	}

	FInventoryItem Equipped = Source->Items[ItemIndex];
	Equipped.Location = FItemLocation{};
	Equipped.Location.LocationType = EItemLocationType::EquipmentSlot;
	Equipped.Location.EquipmentSlotTag = EquipmentSlotTag;
	Source->Items.RemoveAt(ItemIndex);
	if (!Container)
	{
		Container = &StashContainers.Add(ContainerItemGUID, MoveTemp(NewContainer));
	}
	if (!Container->StorageTag.IsValid())
	{
		Container->StorageTag = StorageTag;
	}
	Container->InstalledSlotIndex = INDEX_NONE;
	Container->InstalledBoxItem = MoveTemp(Equipped);
	NotifyInventoryChanged();
	return true;
}

FAddItemResult UItemManagerComponent::Func_UnequipContainerItem(FGuid ContainerItemGUID, bool bRotated)
{
	if (bHasBackendSnapshot) { return ItemFailure(TEXT("BackendCommandsRequired")); }
	FStashData* Container = StashContainers.Find(ContainerItemGUID);
	if (!Container || !IsEquippedContainer(*Container))
	{
		return ItemFailure(TEXT("ContainerNotEquipped"));
	}
	return ReturnContainerItemToMain(*Container, bRotated);
}

FAddItemResult UItemManagerComponent::ReturnContainerItemToMain(FStashData& Container, bool bRotated)
{
	FStashData* Main = StashContainers.Find(MainStashContainerGUID);
	if (!Main)
	{
		return ItemFailure(TEXT("MainStashNotFound"));
	}

	FInventoryItem Item = Container.InstalledBoxItem;
	Item.Location.bRotated = bRotated;
	FAddItemResult Result = Func_AddItem(*Main, StashItemDefinitions, StashContainerLayouts,
		Item, true, INDEX_NONE, FIntPoint::ZeroValue);
	if (Result.bIsSuccess)
	{
		Container.InstalledBoxItem = FInventoryItem{};
		Container.InstalledSlotIndex = INDEX_NONE;
		NotifyInventoryChanged();
	}
	return Result;
}

