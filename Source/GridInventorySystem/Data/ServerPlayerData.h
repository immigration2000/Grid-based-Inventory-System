#pragma once

#include "CoreMinimal.h"
#include "Data/DataStruct.h"
#include "ServerPlayerData.generated.h"

UENUM(BlueprintType)
enum class EServerCraftingStatus : uint8 { InProgress, ReadyToClaim, Claimed, Cancelled };

UENUM(BlueprintType)
enum class EServerMatchingStatus : uint8 { Idle, Matching };

UENUM(BlueprintType)
enum class EServerRaidStatus : uint8 { None, Preparing, Joining, InRaid, Finished };

USTRUCT(BlueprintType)
struct FServerPlayerProfile
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) FGuid PlayerId;
    UPROPERTY(BlueprintReadOnly) FString Nickname;
    UPROPERTY(BlueprintReadOnly) int32 Level = 0;
    // The server encodes int64 as a decimal string; retain every digit.
    UPROPERTY(BlueprintReadOnly) FString Experience = TEXT("0");
    // Empty means the server returned null: use the default image.
    UPROPERTY(BlueprintReadOnly) FString AvatarId;
    UPROPERTY(BlueprintReadOnly) FString DogtagImageId;
};

USTRUCT(BlueprintType)
struct FServerCraftingJob
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) FGuid JobId;
    UPROPERTY(BlueprintReadOnly) FString FacilityId;
    UPROPERTY(BlueprintReadOnly) FString RecipeId;
    UPROPERTY(BlueprintReadOnly) int32 Quantity = 0;
    UPROPERTY(BlueprintReadOnly) FDateTime StartedAt;
    UPROPERTY(BlueprintReadOnly) FDateTime CompletesAt;
    UPROPERTY(BlueprintReadOnly) EServerCraftingStatus Status = EServerCraftingStatus::InProgress;
};

USTRUCT(BlueprintType)
struct FServerInventoryContainer
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) FGuid ContainerId;
    // Invalid GUID represents JSON null for a container without an owning item.
    UPROPERTY(BlueprintReadOnly) FGuid OwnerItemId;
    UPROPERTY(BlueprintReadOnly) FString LayoutId;
    UPROPERTY(BlueprintReadOnly) FGameplayTag StorageTag;
    UPROPERTY(BlueprintReadOnly) int32 Level = 0;
    UPROPERTY(BlueprintReadOnly) bool bIsAccessible = false;
    // X = width, Y = height, in the order returned by the server.
    UPROPERTY(BlueprintReadOnly) TArray<FIntPoint> Grids;
};

USTRUCT(BlueprintType)
struct FServerInventorySlot
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) FGameplayTag SlotTag;
    // Invalid GUID represents an empty equipment slot.
    UPROPERTY(BlueprintReadOnly) FGuid ItemId;
};

USTRUCT(BlueprintType)
struct FServerInventorySnapshot
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) int32 SchemaVersion = 0;
    UPROPERTY(BlueprintReadOnly) FString DefinitionVersion;
    UPROPERTY(BlueprintReadOnly) FString RulesVersion;
    UPROPERTY(BlueprintReadOnly) FString InventoryScope;
    UPROPERTY(BlueprintReadOnly) FString Revision;
    UPROPERTY(BlueprintReadOnly) TArray<FInventoryItem> Items;
    UPROPERTY(BlueprintReadOnly) TArray<FServerInventoryContainer> Containers;
    UPROPERTY(BlueprintReadOnly) TArray<FServerInventorySlot> Slots;
};

USTRUCT(BlueprintType)
struct FServerLoginSession
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) bool bIsLoggedIn = false;
    UPROPERTY(BlueprintReadOnly) FDateTime LoggedInAt;
    UPROPERTY(BlueprintReadOnly) FDateTime ExpiresAt;
    UPROPERTY(BlueprintReadOnly) FDateTime LastSeenAt;
};

USTRUCT(BlueprintType)
struct FServerMatchingRuntime
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) EServerMatchingStatus Status = EServerMatchingStatus::Idle;
    UPROPERTY(BlueprintReadOnly) FMatchingReservation Reservation;
};

USTRUCT(BlueprintType)
struct FServerRaidRuntime
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) EServerRaidStatus Status = EServerRaidStatus::None;
    UPROPERTY(BlueprintReadOnly) FGuid RaidId;
};

USTRUCT(BlueprintType)
struct FServerPlayerRuntime
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) FServerLoginSession Login;
    UPROPERTY(BlueprintReadOnly) FGuid CurrentPartyId;
    UPROPERTY(BlueprintReadOnly) FServerMatchingRuntime Matching;
    UPROPERTY(BlueprintReadOnly) FServerRaidRuntime Raid;
};

USTRUCT(BlueprintType)
struct FServerPlayerData
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) int32 SchemaVersion = 0;
    UPROPERTY(BlueprintReadOnly) FServerPlayerProfile Profile;
    UPROPERTY(BlueprintReadOnly) FBlackSiteLevels BlackSite;
    UPROPERTY(BlueprintReadOnly) TArray<FServerCraftingJob> Crafting;
    UPROPERTY(BlueprintReadOnly) FServerInventorySnapshot Inventory;
    UPROPERTY(BlueprintReadOnly) FServerPlayerRuntime Runtime;
};
