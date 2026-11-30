#pragma once

#include "CoreMinimal.h"
#include "Data/DataStruct.h"
#include "Data/ServerPlayerData.h"
#include "Engine/DataTable.h"
#include "InventoryTestTypes.generated.h"

// Transient table fixtures; these are not gameplay layout definitions.
USTRUCT()
struct FInventoryTestGrid
{
	GENERATED_BODY()
	UPROPERTY() FIntPoint GridSize = FIntPoint(4, 4);
};

USTRUCT()
struct FInventoryTestLayout : public FTableRowBase
{
	GENERATED_BODY()
	UPROPERTY() TArray<FInventoryTestGrid> Grids;
};

UCLASS()
class UInventoryTestChangeCounter : public UObject
{
	GENERATED_BODY()
public:
	int32 Count = 0;
	UFUNCTION() void Changed() { ++Count; }
};

UCLASS()
class UMatchingStateTestObserver : public UObject
{
    GENERATED_BODY()
public:
    int32 Count = 0;
    EMatchingState State = EMatchingState::Idle;
    FGuid EntryId;

    UFUNCTION() void Changed(EMatchingState NewState, const FMatchingReservation& Reservation, const FString& Error)
    {
        ++Count;
        State = NewState;
        EntryId = Reservation.EntryId;
    }
};

UCLASS()
class UServerLoginTestObserver : public UObject
{
    GENERATED_BODY()
public:
    int32 LoginCount = 0;
    int32 LogoutCount = 0;
    int32 PlayerDataCount = 0;
    bool bLastSuccess = false;
    FString LastError;
    FServerPlayerData PlayerData;

    UFUNCTION() void LoginCompleted(bool bSuccess, const FString& Error)
    {
        ++LoginCount;
        bLastSuccess = bSuccess;
        LastError = Error;
    }

    UFUNCTION() void LogoutCompleted(bool bSuccess, const FString& Error)
    {
        ++LogoutCount;
        bLastSuccess = bSuccess;
        LastError = Error;
    }

    UFUNCTION() void PlayerDataCompleted(bool bSuccess, const FServerPlayerData& Data, const FString& Error)
    {
        ++PlayerDataCount;
        bLastSuccess = bSuccess;
        LastError = Error;
        PlayerData = Data;
    }
};
