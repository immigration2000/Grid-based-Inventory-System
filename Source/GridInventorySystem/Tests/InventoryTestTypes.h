#pragma once

#include "CoreMinimal.h"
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
