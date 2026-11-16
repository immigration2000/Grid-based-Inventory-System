// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"

#include "GameplayTagContainer.h"
#include "GameplayTagsManager.h"

#include "DataStruct.generated.h"

UENUM(BlueprintType)
enum class ENetItemLocationType : uint8 { Unplaced, Grid, EquipmentSlot };   // JSON 숫자 0/1/2

USTRUCT(BlueprintType) struct FNetItemLocation {
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) ENetItemLocationType LocationType = ENetItemLocationType::Unplaced;
	UPROPERTY(BlueprintReadWrite) FGuid ContainerGUID;
	UPROPERTY(BlueprintReadWrite) int32 GridIndex = -1;
	UPROPERTY(BlueprintReadWrite) FIntPoint CellPosition = FIntPoint::ZeroValue;
	UPROPERTY(BlueprintReadWrite) bool bRotated = false;
	UPROPERTY(BlueprintReadWrite) FGameplayTag EquipmentSlotTag;
};

USTRUCT(BlueprintType) struct FNetInventoryItem {
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) FGuid ItemGUID;
	UPROPERTY(BlueprintReadWrite) FName ItemDefinitionID;
	UPROPERTY(BlueprintReadWrite) int32 Quantity = 0;
	UPROPERTY(BlueprintReadWrite) double MaxDurability = 0;
	UPROPERTY(BlueprintReadWrite) double CurrentDurability = 0;
	UPROPERTY(BlueprintReadWrite) FNetItemLocation Location;
};

USTRUCT(BlueprintType) struct FNetStashData {
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) FGuid ContainerGUID;
	UPROPERTY(BlueprintReadWrite) FName LayoutRowName;
	UPROPERTY(BlueprintReadWrite) TArray<FNetInventoryItem> Items;
	UPROPERTY(BlueprintReadWrite) int32 Revision = 0;
};

USTRUCT(BlueprintType) struct FNetLoadoutSlot {
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) FGameplayTag SlotTag;
	UPROPERTY(BlueprintReadWrite) bool bUnlocked = false;
	UPROPERTY(BlueprintReadWrite) FGuid ItemGUID;
	UPROPERTY(BlueprintReadWrite) FGuid ContainerGUID;
	UPROPERTY(BlueprintReadWrite) FName LayoutRowName;
};

USTRUCT(BlueprintType) struct FNetLoadoutData {
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) FGuid PocketContainerGUID;
	UPROPERTY(BlueprintReadWrite) FName PocketLayoutRowName;
	UPROPERTY(BlueprintReadWrite) TArray<FNetLoadoutSlot> Slots;
	UPROPERTY(BlueprintReadWrite) TArray<FNetInventoryItem> Items;
	UPROPERTY(BlueprintReadWrite) int32 Revision = 0;
};

USTRUCT(BlueprintType) struct FNetPlayerData {
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) FString UserID;
	UPROPERTY(BlueprintReadWrite) FString UserName;
	UPROPERTY(BlueprintReadWrite) int32 Level = 0;
	UPROPERTY(BlueprintReadWrite) int32 MainStashLevel = 1;
	UPROPERTY(BlueprintReadWrite) TArray<FGameplayTag> UnlockedFeatures;
	UPROPERTY(BlueprintReadWrite) int32 Revision = 0;
};

USTRUCT(BlueprintType) struct FNetLobbyData {
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) bool bIsNewPlayer = false;
	UPROPERTY(BlueprintReadWrite) FNetPlayerData Player;
	UPROPERTY(BlueprintReadWrite) FNetStashData Stash;
	UPROPERTY(BlueprintReadWrite) FNetLoadoutData Loadout;
	UPROPERTY(BlueprintReadWrite) int32 Revision = 0;
};

USTRUCT(BlueprintType) struct FNetOperationResult {
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) bool bIsSuccess = false;
	UPROPERTY(BlueprintReadWrite) FString FailureReason;
	UPROPERTY(BlueprintReadWrite) FString Message;
	UPROPERTY(BlueprintReadWrite) FNetInventoryItem PlacedItem;
	UPROPERTY(BlueprintReadWrite) TArray<FGuid> RemovedItemGUIDs;
	UPROPERTY(BlueprintReadWrite) int32 Revision = 0;
};

USTRUCT(BlueprintType) struct FNetPlayerSummary {
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) FString UserID;
	UPROPERTY(BlueprintReadWrite) FString UserName;
	UPROPERTY(BlueprintReadWrite) int32 Level = 0;
	UPROPERTY(BlueprintReadWrite) int32 MainStashLevel = 1;
	UPROPERTY(BlueprintReadWrite) int32 StashItemCount = 0;
	UPROPERTY(BlueprintReadWrite) int32 LoadoutItemCount = 0;
	UPROPERTY(BlueprintReadWrite) int32 Revision = 0;
	UPROPERTY(BlueprintReadWrite) FDateTime CreatedAtUtc;   // ISO 8601 문자열 → FDateTime
	UPROPERTY(BlueprintReadWrite) FDateTime UpdatedAtUtc;
};

USTRUCT(BlueprintType) struct FNetPlayerListData {
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) int32 TotalCount = 0;
	UPROPERTY(BlueprintReadWrite) int32 Skip = 0;
	UPROPERTY(BlueprintReadWrite) int32 Take = 0;
	UPROPERTY(BlueprintReadWrite) TArray<FNetPlayerSummary> Players;
};

// ---- 요청 구조체 (UE → 서버)
USTRUCT(BlueprintType) struct FNetLoginRequest {
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) FString UserID;
	UPROPERTY(BlueprintReadWrite) FString UserName;
};

USTRUCT(BlueprintType) struct FNetAddItemRequest {
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) bool bIsAutoPlace = true;
	UPROPERTY(BlueprintReadWrite) FNetInventoryItem NewItem;          // ItemDefinitionID, Quantity 만 사용
	UPROPERTY(BlueprintReadWrite) FGuid TargetContainerGUID;          // 0 = 창고
	UPROPERTY(BlueprintReadWrite) int32 TargetGridIndex = 0;
	UPROPERTY(BlueprintReadWrite) FIntPoint TargetPosition = FIntPoint::ZeroValue;
	UPROPERTY(BlueprintReadWrite) bool bRotated = false;
	UPROPERTY(BlueprintReadWrite) FGameplayTag TargetSlotTag;         // 설정하면 장착
	UPROPERTY(BlueprintReadWrite) int32 ExpectedRevision = -1;
};

USTRUCT(BlueprintType) struct FNetMoveItemRequest {
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) FGuid ItemGUID;
	UPROPERTY(BlueprintReadWrite) FNetItemLocation Target;
	UPROPERTY(BlueprintReadWrite) int32 ExpectedRevision = -1;
};

USTRUCT(BlueprintType) struct FNetSaveInventoryRequest {
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) TArray<FNetInventoryItem> Items;
	UPROPERTY(BlueprintReadWrite) int32 ExpectedRevision = -1;
};

UCLASS()
class GRIDINVENTORYSYSTEM_API UDataStruct : public UObject
{
	GENERATED_BODY()
	
};
