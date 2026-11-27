#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Http.h"
#include "TimerManager.h"
#include "Data/DataStruct.h"
#include "Subsystem_Network.generated.h"

class UItemManagerComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnOnTryLoginSignature, bool, bSuccess, const FPlayerData&, NetLoginResult);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSaveInventorySignature, bool, bSuccess, const FString&, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLogoutSignature, bool, bSuccess, const FString&, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnMatchingStateSignature, EMatchingState, State,
    const FMatchingReservation&, Reservation, const FString&, Error);

enum class EMatchingRequestKind : uint8 { None, Reserve, Cancel, Status };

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

    // v1 ends the session; legacy servers save the snapshot before logout.
    UFUNCTION(BlueprintCallable, Category="Login")
    void LogoutAndSave(UItemManagerComponent* ItemManager);

    // An empty MapId selects beacon. An uncertain request is retried with the same ID.
    UFUNCTION(BlueprintCallable, Category="Matching")
    void StartMatching(const FString& MapId);

    UFUNCTION(BlueprintCallable, Category="Matching")
    void CancelMatching();

    UFUNCTION(BlueprintCallable, Category="Matching")
    void RefreshMatchingStatus();

    UFUNCTION(BlueprintPure, Category="Matching")
    bool IsMatchingRequestInFlight() const;

    // Local UI state: Reserved from the server maps to Matching.
    UPROPERTY(BlueprintReadOnly, Category="Matching")
    EMatchingState MatchingState = EMatchingState::Idle;

    // False until this session receives a reservation or confirmation that none is active.
    UPROPERTY(BlueprintReadOnly, Category="Matching")
    bool bHasMatchingStatus = false;

    UPROPERTY(BlueprintReadOnly, Category="Matching")
    FMatchingReservation CurrentMatching;

    UPROPERTY(BlueprintReadOnly, Category="Matching")
    FString LastMatchingError;

    // The state, reservation and error properties have already been updated when this fires.
    UPROPERTY(BlueprintAssignable, Category="Matching")
    FOnMatchingStateSignature OnMatchingStateChanged;

    UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category="Network")
    FString BaseUrl = TEXT("http://127.0.0.1:5099/api");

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
    FHttpRequestPtr MatchingRequest;
    EMatchingRequestKind MatchingRequestKind = EMatchingRequestKind::None;
    FGuid MatchingStartRequestId;
    FGuid MatchingCancelRequestId;
    FString MatchingMapId;
    bool bCancelMatchingPending = false;
    FTimerHandle MatchingPollTimer;
    void SendMatchingRequest(EMatchingRequestKind Kind);
    void OnMatchingResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully);
    void UpdateMatchingState(EMatchingState State, const FString& Error = FString());
    void ApplyMatchingState(EMatchingState State, FMatchingReservation Reservation, bool bHasStatus,
        FString Error = FString(), bool bNotify = true);
    void StartMatchingPolling();
    void StopMatchingPolling();
    void ClearMatchingRequests();
    void ResetMatchingClient(bool bNotify = true);
    void BeginInventoryRequest(UItemManagerComponent* ItemManager, bool bLogout);
    void OnTryLoginResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully);
    void OnV1InventoryResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully);
    void OnSaveInventoryResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully);
    void CompleteLoginFromJson(const FString& Body, bool bRequireSession = false);
    void FailLogin(const FString& Error);
    void FailSave(const FString& Error, bool bLogout = false);
    FString Endpoint(const TCHAR* Route) const;
    bool UsesBackendApi() const;
    static FString ResponseError(FHttpResponsePtr Response, bool bConnectedSuccessfully);
};
