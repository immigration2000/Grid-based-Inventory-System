#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Subsystem_Server.generated.h"

UCLASS(BlueprintType, Config = Game, DefaultConfig)
class GRIDINVENTORYSYSTEM_API USubsystem_Server : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category = "Server")
    FString BaseUrl = TEXT("http://127.0.0.1:5099/api");
};
