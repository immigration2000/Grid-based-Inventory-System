#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Http.h"
#include "Subsystem_Server.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnServerLoginCompleted, bool, bSuccess, const FString&, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnServerLogoutCompleted, bool, bSuccess, const FString&, Error);

UCLASS(BlueprintType, Config = Game, DefaultConfig)
class GRIDINVENTORYSYSTEM_API USubsystem_Server : public UGameInstanceSubsystem
{
    GENERATED_BODY()

// Requests for Blueprint to call. The subsystem owns the request objects and handles the responses.
public:
    
    UFUNCTION(BlueprintCallable, Category = "Server|Login")
    bool LoginRequest(const FString& UserID, const FString& UserPW);

    UFUNCTION(BlueprintCallable, Category = "Server|Login")
    bool LogoutRequest();

	UFUNCTION(BlueprintCallable, Category = "Server|Data")
    bool PlayerDataRequest();

// Events for Blueprint to bind to. The subsystem does not own the delegate objects.
public:
    UPROPERTY(BlueprintAssignable, Category = "Server|Login")
    FOnServerLoginCompleted OnLoginCompleted;

    UPROPERTY(BlueprintAssignable, Category = "Server|Login")
    FOnServerLogoutCompleted OnLogoutCompleted;

// Internal state and helpers.
private:
    FString BaseUrl = TEXT("http://127.0.0.1:5099/api");

    bool IsLoggedIn() const;

    // C++ callers can authorize a request without exposing the token to Blueprint.
    bool AuthorizeRequest(const FHttpRequestRef& Request) const;

    virtual void Deinitialize() override;

    FString AccessToken;
    FHttpRequestPtr PendingRequest;
    FString LoggedInUserID;
    FGuid PlayerId;
    FDateTime SessionExpiresAt;
    bool bIsRequestInFlight = false;
    FString LastError;

    FString Endpoint(const TCHAR* Route) const;
    void OnLoginResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully);
    void OnLogoutResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully);

    void ClearSession();
    static FString ResponseError(FHttpResponsePtr Response, bool bConnectedSuccessfully);
	bool ProcessRequest(const TCHAR* Route, const TCHAR* Verb, const FString& Body, TFunction<void(FHttpRequestPtr, FHttpResponsePtr, bool)> Callback);
};
