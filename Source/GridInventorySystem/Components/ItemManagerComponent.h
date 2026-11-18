// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Data/DataStruct.h"
#include "ItemManagerComponent.generated.h"

class UDataTable;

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

private:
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
