// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Data/DataStruct.h"
#include "Data/BackendInventoryTypes.h"
#include "ItemManagerComponent.generated.h"

class UDataTable;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnInventoryChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBackendSnapshotRequired, FName, Reason);

UCLASS( ClassGroup=(Custom), Blueprintable, BlueprintType, meta=(BlueprintSpawnableComponent) )
class GRIDINVENTORYSYSTEM_API UItemManagerComponent : public UActorComponent
{
	GENERATED_BODY()

public:	
	// Sets default values for this component's properties
	UItemManagerComponent();

protected:
	// Called when the game starts
	virtual void BeginPlay() override;

public:	
	// Called every frame
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Storage")
	TObjectPtr<UDataTable> StorageRules;

	// Bind once, then re-read authoritative data after successful edits.
	UPROPERTY(BlueprintAssignable, Category = "Inventory")
	FOnInventoryChanged OnInventoryChanged;

	// Layout names normally end in _<ItemDefinitionID>. Use overrides for other names.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Equipment")
	TMap<FName, FName> ContainerLayoutOverrides;

	// Non-fixture secure cases need an explicit safe-box / key-holder slot rule.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Equipment")
	TMap<FName, FGameplayTag> EquipmentSlotOverrides;

	UFUNCTION(BlueprintPure, Category = "Inventory|Equipment")
	bool Func_GetEquippedItem(FGameplayTag EquipmentSlotTag, FInventoryItem& Item) const;

	UFUNCTION(BlueprintPure, Category = "Inventory|Equipment")
	bool Func_CanEquipItem(FName ItemDefinitionID, FGameplayTag EquipmentSlotTag, FName& FailureReason) const;

	UFUNCTION(BlueprintPure, Category = "Inventory|Equipment")
	bool Func_GetContainerLayoutForItem(FName ItemDefinitionID, FName& LayoutRowName) const;

	UFUNCTION(BlueprintPure, Category = "Inventory|Storage")
	bool Func_GetContainerByStorageTag(FGameplayTag StorageTag, FStashData& Container) const;

	UFUNCTION(BlueprintCallable, Category = "Inventory|Equipment")
	bool Func_EquipItemFromContainer(FGuid SourceContainerGUID, FGuid ItemGUID,
		FGameplayTag EquipmentSlotTag, FName& FailureReason);

	UFUNCTION(BlueprintCallable, Category = "Inventory|Equipment")
	FAddItemResult Func_UnequipItemToContainer(FGameplayTag EquipmentSlotTag, FGuid TargetContainerGUID,
		bool bIsAutoPlace, int32 TargetGridIndex, FIntPoint TargetPosition, bool bRotated);

	UFUNCTION(BlueprintCallable, Category = "Inventory|Equipment")
	bool Func_MoveEquippedItem(FGameplayTag SourceSlotTag, FGameplayTag TargetSlotTag, FName& FailureReason);

	// Unified route: grid/grid, grid/equipment, equipment/grid, equipment/equipment.
	UFUNCTION(BlueprintCallable, Category = "Inventory|Drag Drop")
	FAddItemResult Func_DropItem(const FInventoryItem& DraggedItem, const FItemLocation& TargetLocation);

	// Refresh inventory fields before saving/sending a player snapshot.
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool Func_WriteInventoryToPlayerData(UPARAM(ref) FPlayerData& PlayerData) const;

	// Call after removing the old account's UI on successful logout.
	UFUNCTION(BlueprintCallable, Category = "Inventory|Session")
	void Func_ClearInventory();

	// GridLocalPointer must use CV_Items geometry, not viewport coordinates.
	UFUNCTION(BlueprintPure, Category = "Inventory|Drag Drop")
	static bool Func_GetDropCellPosition(FVector2D GridLocalPointer, FVector2D GrabOffsetInCells,
		float CellSize, FIntPoint ItemSize, FIntPoint GridSize, bool bRotated, FIntPoint& TargetCell);

	UFUNCTION(BlueprintCallable, Category = "Inventory", meta = (DisplayName = "Func_AddItem"))
	FAddItemResult Func_AddItem(UPARAM(ref) FStashData& InOutStashData,
		const UDataTable* ItemDefinitions, const UDataTable* ContainerLayouts,
		const FInventoryItem& NewItem, bool bIsAutoPlace,
		int32 TargetGridIndex, FIntPoint TargetPosition);

	UFUNCTION(BlueprintCallable, Category = "Inventory", meta = (DisplayName = "Func_InitContainer"))
	bool Func_InitContainer(UPARAM(ref) FStashData& InOutContainer, FGuid ContainerGUID, FName LayoutRowName,
		const TArray<FInventoryItem>& InitialItems, const UDataTable* ItemDefinitions,
		const UDataTable* ContainerLayouts, FName& FailureReason);

	UFUNCTION(BlueprintCallable, Category = "Inventory", meta = (DisplayName = "Func_RemoveItem"))
	bool Func_RemoveItem(UPARAM(ref) FStashData& InOutContainer, FGuid ItemGUID, FInventoryItem& RemovedItem);

	UFUNCTION(BlueprintCallable, Category = "Inventory", meta = (DisplayName = "Func_MoveItem"))
	FAddItemResult Func_MoveItem(UPARAM(ref) FStashData& Source, UPARAM(ref) FStashData& Target,
		const UDataTable* ItemDefinitions, const UDataTable* ContainerLayouts, FGuid ItemGUID,
		bool bIsAutoPlace, int32 TargetGridIndex, FIntPoint TargetPosition, bool bRotated);

	UFUNCTION(BlueprintCallable, Category = "Inventory", meta = (DisplayName = "Func_SwapItem"))
	bool Func_SwapItem(UPARAM(ref) FStashData& Source, UPARAM(ref) FStashData& Target,
		const UDataTable* ItemDefinitions, const UDataTable* ContainerLayouts,
		FGuid SourceItemGUID, FGuid TargetItemGUID, FName& FailureReason);

	UFUNCTION(BlueprintCallable, Category = "Inventory", meta = (DisplayName = "Func_MergeStack"))
	bool Func_MergeStack(UPARAM(ref) FStashData& Source, UPARAM(ref) FStashData& Target,
		const UDataTable* ItemDefinitions, FGuid SourceItemGUID, FGuid TargetItemGUID,
		int32& MovedQuantity, FName& FailureReason);

	UFUNCTION(BlueprintCallable, Category = "Inventory|Stash",
		meta = (DisplayName = "Func_InitStashContainers", AutoCreateRefTerm = "ExpansionContainers,InstalledBoxes"))
	bool Func_InitStashContainers(const FStashData& MainStash, const TArray<FStashData>& ExpansionContainers,
		const TArray<FInventoryItem>& InstalledBoxes, UDataTable* ItemDefinitions, UDataTable* ContainerLayouts,
		FName& FailureReason);

	UFUNCTION(BlueprintCallable, Category = "Inventory|Stash", meta = (DisplayName = "Func_InitStashFromPlayerData"))
	bool Func_InitStashFromPlayerData(const FPlayerData& PlayerData, UDataTable* ItemDefinitions,
		UDataTable* ContainerLayouts, FName& FailureReason);

	UFUNCTION(BlueprintPure, Category = "Inventory|Stash", meta = (DisplayName = "Func_GetStashContainer"))
	bool Func_GetStashContainer(FGuid ContainerGUID, FStashData& Container) const;

	UFUNCTION(BlueprintPure, Category = "Inventory|Stash", meta = (DisplayName = "Func_GetVisibleStashContainerGUIDs"))
	TArray<FGuid> Func_GetVisibleStashContainerGUIDs() const;

	UFUNCTION(BlueprintPure, Category = "Inventory|Storage", meta = (DisplayName = "Func_CanInsertIntoContainer"))
	bool Func_CanInsertIntoContainer(FGuid ContainerGUID, FName ItemDefinitionID, FName& FailureReason) const;

	UFUNCTION(BlueprintCallable, Category = "Inventory|Stash", meta = (DisplayName = "Func_AddItemToContainer"))
	FAddItemResult Func_AddItemToContainer(FGuid ContainerGUID, const FInventoryItem& NewItem,
		bool bIsAutoPlace, int32 TargetGridIndex, FIntPoint TargetPosition);

	UFUNCTION(BlueprintCallable, Category = "Inventory|Stash", meta = (DisplayName = "Func_MoveItemBetweenContainers"))
	FAddItemResult Func_MoveItemBetweenContainers(FGuid SourceContainerGUID, FGuid TargetContainerGUID, FGuid ItemGUID,
		bool bIsAutoPlace, int32 TargetGridIndex, FIntPoint TargetPosition, bool bRotated);

	UFUNCTION(BlueprintCallable, Category = "Inventory|Stash", meta = (DisplayName = "Func_RemoveItemFromContainer"))
	bool Func_RemoveItemFromContainer(FGuid ContainerGUID, FGuid ItemGUID, FInventoryItem& RemovedItem, FName& FailureReason);

	UFUNCTION(BlueprintCallable, Category = "Inventory|Stash", meta = (DisplayName = "Func_SwapItemsBetweenContainers"))
	bool Func_SwapItemsBetweenContainers(FGuid SourceContainerGUID, FGuid TargetContainerGUID,
		FGuid SourceItemGUID, FGuid TargetItemGUID, FName& FailureReason);

	UFUNCTION(BlueprintCallable, Category = "Inventory|Stash", meta = (DisplayName = "Func_MergeStacksBetweenContainers"))
	bool Func_MergeStacksBetweenContainers(FGuid SourceContainerGUID, FGuid TargetContainerGUID,
		FGuid SourceItemGUID, FGuid TargetItemGUID, int32& MovedQuantity, FName& FailureReason);

	UFUNCTION(BlueprintCallable, Category = "Inventory|Stash", meta = (DisplayName = "Func_InstallStashBox"))
	bool Func_InstallStashBox(FGuid BoxItemGUID, FName BoxLayoutRowName, FGameplayTag StorageTag,
		int32 ContainerLevel, FName& FailureReason);

	UFUNCTION(BlueprintCallable, Category = "Inventory|Stash", meta = (DisplayName = "Func_UninstallStashBox"))
	FAddItemResult Func_UninstallStashBox(FGuid BoxItemGUID, bool bRotated);

	UFUNCTION(BlueprintCallable, Category = "Inventory|Storage", meta = (DisplayName = "Func_EquipContainerItem"))
	bool Func_EquipContainerItem(FGuid SourceContainerGUID, FGuid ContainerItemGUID, FName LayoutRowName,
		FGameplayTag StorageTag, FGameplayTag EquipmentSlotTag, FName& FailureReason);

	UFUNCTION(BlueprintCallable, Category = "Inventory|Storage", meta = (DisplayName = "Func_UnequipContainerItem"))
	FAddItemResult Func_UnequipContainerItem(FGuid ContainerItemGUID, bool bRotated);

public:
    // Confirmed server state only. No legacy FPlayerData/FStashData projection.
    UFUNCTION(BlueprintCallable, Category = "Inventory|Backend")
    bool Func_LoadBackendSnapshot(const FBackendInventorySnapshot& Snapshot, FName& FailureReason);

    UFUNCTION(BlueprintCallable, Category = "Inventory|Backend")
    EBackendInventoryDeltaApplyResult Func_ApplyBackendDelta(const FBackendInventoryDelta& Delta, FName& FailureReason);

    UFUNCTION(BlueprintPure, Category = "Inventory|Backend")
    bool Func_HasBackendSnapshot() const { return bHasBackendSnapshot; }

    UFUNCTION(BlueprintPure, Category = "Inventory|Backend")
    bool Func_IsBackendSnapshotRequired() const { return bBackendSnapshotRequired; }

    // Returned values are view copies; edits never mutate the confirmed inventory.
    UFUNCTION(BlueprintPure, Category = "Inventory|Backend")
    FBackendInventorySnapshot Func_GetBackendSnapshot() const { return BackendSnapshot; }

    UFUNCTION(BlueprintPure, Category = "Inventory|Backend")
    bool Func_GetBackendItem(FGuid ItemId, FBackendInventoryItem& Item) const;

    UFUNCTION(BlueprintPure, Category = "Inventory|Backend")
    bool Func_GetBackendContainer(FGuid ContainerId, FBackendInventoryContainer& Container) const;

    UFUNCTION(BlueprintPure, Category = "Inventory|Backend")
    bool Func_GetBackendContainerForItem(FGuid OwnerItemId, FBackendInventoryContainer& Container) const;

    UFUNCTION(BlueprintPure, Category = "Inventory|Backend")
    bool Func_GetBackendContainerByStorageTag(const FString& StorageTag, FBackendInventoryContainer& Container) const;

    // GridIndex -1 selects all grids. IsAccessible must be checked separately before interaction.
    UFUNCTION(BlueprintPure, Category = "Inventory|Backend")
    TArray<FBackendInventoryItem> Func_GetBackendContainerItems(FGuid ContainerId, int32 GridIndex = -1) const;

    UFUNCTION(BlueprintPure, Category = "Inventory|Backend")
    TArray<FBackendInventoryContainer> Func_GetBackendContainers(bool bAccessibleOnly = false) const;

    UFUNCTION(BlueprintPure, Category = "Inventory|Backend")
    bool Func_GetBackendSlot(const FString& SlotTag, FBackendInventorySlot& Slot) const;

    UFUNCTION(BlueprintPure, Category = "Inventory|Backend")
    bool Func_GetBackendEquippedItem(const FString& SlotTag, FBackendInventoryItem& Item) const;

    // Also called by Func_ClearInventory during account logout/teardown.
    UFUNCTION(BlueprintCallable, Category = "Inventory|Backend")
    void Func_ClearBackendInventory();

    UPROPERTY(BlueprintAssignable, Category = "Inventory|Backend")
    FOnInventoryChanged OnBackendInventoryChanged;

    UPROPERTY(BlueprintAssignable, Category = "Inventory|Backend")
    FOnBackendSnapshotRequired OnBackendSnapshotRequired;

private:
    // Single source of item/container/slot values. Indices contain offsets only.
    UPROPERTY(Transient)
    FBackendInventorySnapshot BackendSnapshot;

    bool bHasBackendSnapshot = false;
    bool bBackendSnapshotRequired = false;
    TMap<FGuid, int32> BackendItemIndices;
    TMap<FGuid, int32> BackendContainerIndices;
    TMap<FString, int32> BackendSlotIndices;
    TMap<FGuid, FString> BackendAppliedTransactions;
    TArray<FGuid> BackendTransactionOrder;
    void RebuildBackendIndices();
    EBackendInventoryDeltaApplyResult RequireBackendSnapshot(FName Reason, FName& FailureReason);

private:
	UPROPERTY(BlueprintReadOnly, Category = "Inventory|Equipment", meta = (AllowPrivateAccess = "true"))
	TMap<FGameplayTag, FInventoryItem> EquippedItems;

	FName CheckEquipmentDefinition(const UDataTable* Definitions, FName ItemDefinitionID,
		FGameplayTag EquipmentSlotTag) const;
	FGameplayTag GetEquipmentStorageTag(FGameplayTag EquipmentSlotTag) const;
	bool InitializeEquippedItems(const TArray<FInventoryItem>& Items, FName& FailureReason);
	void NotifyInventoryChanged();

	UPROPERTY(BlueprintReadOnly, Category = "Inventory|Stash", meta = (AllowPrivateAccess = "true"))
	TMap<FGuid, FStashData> StashContainers;

	UPROPERTY(BlueprintReadOnly, Category = "Inventory|Stash", meta = (AllowPrivateAccess = "true"))
	FGuid MainStashContainerGUID;

	FName CheckContainerInsert(const FStashData& Container, const UDataTable* ItemDefinitions, FName ItemDefinitionID) const;
	FAddItemResult AddItemToGrid(FStashData& Container, const UDataTable* ItemDefinitions,
		const UDataTable* ContainerLayouts, const FInventoryItem& NewItem, bool bIsAutoPlace,
		int32 TargetGridIndex, FIntPoint TargetPosition);
	FAddItemResult ReturnContainerItemToMain(FStashData& Container, bool bRotated);

	UPROPERTY()
	TObjectPtr<UDataTable> StashItemDefinitions;

	UPROPERTY()
	TObjectPtr<UDataTable> StashContainerLayouts;
};
