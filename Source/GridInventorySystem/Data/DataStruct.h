// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "UObject/Object.h"

#include "GameplayTagContainer.h"
#include "GameplayTagsManager.h"

#include "DataStruct.generated.h"

class UTexture2D;

USTRUCT(BlueprintType)
struct FBlackSiteLevels
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "Black Site")
	int32 StashLevel = 0;

	UPROPERTY(BlueprintReadWrite, Category = "Black Site")
	int32 CommandCenterLevel = 0;

	UPROPERTY(BlueprintReadWrite, Category = "Black Site")
	int32 TrainingCenterLevel = 0;

	UPROPERTY(BlueprintReadWrite, Category = "Black Site")
	int32 FiringRangeLevel = 0;

	UPROPERTY(BlueprintReadWrite, Category = "Black Site")
	int32 DivingCenterLevel = 0;

	UPROPERTY(BlueprintReadWrite, Category = "Black Site")
	int32 CollectionRoomLevel = 0;

	UPROPERTY(BlueprintReadWrite, Category = "Black Site")
	int32 DecontaminationRoomLevel = 0;
};

// ---- 요청 구조체 (서버 → UE)
UENUM(BlueprintType)
enum class EItemLocationType : uint8
{
	Unplaced = 0,
	Grid = 1,
	EquipmentSlot = 2
};

USTRUCT(BlueprintType)
struct FItemLocation
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "Inventory")
	EItemLocationType LocationType = EItemLocationType::Unplaced;

	UPROPERTY(BlueprintReadWrite, Category = "Inventory")
	FGuid ContainerGUID;

	UPROPERTY(BlueprintReadWrite, Category = "Inventory")
	int32 GridIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadWrite, Category = "Inventory")
	FIntPoint CellPosition = FIntPoint::ZeroValue;

	UPROPERTY(BlueprintReadWrite, Category = "Inventory")
	bool bRotated = false;

	UPROPERTY(BlueprintReadWrite, Category = "Inventory")
	FGameplayTag EquipmentSlotTag;
};

USTRUCT(BlueprintType)
struct FItemDefinitionRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Item Definition")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Item Definition")
	FGameplayTag CategoryTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Item Definition")
	FGameplayTagContainer ItemTags;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Item Definition")
	FIntPoint ItemSize = FIntPoint(1, 1);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Item Definition")
	TSoftObjectPtr<UTexture2D> Icon;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Item Definition")
	double Weight = 1.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Item Definition")
	int32 MaxStack = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Item Definition")
	int32 ItemLevel = 1;
};

USTRUCT(BlueprintType)
struct FInventoryItem
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "Inventory")
	FGuid ItemGUID;

	UPROPERTY(BlueprintReadWrite, Category = "Inventory")
	FName ItemDefinitionID;

	UPROPERTY(BlueprintReadWrite, Category = "Inventory")
	int32 Quantity = 0;

	UPROPERTY(BlueprintReadWrite, Category = "Inventory")
	double MaxDurability = 0.0;

	UPROPERTY(BlueprintReadWrite, Category = "Inventory")
	double CurrentDurability = 0.0;

	UPROPERTY(BlueprintReadWrite, Category = "Inventory")
	FItemLocation Location;
};

USTRUCT(BlueprintType)
struct FStashData
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "Inventory")
	FGuid ContainerGUID;

	UPROPERTY(BlueprintReadWrite, Category = "Inventory")
	FName LayoutRowName;

	UPROPERTY(BlueprintReadWrite, Category = "Inventory")
	TArray<FInventoryItem> Items;

	UPROPERTY(BlueprintReadWrite, Category = "Inventory|Stash")
	FGameplayTag StorageTag;

	UPROPERTY(BlueprintReadWrite, Category = "Inventory|Stash")
	int32 ContainerLevel = 0;

	// 0: main stash, positive: stash expansion, INDEX_NONE: outside the stash display.
	UPROPERTY(BlueprintReadWrite, Category = "Inventory|Stash")
	int32 InstalledSlotIndex = INDEX_NONE;

	// While installed or equipped, retain the item outside the grid it was removed from.
	UPROPERTY(BlueprintReadWrite, Category = "Inventory|Stash")
	FInventoryItem InstalledBoxItem;
};

USTRUCT(BlueprintType)
struct FStorageRuleRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Storage")
	FGameplayTagContainer AllowedItemTags;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Storage")
	bool bAllowAnyItem = false;
};

USTRUCT(BlueprintType)
struct FAddItemResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "Inventory")
	bool bIsSuccess = false;

	UPROPERTY(BlueprintReadWrite, Category = "Inventory")
	FName FailureReason;

	UPROPERTY(BlueprintReadWrite, Category = "Inventory")
	FInventoryItem PlacedItem;
};

USTRUCT(BlueprintType) struct FPlayerData {
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) FString UserID;
	UPROPERTY(BlueprintReadWrite) int32 Level = 0;

	UPROPERTY(BlueprintReadWrite, Category = "Black Site")
	FBlackSiteLevels BlackSiteLevels;

	UPROPERTY(BlueprintReadWrite, Category = "Inventory")
	TArray<FInventoryItem> StashItems; // Legacy main stash view for existing Blueprint callers.

	UPROPERTY(BlueprintReadWrite, Category = "Inventory")
	FGuid MainStashContainerGUID;

	UPROPERTY(BlueprintReadWrite, Category = "Inventory")
	TArray<FStashData> StashContainers;

	UPROPERTY(BlueprintReadWrite, Category = "Inventory")
	TArray<FInventoryItem> InstalledStashBoxes;

	// Non-container equipment. Storage equipment stays in FStashData.InstalledBoxItem.
	UPROPERTY(BlueprintReadWrite, Category = "Inventory")
	TArray<FInventoryItem> EquippedItems;
	//..추가 예정
};

// ---- 요청 구조체 (UE → 서버)
USTRUCT(BlueprintType) struct FNetLoginRequest {
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) FString UserID;
	UPROPERTY(BlueprintReadWrite) FString UserPW;
};

UENUM(BlueprintType)
enum class EMatchingState : uint8
{
	Idle = 0,
	Requesting = 1,
	Matching = 2,
	Canceling = 3,
	Matched = 4
};

USTRUCT(BlueprintType)
struct FMatchingReservation
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category = "Matching") FGuid RaidId;
    UPROPERTY(BlueprintReadOnly, Category = "Matching") FGuid EntryId;
    UPROPERTY(BlueprintReadOnly, Category = "Matching") FString MapId;
    UPROPERTY(BlueprintReadOnly, Category = "Matching") FString Status;
    UPROPERTY(BlueprintReadOnly, Category = "Matching") FDateTime CreatedAt;
};

UCLASS()
class GRIDINVENTORYSYSTEM_API UDataStruct : public UObject
{
	GENERATED_BODY()
	
};
