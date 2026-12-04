#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Http.h"
#include "TimerManager.h"
#include "Data/DataStruct.h"
#include "Data/BackendInventoryTypes.h"
#include "Data/BackendNetworkTypes.h"
#include "Subsystem_Network.generated.h"

class UItemManagerComponent;
// Legacy BP symbols remain so the user can rewire existing graphs manually.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnOnTryLoginSignature, bool, bSuccess, const FPlayerData&, NetLoginResult);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSaveInventorySignature, bool, bSuccess, const FString&, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLogoutSignature, bool, bSuccess, const FString&, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnMatchingStateSignature, EMatchingState, State, const FMatchingReservation&, Reservation, const FString&, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnMatchingReadySignature, const FMatchingGameEntry&, Entry);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnBackendLoginSignature, bool, bSuccess, const FString&, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnBackendOperationSignature, FGuid, RequestId, bool, bSuccess, const FBackendInventoryOperationResult&, Result, const FString&, Error);
enum class EMatchingRequestKind : uint8 { None, Reserve, Cancel, Status, LegacyStatus, StartStatus, StartLegacyStatus, ReplaceReservation };

UCLASS(BlueprintType, Config=Game, DefaultConfig)
class GRIDINVENTORYSYSTEM_API USubsystem_Network : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable, Category="Login") void TryLogin(FNetLoginRequest res);
    // Disabled legacy mock; bind OnBackendLoginCompleted for the M1 path.
    UFUNCTION(BlueprintCallable, Category="Login") void LoadMockLoginResult();
    // Kept for old BP pins. Full snapshot upload is deliberately unsupported.
    UFUNCTION(BlueprintCallable, Category="Inventory|Network") void SaveInventory(UItemManagerComponent* ItemManager);
    // Session logout only; the ItemManager parameter is retained for old BP pins.
    UFUNCTION(BlueprintCallable, Category="Login") void LogoutAndSave(UItemManagerComponent* ItemManager);

    // Canonical private inventory store, owned by this GameInstance subsystem. Never replicated.
    UFUNCTION(BlueprintCallable, Category="Inventory|Backend") UItemManagerComponent* GetBackendItemManager();
    UFUNCTION(BlueprintCallable, Category="Inventory|Backend") void RefreshBackendInventory();
    // Server source/revision/definitionVersion/requestId are filled in C++, not by BP.
    UFUNCTION(BlueprintCallable, Category="Inventory|Backend")
    FGuid RequestBackendInventoryOperation(EBackendInventoryOperation Operation, FGuid ItemId,
        const FBackendInventoryLocation& Destination, FGuid TargetItemId, int32 Quantity = 0);
    // Chooses Move/Rotate/Equip/Unequip. Quantity=0 in the general function means absent/all for Merge.
    UFUNCTION(BlueprintCallable, Category="Inventory|Backend") FGuid RequestBackendItemMove(FGuid ItemId, const FBackendInventoryLocation& Destination);
    UFUNCTION(BlueprintCallable, Category="Inventory|Backend") void RetryPendingBackendOperation();
    UFUNCTION(BlueprintPure, Category="Inventory|Backend") bool HasPendingBackendOperation() const { return bHasPendingBackendOperation; }
    UFUNCTION(BlueprintPure, Category="Inventory|Backend") FGuid GetPendingBackendRequestId() const;
    UFUNCTION(BlueprintPure, Category="Login") bool IsBackendLoggedIn() const { return bBackendLoggedIn; }
    UPROPERTY(BlueprintReadOnly, Category="Login") FBackendLoginInfo BackendLoginInfo;
    UPROPERTY(BlueprintAssignable, Category="Login") FOnBackendLoginSignature OnBackendLoginCompleted;
    UPROPERTY(BlueprintAssignable, Category="Inventory|Backend") FOnBackendLoginSignature OnBackendInventoryLoaded;
    // bSuccess means the server committed; Error=InventoryResyncRequired means wait for refresh.
    // Result.Status=Pending is uncertain, not a rejection; retry the existing request ID.
    UPROPERTY(BlueprintAssignable, Category="Inventory|Backend") FOnBackendOperationSignature OnBackendOperationCompleted;
    UPROPERTY(BlueprintReadOnly, Category="Inventory|Backend") FBackendInventoryOperationResult LastBackendOperationResult;

    UFUNCTION(BlueprintCallable, Category="Matching") void StartMatching(const FString& MapId);
    UFUNCTION(BlueprintCallable, Category="Matching") void CancelMatching();
    UFUNCTION(BlueprintCallable, Category="Matching") void RefreshMatchingStatus();
    UFUNCTION(BlueprintPure, Category="Matching") bool IsMatchingRequestInFlight() const;
    UPROPERTY(BlueprintReadOnly, Category="Matching") EMatchingState MatchingState = EMatchingState::Idle;
    UPROPERTY(BlueprintReadOnly, Category="Matching") bool bHasMatchingStatus = false;
    UPROPERTY(BlueprintReadOnly, Category="Matching") FMatchingReservation CurrentMatching;
    UPROPERTY(BlueprintReadOnly, Category="Matching") FString LastMatchingError;
    UPROPERTY(BlueprintAssignable, Category="Matching") FOnMatchingStateSignature OnMatchingStateChanged;
    /** Bind before StartMatching. Fires once for a new Ready assignment from the active matching attempt. */
    UPROPERTY(BlueprintAssignable, Category="Matching") FOnMatchingReadySignature OnMatchingReady;
    /** Read the current assignment after recreating a widget or moving to another level. */
    UFUNCTION(BlueprintPure, Category="Matching") bool GetMatchingGameEntry(FMatchingGameEntry& Entry) const;
    UPROPERTY(BlueprintReadOnly, Category="Matching") FMatchingGameEntry CurrentGameEntry;
    UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category="Network") FString BaseUrl = TEXT("http://127.0.0.1:5099/api");

    // Compatibility pins only: no M1 success conversion into FPlayerData.
    UPROPERTY(BlueprintAssignable, Category="Login") FOnOnTryLoginSignature OnTryLoginCompleted;
    UPROPERTY(BlueprintAssignable, Category="Inventory|Network") FOnSaveInventorySignature OnSaveInventoryCompleted;
    UPROPERTY(BlueprintAssignable, Category="Login") FOnLogoutSignature OnLogoutCompleted;
    UPROPERTY(BlueprintReadOnly, Category="Login") FPlayerData LastLoginResult;
    UPROPERTY(BlueprintReadOnly, Category="Network") FString LastError;
    // Compatibility mirror for matching; canonical wire revision is ItemManager.Snapshot.Revision.
    UPROPERTY(BlueprintReadOnly, Category="Network") int64 InventoryVersion = 0;
    UPROPERTY(BlueprintReadOnly, Category="Network") bool bIsRequestInFlight = false;
    virtual void Deinitialize() override;
private:
#if WITH_DEV_AUTOMATION_TESTS
    friend class FMatchingEntryStateTest;
#endif
    FString AccessToken;
    FHttpRequestPtr PendingRequest;
    UPROPERTY(Transient) TObjectPtr<UItemManagerComponent> BackendItemManager;
    UPROPERTY(Transient) FBackendInventoryCommand PendingBackendCommand;
    FString PendingBackendBody;
    bool bHasPendingBackendOperation = false;
    bool bBackendLoggedIn = false;
    bool bBackendSnapshotForLogin = false;
    bool bBackendOperationLookup = false;
    void BeginBackendSnapshot(bool bForLogin);
    void SendBackendOperation(bool bLookup);
    void ClearPendingBackendOperation();
    void BackendOperationUncertain(const FString& Error);
    UFUNCTION() void OnBackendSnapshotRequired(FName Reason);
    void OnTryLoginResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnected);
    void OnBackendInventoryResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnected);
    void OnBackendOperationResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnected);
    void OnBackendLogoutResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnected);
    void FailLogin(const FString& Error);
    void FailSave(const FString& Error, bool bLogout = false);
    FString Endpoint(const TCHAR* Route) const;
    bool UsesBackendApi() const;
    static FString ResponseError(FHttpResponsePtr Response, bool bConnected);

    FHttpRequestPtr MatchingRequest;
    EMatchingRequestKind MatchingRequestKind = EMatchingRequestKind::None;
    FGuid MatchingStartRequestId;
    FGuid MatchingCancelRequestId;
    FString MatchingMapId;
    bool bCancelMatchingPending = false;
    TSet<FGuid> NotifiedMatchIds;
    FTimerHandle MatchingPollTimer;
    void SendMatchingRequest(EMatchingRequestKind Kind);
    void OnMatchingResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully);
    bool ApplyListenMatchingStatus(const FString& Body, bool bForExplicitStart = false);
    void ReplaceMatchingReservation(FMatchingReservation Reservation);
    void ApplyMatchingResult(FMatchingReservation Reservation, const FMatchingGameEntry* Entry = nullptr);
    void UpdateMatchingState(EMatchingState State, const FString& Error = FString());
    void ApplyMatchingState(EMatchingState State, FMatchingReservation Reservation, bool bHasStatus, FString Error = FString(), bool bNotify = true);
    void StartMatchingPolling();
    void StopMatchingPolling();
    void ClearMatchingRequests();
    void ResetMatchingClient(bool bNotify = true);
};
