#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Http.h"
#include "Data/DataStruct.h"
#include "Subsystem_Network.generated.h"

class UItemManagerComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnOnTryLoginSignature, bool, bSuccess, const FPlayerData&, NetLoginResult);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSaveInventorySignature, bool, bSuccess, const FString&, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLogoutSignature, bool, bSuccess, const FString&, Error);

UCLASS(BlueprintType, Config=Game, DefaultConfig)
class GRIDINVENTORYSYSTEM_API USubsystem_Network : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    UFUNCTION(BlueprintCallable, Category="Login")
    void TryLogin(FNetLoginRequest res);

    UFUNCTION(BlueprintCallable, Category="Login")
    void LoadMockLoginResult();

    // Capture current BPC data immediately. Does not reinitialize or refresh the UI.
    UFUNCTION(BlueprintCallable, Category="Inventory|Network")
    void SaveInventory(UItemManagerComponent* ItemManager);

    // Save the current inventory before ending the server session.
    UFUNCTION(BlueprintCallable, Category="Login")
    void LogoutAndSave(UItemManagerComponent* ItemManager);

    UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category="Network")
    FString BaseUrl = TEXT("http://127.0.0.1:9999/api");

    UPROPERTY(BlueprintAssignable, Category="Login")
    FOnOnTryLoginSignature OnTryLoginCompleted;

    UPROPERTY(BlueprintAssignable, Category="Inventory|Network")
    FOnSaveInventorySignature OnSaveInventoryCompleted;

    UPROPERTY(BlueprintAssignable, Category="Login")
    FOnLogoutSignature OnLogoutCompleted;

    UPROPERTY(BlueprintReadOnly, Category="Login")
    FPlayerData LastLoginResult;

    UPROPERTY(BlueprintReadOnly, Category="Network")
    FString LastError;

    UPROPERTY(BlueprintReadOnly, Category="Network")
    int64 InventoryVersion = 0;

    UPROPERTY(BlueprintReadOnly, Category="Network")
    bool bIsRequestInFlight = false;

    virtual void Deinitialize() override;

private:
    FString AccessToken;
    FHttpRequestPtr PendingRequest;
    FPlayerData PendingSaveData;
    bool bLogoutRequest = false;
    void BeginInventoryRequest(UItemManagerComponent* ItemManager, bool bLogout);
    void OnTryLoginResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully);
    void OnSaveInventoryResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully);
    void CompleteLoginFromJson(const FString& Body, bool bRequireSession = false);
    void FailLogin(const FString& Error);
    void FailSave(const FString& Error, bool bLogout = false);
    FString Endpoint(const TCHAR* Route) const;
    static FString ResponseError(FHttpResponsePtr Response, bool bConnectedSuccessfully);
};
