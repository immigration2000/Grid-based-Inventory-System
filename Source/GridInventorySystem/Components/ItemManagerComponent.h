// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ItemManagerComponent.generated.h"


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
	/*UFUNCTION(BlueprintCallable, Category = "Item")
	void AddItem(FName ItemName, int32 Quantity);
	UFUNCTION(BlueprintCallable, Category = "Item")
	void RemvoeItem(FName ItemName, int32 Quantity);
	UFUNCTION(BlueprintCallable, Category = "Item")
	void MoveItem(FName ItemName, int32 Quantity);
	UFUNCTION(BlueprintCallable, Category = "Item")
	void SwapItem(FName ItemName, int32 Quantity);


	UFUNCTION(BlueprintCallable, Category = "Item")
	void MergeStack(FName ItemName, int32 Quantity);*/
	//UFUNCTION(BlueprintCallable, Category = "Item")
	//void AddItem(FName ItemName, int32 Quantity);

		
};
