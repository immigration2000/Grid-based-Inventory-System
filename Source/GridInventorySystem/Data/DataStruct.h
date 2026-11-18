// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"

#include "GameplayTagContainer.h"
#include "GameplayTagsManager.h"

#include "DataStruct.generated.h"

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
	TArray<FInventoryItem> StashItems;
	//..추가 예정
};

// ---- 요청 구조체 (UE → 서버)
USTRUCT(BlueprintType) struct FNetLoginRequest {
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) FString UserID;
	UPROPERTY(BlueprintReadWrite) FString UserPW;
};



UCLASS()
class GRIDINVENTORYSYSTEM_API UDataStruct : public UObject
{
	GENERATED_BODY()
	
};
