#pragma once

#include "CoreMinimal.h"
#include "BackendInventoryTypes.generated.h"

// Mirrors DeltaForceServer Domain/Inventory.cs and Application/Contracts.cs.
// Data definitions only: no JSON parsing, HTTP calls, state mutation or legacy FPlayerData projection.
// Presence flags are client-side metadata. A future contract codec must handle nulls explicitly
// and must not blindly serialize those flags with FJsonObjectConverter.

/** Result of applying a server delta; RequiresSnapshot leaves confirmed data unchanged. */
UENUM(BlueprintType)
enum class EBackendInventoryDeltaApplyResult : uint8
{
    Applied,
    AlreadyApplied,
    Rejected,
    RequiresSnapshot
};

UENUM(BlueprintType)
enum class EBackendInventoryLocationType : uint8
{
	Unplaced = 0,
	Grid = 1,
	EquipmentSlot = 2
};

UENUM(BlueprintType)
enum class EBackendInventoryOperation : uint8
{
	Move = 0,
	Rotate = 1,
	Equip = 2,
	Unequip = 3,
	Swap = 4,
	Merge = 5,
	Split = 6
};

/** Server GridDefinition. */
USTRUCT(BlueprintType)
struct GRIDINVENTORYSYSTEM_API FBackendInventoryGrid
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	int32 Width = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	int32 Height = 0;
};

/** Server InventoryLocation. Invalid ContainerId and empty SlotTag represent JSON null. The future codec must emit string enums and hyphenated GUIDs. */
USTRUCT(BlueprintType)
struct GRIDINVENTORYSYSTEM_API FBackendInventoryLocation
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	EBackendInventoryLocationType Type = EBackendInventoryLocationType::Unplaced;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FGuid ContainerId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	int32 GridIndex = INDEX_NONE;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FIntPoint CellPosition = FIntPoint::ZeroValue;

	/** False represents a null cellPosition; Grid locations require a position. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	bool bHasCellPosition = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	bool bRotated = false;

	/** Wire tag text; resolve to a registered GameplayTag when accessing gameplay rules. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FString SlotTag;
};

/** Server ItemView. An item exists once in Snapshot.Items and has exactly one location. */
USTRUCT(BlueprintType)
struct GRIDINVENTORYSYSTEM_API FBackendInventoryItem
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FGuid ItemId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FString DefinitionId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	int32 Quantity = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	double MaxDurability = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	double CurrentDurability = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FBackendInventoryLocation Location;
};

/** Server ContainerView. OwnerItemId is independent of ContainerId; an invalid owner GUID represents a root container. */
USTRUCT(BlueprintType)
struct GRIDINVENTORYSYSTEM_API FBackendInventoryContainer
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FGuid ContainerId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FGuid OwnerItemId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FString LayoutId;

	/** Wire tag text, preserved without requiring client tag registration during decoding. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FString StorageTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	int32 Level = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	bool bIsAccessible = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	TArray<FBackendInventoryGrid> Grids;
};

/** Server SlotView. Invalid ItemId represents an empty slot (JSON null). */
USTRUCT(BlueprintType)
struct GRIDINVENTORYSYSTEM_API FBackendInventorySlot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FString SlotTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FGuid ItemId;
};

/** Server ScopeRevision. Revision stays an int64 decimal string on the wire; never convert through floating point. */
USTRUCT(BlueprintType)
struct GRIDINVENTORYSYSTEM_API FBackendScopeRevision
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FString ScopeId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FString Revision;
};

/** Server InventorySnapshot. Default schemaVersion 0 is unloaded; decoding must validate the supported schema before applying. */
USTRUCT(BlueprintType)
struct GRIDINVENTORYSYSTEM_API FBackendInventorySnapshot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	int32 SchemaVersion = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FString DefinitionVersion;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FString RulesVersion;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FString InventoryScope;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FString Revision;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	TArray<FBackendInventoryItem> Items;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	TArray<FBackendInventoryContainer> Containers;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	TArray<FBackendInventorySlot> Slots;
};

/** Server InventoryCommand. Send intent and expected revisions, never a replacement inventory. RequestId is retained for retries of the same payload. */
USTRUCT(BlueprintType)
struct GRIDINVENTORYSYSTEM_API FBackendInventoryCommand
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FGuid RequestId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	EBackendInventoryOperation Operation = EBackendInventoryOperation::Move;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FGuid ItemId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FBackendInventoryLocation Source;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FBackendInventoryLocation Destination;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	TArray<FBackendScopeRevision> ExpectedRevisions;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FString DefinitionVersion;

	/** Invalid GUID represents absent/null targetItemId. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FGuid TargetItemId;

	/** False represents absent/null quantity; zero must not be used as a substitute for null. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	bool bHasQuantity = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	int32 Quantity = 0;
};

/** Server ScopeChange. Apply all removals/full upserts/containers/slots atomically at BaseRevision; resnapshot on a revision gap. */
USTRUCT(BlueprintType)
struct GRIDINVENTORYSYSTEM_API FBackendInventoryScopeChange
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FString ScopeId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FString BaseRevision;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FString NewRevision;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	TArray<FBackendInventoryItem> AddedItems;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	TArray<FBackendInventoryItem> UpdatedItems;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	TArray<FGuid> RemovedItemIds;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	TArray<FBackendInventoryContainer> ContainerChanges;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	TArray<FBackendInventorySlot> SlotChanges;
};

/** Server InventoryDelta. */
USTRUCT(BlueprintType)
struct GRIDINVENTORYSYSTEM_API FBackendInventoryDelta
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FGuid TransactionId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	TArray<FBackendInventoryScopeChange> ScopeChanges;
};

/** Server OperationResult. Status/error strings retain exact server spelling. bHasDelta is a local presence flag, not an extra JSON request property. */
USTRUCT(BlueprintType)
struct GRIDINVENTORYSYSTEM_API FBackendInventoryOperationResult
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FGuid RequestId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FString Status;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FString ErrorCode;

	/** Distinguishes null errorCode from a present string. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	bool bHasErrorCode = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	bool bRetryable = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	TArray<FBackendScopeRevision> BaseRevisions;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	TArray<FBackendScopeRevision> NewRevisions;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	bool bHasDelta = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FBackendInventoryDelta Delta;
};

/** Client envelope for HTTP status and OperationResult. HttpStatusCode is not part of the API response body. */
USTRUCT(BlueprintType)
struct GRIDINVENTORYSYSTEM_API FBackendInventoryOperationResponse
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	int32 HttpStatusCode = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FBackendInventoryOperationResult Result;
};

/** Server ApiError for responses such as 401/404/503 that are not OperationResult bodies. */
USTRUCT(BlueprintType)
struct GRIDINVENTORYSYSTEM_API FBackendApiError
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	FString ErrorCode;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backend|Inventory")
	bool bRetryable = false;
};


