// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "../Data/DataStruct.h"

#include "JsonHelper.generated.h"

/**
 * 
 */
UCLASS()
class GRIDINVENTORYSYSTEM_API UJsonHelper : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable)
	static FString MakeJsonFromLoginRequest(const FNetLoginRequest res);
	
};
