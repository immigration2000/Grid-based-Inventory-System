// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "../Data/DataStruct.h"
#include "Data/ServerPlayerData.h"

#include "JsonHelper.generated.h"

/**
 * 
 */
UCLASS()
class GRIDINVENTORYSYSTEM_API UJsonHelper : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:

	static FString MakeJsonFromLoginRequest(const FNetLoginRequest res);
	
	static bool MakeLoginResultFromJson(const TSharedPtr<FJsonObject>& JsonObject,FPlayerData& OutResult);

	// v1 auth returns a token; the separate inventory snapshot is adapted for the existing UI.
	static bool MakePlayerDataFromInventoryV1(const TSharedPtr<FJsonObject>& JsonObject,
		const FString& UserID, FPlayerData& OutResult, int64& OutRevision);

    // Parse /players/me atomically and keep an adapter for the existing inventory UI.
    static bool MakePlayerDataFromServer(const TSharedPtr<FJsonObject>& JsonObject,
        const FString& UserID, const FGuid& ExpectedPlayerId,
        FServerPlayerData& OutResult, FPlayerData& OutInventoryPlayerData);
	
};
