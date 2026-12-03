#pragma once
#include "CoreMinimal.h"
#include "Data/BackendInventoryTypes.h"
#include "Data/BackendNetworkTypes.h"

// Wire codec only: never constructs legacy FPlayerData/FStashData or changes inventory state.
namespace BackendInventoryJson
{
    GRIDINVENTORYSYSTEM_API bool ReadSnapshot(const FString& Body, FBackendInventorySnapshot& Out, FString& Error);
    GRIDINVENTORYSYSTEM_API bool ReadResult(const FString& Body, FBackendInventoryOperationResult& Out, FString& Error);
    GRIDINVENTORYSYSTEM_API bool ReadLogin(const FString& Body, FBackendLoginInfo& Out, FString& Token, FString& Error);
    GRIDINVENTORYSYSTEM_API bool WriteCommand(const FBackendInventoryCommand& Command, FString& Body, FString& Error);
}
