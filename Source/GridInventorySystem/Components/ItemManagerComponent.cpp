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

	for (const FInventoryItem& Item : InitialItems)
	{
		if (!Item.ItemGUID.IsValid() || !IsStoredIn(Item, Candidate))
		{
			FailureReason = TEXT("InvalidSnapshotItem");
			return false;
		}
		const FAddItemResult Result = Func_AddItem(Candidate, ItemDefinitions, ContainerLayouts,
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

