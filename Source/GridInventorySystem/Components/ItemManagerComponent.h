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
};
