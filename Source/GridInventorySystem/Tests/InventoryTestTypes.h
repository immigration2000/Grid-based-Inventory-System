#pragma once

#include "CoreMinimal.h"
#include "Data/DataStruct.h"
#include "Engine/DataTable.h"
#include "Subsystem/Subsystem_Network.h"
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
    int32 ReadyCount = 0;
    FMatchingGameEntry GameEntry;
    UPROPERTY() TObjectPtr<USubsystem_Network> Network;
    bool bCancelOnMatched = false;
    bool bLoginOnMatched = false;
    bool bReadyCacheVisible = false;

    UFUNCTION() void Changed(EMatchingState NewState, const FMatchingReservation& Reservation, const FString& Error)
    {
        ++Count;
        State = NewState;
        EntryId = Reservation.EntryId;
        if (Network && NewState == EMatchingState::Matched)
        {
            if (bCancelOnMatched) Network->CancelMatching();
            if (bLoginOnMatched) Network->TryLogin(FNetLoginRequest{});
        }
    }

    UFUNCTION() void Ready(const FMatchingGameEntry& Entry)
    {
        ++ReadyCount; GameEntry = Entry;
        FMatchingGameEntry Cached;
        bReadyCacheVisible = Network && Network->GetMatchingGameEntry(Cached) && Cached.MatchId == Entry.MatchId
            && Network->MatchingState == EMatchingState::Matched;
    }
};
