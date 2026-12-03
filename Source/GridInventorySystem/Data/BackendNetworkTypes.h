#pragma once
#include "CoreMinimal.h"
#include "BackendNetworkTypes.generated.h"

/** Public session identity only. The bearer token stays private in Subsystem_Network. */
USTRUCT(BlueprintType)
struct GRIDINVENTORYSYSTEM_API FBackendLoginInfo
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Backend|Login") FGuid PlayerId;
    UPROPERTY(BlueprintReadOnly, Category="Backend|Login") FString UserId;
    UPROPERTY(BlueprintReadOnly, Category="Backend|Login") FDateTime ExpiresAt;
};

/** Confirmed three-player assignment. BP owns session connection and level travel. */
USTRUCT(BlueprintType)
struct GRIDINVENTORYSYSTEM_API FMatchingGameEntry
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Matching") FGuid MatchId;
    UPROPERTY(BlueprintReadOnly, Category="Matching") FString MapId;
    UPROPERTY(BlueprintReadOnly, Category="Matching") FGuid HostPlayerId;
    UPROPERTY(BlueprintReadOnly, Category="Matching") TArray<FGuid> PlayerIds;
    UPROPERTY(BlueprintReadOnly, Category="Matching") FDateTime CreatedAt;
    UPROPERTY(BlueprintReadOnly, Category="Matching") bool bIsHost = false;
};
