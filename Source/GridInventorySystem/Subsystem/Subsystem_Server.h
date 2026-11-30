#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Http.h"
#include "Data/ServerPlayerData.h"
#include "Subsystem_Server.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnServerLoginCompleted, bool, bSuccess, const FString&, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnServerLogoutCompleted, bool, bSuccess, const FString&, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnServerPlayerDataCompleted,
    bool, bSuccess, const FServerPlayerData&, Data, const FString&, Error);

UCLASS(BlueprintType, Config = Game, DefaultConfig)
class GRIDINVENTORYSYSTEM_API USubsystem_Server : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    // Blueprint requests.
    UFUNCTION(BlueprintCallable, Category = "Server|Login")
    bool LoginRequest(const FString& UserID, const FString& UserPW);

    UFUNCTION(BlueprintCallable, Category = "Server|Login")
    bool LogoutRequest();

    UFUNCTION(BlueprintCallable, Category = "Server|Data")
    bool PlayerDataRequest();

    UFUNCTION(BlueprintPure, Category = "Server|Data")
    bool HasPlayerData() const;

    UFUNCTION(BlueprintPure, Category = "Server|Data")
    FServerPlayerData GetPlayerData() const;

    // Adapter for the existing ItemManager/BPC inventory initialization functions.
    UFUNCTION(BlueprintPure, Category = "Server|Data")
    bool GetInventoryPlayerData(FPlayerData& OutData) const;

    UFUNCTION(BlueprintPure, Category = "Server")
    bool IsLoggedIn() const;

    UFUNCTION(BlueprintPure, Category = "Server")
    bool IsRequestInFlight() const;

    UFUNCTION(BlueprintPure, Category = "Server")
    FString GetLastError() const;

    // Blueprint events.
    UPROPERTY(BlueprintAssignable, Category = "Server|Login")
    FOnServerLoginCompleted OnLoginCompleted;

    UPROPERTY(BlueprintAssignable, Category = "Server|Login")
    FOnServerLogoutCompleted OnLogoutCompleted;

    UPROPERTY(BlueprintAssignable, Category = "Server|Data")
    FOnServerPlayerDataCompleted OnPlayerDataCompleted;

private:
    // Response callbacks, in the same order as the requests.
    void OnLoginResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully);
    void OnLogoutResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully);
    void OnPlayerDataResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully);

    // HTTP helpers.
    using FResponseCallback = void (USubsystem_Server::*)(FHttpRequestPtr, FHttpResponsePtr, bool);
    bool ProcessRequest(const TCHAR* Route, const TCHAR* Verb, const FString& Body,
        FResponseCallback Callback, bool bRequiresAuthentication = false);
    FString Endpoint(const TCHAR* Route) const;
    static FString ResponseError(FHttpResponsePtr Response, bool bConnectedSuccessfully);

    // Session helpers.
    bool AuthorizeRequest(const FHttpRequestRef& Request) const;
    void ClearSession();

    // Subsystem lifecycle.
    virtual void Deinitialize() override;

    // State.
    FString BaseUrl = TEXT("http://127.0.0.1:5099/api");
    FString AccessToken;
    FHttpRequestPtr PendingRequest;
    FString LoggedInUserID;
    FGuid PlayerId;
    FDateTime SessionExpiresAt;
    bool bIsRequestInFlight = false;
    FString LastError;
    bool bHasPlayerData = false;
    UPROPERTY(Transient) FServerPlayerData CachedPlayerData;
    UPROPERTY(Transient) FPlayerData CachedInventoryPlayerData;
};
