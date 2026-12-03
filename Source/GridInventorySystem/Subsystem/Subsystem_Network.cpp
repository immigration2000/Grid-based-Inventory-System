#include "Subsystem/Subsystem_Network.h"
#include "Engine/World.h"
#include "Components/ItemManagerComponent.h"
#include "Data/BackendInventoryJson.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
bool ParseObject(const FString& Body, TSharedPtr<FJsonObject>& Object)
{ return FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Body), Object) && Object.IsValid(); }
}

FString USubsystem_Network::Endpoint(const TCHAR* Route) const
{ FString Root = BaseUrl; Root.RemoveFromEnd(TEXT("/")); return Root + Route; }
bool USubsystem_Network::UsesBackendApi() const
{ FString Root = BaseUrl; Root.RemoveFromEnd(TEXT("/")); return Root.EndsWith(TEXT("/api")); }

UItemManagerComponent* USubsystem_Network::GetBackendItemManager()
{
    if (!BackendItemManager)
    {
        BackendItemManager = NewObject<UItemManagerComponent>(this);
        BackendItemManager->OnBackendSnapshotRequired.AddDynamic(this, &USubsystem_Network::OnBackendSnapshotRequired);
    }
    return BackendItemManager;
}

void USubsystem_Network::TryLogin(FNetLoginRequest Request)
{
    if (bIsRequestInFlight || (bHasPendingBackendOperation && BackendLoginInfo.UserId != Request.UserID))
    {
        LastError = bIsRequestInFlight ? TEXT("RequestAlreadyInFlight") : TEXT("ResolvePendingOperationBeforeAccountChange");
        OnBackendLoginCompleted.Broadcast(false, LastError); return;
    }
    if (!UsesBackendApi()) { LastError = TEXT("BackendApiBaseRequired"); OnBackendLoginCompleted.Broadcast(false, LastError); return; }
    AccessToken.Reset(); InventoryVersion = 0; LastLoginResult = FPlayerData{};
    bBackendLoggedIn = false; LastError.Reset(); ResetMatchingClient();
    if (!bHasPendingBackendOperation) { GetBackendItemManager()->Func_ClearInventory(); BackendLoginInfo = FBackendLoginInfo{}; }
    if (Request.UserID.TrimStartAndEnd().IsEmpty() || Request.UserPW.IsEmpty()) { FailLogin(TEXT("MissingCredentials")); return; }
    auto Json = MakeShared<FJsonObject>(); Json->SetStringField(TEXT("userId"), Request.UserID); Json->SetStringField(TEXT("password"), Request.UserPW);
    FString Body; FJsonSerializer::Serialize(Json, TJsonWriterFactory<>::Create(&Body));
    PendingRequest = FHttpModule::Get().CreateRequest(); PendingRequest->SetURL(Endpoint(TEXT("/auth/login")));
    PendingRequest->SetVerb(TEXT("POST")); PendingRequest->SetTimeout(15.0f);
    PendingRequest->SetHeader(TEXT("Content-Type"), TEXT("application/json")); PendingRequest->SetContentAsString(Body);
    PendingRequest->OnProcessRequestComplete().BindUObject(this, &USubsystem_Network::OnTryLoginResponse);
    bIsRequestInFlight = true;
    if (!PendingRequest->ProcessRequest()) { PendingRequest.Reset(); bIsRequestInFlight = false; FailLogin(TEXT("RequestStartFailed")); }
}

void USubsystem_Network::OnTryLoginResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnected)
{
    if (Request != PendingRequest) return;
    PendingRequest.Reset(); bIsRequestInFlight = false;
    FString Error = ResponseError(Response, bConnected);
    FBackendLoginInfo Info; FString Token;
    if (!Error.IsEmpty() || !BackendInventoryJson::ReadLogin(Response->GetContentAsString(), Info, Token, Error)) { FailLogin(Error); return; }
    if (bHasPendingBackendOperation && Info.PlayerId != BackendLoginInfo.PlayerId) { FailLogin(TEXT("PendingOperationOwnerMismatch")); return; }
    BackendLoginInfo = MoveTemp(Info); AccessToken = MoveTemp(Token);
    BeginBackendSnapshot(true);
}

void USubsystem_Network::LoadMockLoginResult()
{
    LastError = TEXT("LegacyMockLoginDisabled");
    OnTryLoginCompleted.Broadcast(false, FPlayerData{});
    OnBackendLoginCompleted.Broadcast(false, LastError);
}
void USubsystem_Network::SaveInventory(UItemManagerComponent*)
{ FailSave(TEXT("ServerCommandsRequired")); }
void USubsystem_Network::LogoutAndSave(UItemManagerComponent*)
{
    if (bIsRequestInFlight) { FailSave(TEXT("RequestAlreadyInFlight"), true); return; }
    if (bHasPendingBackendOperation) { FailSave(TEXT("ResolvePendingOperationBeforeLogout"), true); return; }
    if (AccessToken.IsEmpty()) { FailSave(TEXT("NotLoggedInToServer"), true); return; }
    // The server releases active reservations before revoking the login token.
    // Let an already submitted matching request finish before starting logout.
    if (MatchingRequest.IsValid()) { FailSave(TEXT("RequestAlreadyInFlight"), true); return; }
    PendingRequest = FHttpModule::Get().CreateRequest(); PendingRequest->SetURL(Endpoint(TEXT("/auth/logout")));
    PendingRequest->SetVerb(TEXT("POST")); PendingRequest->SetTimeout(15.0f);
    PendingRequest->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + AccessToken);
    PendingRequest->OnProcessRequestComplete().BindUObject(this, &USubsystem_Network::OnBackendLogoutResponse);
    bIsRequestInFlight = true;
    if (!PendingRequest->ProcessRequest()) { PendingRequest.Reset(); bIsRequestInFlight = false; FailSave(TEXT("RequestStartFailed"), true); }
}
void USubsystem_Network::OnBackendLogoutResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnected)
{
    if (Request != PendingRequest) return;
    PendingRequest.Reset(); bIsRequestInFlight = false;
    const FString Error = ResponseError(Response, bConnected);
    if (!Error.IsEmpty() && (!Response.IsValid() || Response->GetResponseCode() != 401)) { FailSave(Error, true); return; }
    AccessToken.Reset(); InventoryVersion = 0; BackendLoginInfo = FBackendLoginInfo{};
    LastLoginResult = FPlayerData{}; LastError.Reset(); bBackendLoggedIn = false;
    LastBackendOperationResult = FBackendInventoryOperationResult{};
    GetBackendItemManager()->Func_ClearInventory(); ResetMatchingClient();
    OnLogoutCompleted.Broadcast(true, FString());
}

FString USubsystem_Network::ResponseError(FHttpResponsePtr Response, bool bConnected)
{
    if (!bConnected || !Response.IsValid()) return TEXT("ConnectionFailed");
    if (EHttpResponseCodes::IsOk(Response->GetResponseCode())) return FString();
    TSharedPtr<FJsonObject> Json; FString Error;
    if (ParseObject(Response->GetContentAsString(), Json) && Json->TryGetStringField(TEXT("errorCode"), Error)) return Error;
    return FString::Printf(TEXT("HTTP_%d"), Response->GetResponseCode());
}
void USubsystem_Network::FailLogin(const FString& Error)
{
    LastError = Error; AccessToken.Reset(); bBackendLoggedIn = false;
    OnBackendLoginCompleted.Broadcast(false, Error);
    // Existing BP can still show a failure, but M1 success is never projected into FPlayerData.
    OnTryLoginCompleted.Broadcast(false, FPlayerData{});
}
void USubsystem_Network::FailSave(const FString& Error, bool bLogout)
{
    LastError = Error;
    if (bLogout) OnLogoutCompleted.Broadcast(false, Error); else OnSaveInventoryCompleted.Broadcast(false, Error);
}
void USubsystem_Network::Deinitialize()
{
    ResetMatchingClient(false);
    if (PendingRequest.IsValid()) { PendingRequest->OnProcessRequestComplete().Unbind(); PendingRequest->CancelRequest(); PendingRequest.Reset(); }
    if (BackendItemManager)
    { BackendItemManager->OnBackendSnapshotRequired.RemoveDynamic(this, &USubsystem_Network::OnBackendSnapshotRequired); BackendItemManager->Func_ClearInventory(); }
    bIsRequestInFlight = false; bBackendLoggedIn = false; AccessToken.Reset(); InventoryVersion = 0;
    ClearPendingBackendOperation(); BackendLoginInfo = FBackendLoginInfo{};
    Super::Deinitialize();
}

// Matching transport. The HTTP server assigns the trio; BP handles session connection/travel.
namespace
{
FString WireGuid(const FGuid& Id) { return Id.ToString(EGuidFormats::DigitsWithHyphens).ToLower(); }
bool ReadReservationObject(const TSharedPtr<FJsonObject>& Json, FMatchingReservation& Result)
{
    if (!Json.IsValid()) return false;
    FString Raid, Entry, Created;
    return Json->TryGetStringField(TEXT("raidId"), Raid) && FGuid::Parse(Raid, Result.RaidId) && Result.RaidId.IsValid()
        && Json->TryGetStringField(TEXT("entryId"), Entry) && FGuid::Parse(Entry, Result.EntryId) && Result.EntryId.IsValid()
        && Json->TryGetStringField(TEXT("mapId"), Result.MapId) && !Result.MapId.IsEmpty()
        && Json->TryGetStringField(TEXT("status"), Result.Status)
        && (Result.Status == TEXT("Reserved") || Result.Status == TEXT("Cancelled"))
        && Json->TryGetStringField(TEXT("createdAt"), Created) && FDateTime::ParseIso8601(*Created, Result.CreatedAt);
}
bool ReadReservation(const FString& Body, FMatchingReservation& Result)
{
    TSharedPtr<FJsonObject> Json;
    return ParseObject(Body, Json) && ReadReservationObject(Json, Result);
}
bool ReadListenMatch(const FString& Body, const FGuid& PlayerId, FMatchingReservation& Reservation,
    FMatchingGameEntry& Entry, bool& bReady)
{
    TSharedPtr<FJsonObject> Json;
    const TSharedPtr<FJsonObject>* ReservationJson = nullptr;
    FString Status;
    if (!PlayerId.IsValid() || !ParseObject(Body, Json) || !Json->TryGetStringField(TEXT("status"), Status)
        || !Json->TryGetObjectField(TEXT("reservation"), ReservationJson)
        || !ReadReservationObject(*ReservationJson, Reservation) || Reservation.Status != TEXT("Reserved")) return false;
    bReady = Status == TEXT("Ready");
    if (Status == TEXT("Waiting"))
    {
        const auto Match = Json->TryGetField(TEXT("match"));
        return Match.IsValid() && Match->Type == EJson::Null;
    }
    if (!bReady) return false;
    const TSharedPtr<FJsonObject>* Match = nullptr;
    const TArray<TSharedPtr<FJsonValue>>* Players = nullptr;
    FString Id, Host, Created;
    if (!Json->TryGetObjectField(TEXT("match"), Match)
        || !(*Match)->TryGetStringField(TEXT("matchId"), Id) || !FGuid::Parse(Id, Entry.MatchId) || !Entry.MatchId.IsValid()
        || !(*Match)->TryGetStringField(TEXT("hostPlayerId"), Host) || !FGuid::Parse(Host, Entry.HostPlayerId) || !Entry.HostPlayerId.IsValid()
        || !(*Match)->TryGetStringField(TEXT("createdAt"), Created) || !FDateTime::ParseIso8601(*Created, Entry.CreatedAt)
        || !(*Match)->TryGetArrayField(TEXT("playerIds"), Players) || Players->Num() != 3) return false;
    TSet<FGuid> UniquePlayers;
    for (const auto& Value : *Players)
    {
        FString Text; FGuid IdValue;
        if (!Value.IsValid() || !Value->TryGetString(Text) || !FGuid::Parse(Text, IdValue)
            || !IdValue.IsValid() || UniquePlayers.Contains(IdValue)) return false;
        UniquePlayers.Add(IdValue); Entry.PlayerIds.Add(IdValue);
    }
    if (!UniquePlayers.Contains(PlayerId) || !UniquePlayers.Contains(Entry.HostPlayerId)) return false;
    Entry.MapId = Reservation.MapId;
    Entry.bIsHost = Entry.HostPlayerId == PlayerId;
    return true;
}
}

void USubsystem_Network::UpdateMatchingState(EMatchingState State, const FString& Error)
{
    ApplyMatchingState(State, CurrentMatching, bHasMatchingStatus, Error);
}

void USubsystem_Network::ApplyMatchingState(EMatchingState State, FMatchingReservation Reservation,
    bool bHasStatus, FString Error, bool bNotify)
{
    const bool bChanged = MatchingState != State || bHasMatchingStatus != bHasStatus || LastMatchingError != Error
        || CurrentMatching.RaidId != Reservation.RaidId || CurrentMatching.EntryId != Reservation.EntryId
        || CurrentMatching.MapId != Reservation.MapId || CurrentMatching.Status != Reservation.Status
        || CurrentMatching.CreatedAt != Reservation.CreatedAt;
    MatchingState = State;
    bHasMatchingStatus = bHasStatus;
    CurrentMatching = Reservation;
    if (State != EMatchingState::Matched) CurrentGameEntry = FMatchingGameEntry{};
    LastMatchingError = Error;
    if (bChanged && bNotify) OnMatchingStateChanged.Broadcast(State, Reservation, Error);
}

void USubsystem_Network::StartMatching(const FString& MapId)
{
    if (!UsesBackendApi()) { UpdateMatchingState(MatchingState, TEXT("MatchingRequiresBackendApi")); return; }
    if (bHasPendingBackendOperation || !bBackendLoggedIn) { UpdateMatchingState(MatchingState, TEXT("BackendInventoryNotReady")); return; }
    if (AccessToken.IsEmpty() || InventoryVersion <= 0) { UpdateMatchingState(MatchingState, TEXT("NotLoggedInToServer")); return; }
    const FString RequestedMap = MapId.IsEmpty() ? TEXT("beacon") : MapId;
    if (bIsRequestInFlight) { UpdateMatchingState(MatchingState, TEXT("RequestAlreadyInFlight")); return; }
    if (MatchingRequest.IsValid())
    {
        // Reuse the in-flight login/status read instead of losing a Ready click made during recovery.
        if (!MatchingStartRequestId.IsValid() && !bCancelMatchingPending)
        {
            if (MatchingRequestKind == EMatchingRequestKind::Status)
                MatchingRequestKind = EMatchingRequestKind::StartStatus;
            else if (MatchingRequestKind == EMatchingRequestKind::LegacyStatus)
                MatchingRequestKind = EMatchingRequestKind::StartLegacyStatus;
            else return;
            MatchingMapId = RequestedMap;
        }
        return;
    }
    if (CurrentMatching.Status == TEXT("Reserved"))
    {
        if (CurrentMatching.MapId != RequestedMap) UpdateMatchingState(MatchingState, TEXT("AlreadyMatching"));
        else
        {
            MatchingMapId = RequestedMap;
            // A new Ready click after entering a prior match starts a new round.
            if (MatchingState == EMatchingState::Matched) MatchingStartRequestId.Invalidate();
            SendMatchingRequest(EMatchingRequestKind::StartStatus);
        }
        return;
    }
    if (MatchingStartRequestId.IsValid() && MatchingMapId != RequestedMap)
    { UpdateMatchingState(MatchingState, TEXT("PreviousMatchingRequestUnresolved")); return; }
    const bool bNewRequest = !MatchingStartRequestId.IsValid();
    if (bNewRequest)
    {
        MatchingStartRequestId = FGuid::NewGuid(); MatchingMapId = RequestedMap;
    }
    ApplyMatchingState(bCancelMatchingPending ? EMatchingState::Canceling : EMatchingState::Requesting,
        bNewRequest ? FMatchingReservation{} : CurrentMatching, bHasMatchingStatus);
    if (MatchingStartRequestId.IsValid()) SendMatchingRequest(EMatchingRequestKind::Reserve);
}

void USubsystem_Network::CancelMatching()
{
    if (AccessToken.IsEmpty()) { UpdateMatchingState(MatchingState, TEXT("NotLoggedInToServer")); return; }
    bCancelMatchingPending = true; StopMatchingPolling();
    if (MatchingRequest.IsValid())
    {
        // A POST can have committed even if its response has not arrived. Do not abort it.
        UpdateMatchingState(EMatchingState::Canceling); return;
    }
    if (CurrentMatching.Status == TEXT("Reserved") && CurrentMatching.EntryId.IsValid())
    {
        if (!MatchingCancelRequestId.IsValid()) MatchingCancelRequestId = FGuid::NewGuid();
        UpdateMatchingState(EMatchingState::Canceling);
        if (MatchingCancelRequestId.IsValid()) SendMatchingRequest(EMatchingRequestKind::Cancel);
    }
    else if (MatchingStartRequestId.IsValid())
    {
        // Recover a lost start response using the SAME key, then cancel that reservation.
        UpdateMatchingState(EMatchingState::Canceling);
        if (MatchingStartRequestId.IsValid()) SendMatchingRequest(EMatchingRequestKind::Reserve);
    }
    else { bCancelMatchingPending = false; UpdateMatchingState(EMatchingState::Idle); }
}

void USubsystem_Network::RefreshMatchingStatus()
{
    if (!UsesBackendApi() || AccessToken.IsEmpty() || bIsRequestInFlight || MatchingRequest.IsValid()) return;
    SendMatchingRequest(EMatchingRequestKind::Status);
}

void USubsystem_Network::SendMatchingRequest(EMatchingRequestKind Kind)
{
    if (MatchingRequest.IsValid()) return;
    FString Route, Body;
    auto Json = MakeShared<FJsonObject>();
    if (Kind == EMatchingRequestKind::Reserve)
    {
        Route = TEXT("/raids/listen/reservations");
        Json->SetStringField(TEXT("requestId"), WireGuid(MatchingStartRequestId));
        Json->SetStringField(TEXT("mapId"), MatchingMapId);
    }
    else if (Kind == EMatchingRequestKind::Cancel || Kind == EMatchingRequestKind::ReplaceReservation)
    {
        Route = TEXT("/raids/") + WireGuid(CurrentMatching.RaidId) + TEXT("/entry/cancel");
        Json->SetStringField(TEXT("requestId"), WireGuid(MatchingCancelRequestId));
        Json->SetStringField(TEXT("entryId"), WireGuid(CurrentMatching.EntryId));
    }
    else Route = Kind == EMatchingRequestKind::LegacyStatus || Kind == EMatchingRequestKind::StartLegacyStatus
        ? TEXT("/raids/current-entry") : TEXT("/raids/listen/current-match");
    MatchingRequestKind = Kind;
    MatchingRequest = FHttpModule::Get().CreateRequest();
    MatchingRequest->SetURL(Endpoint(*Route));
    const bool bStatus = Kind == EMatchingRequestKind::Status || Kind == EMatchingRequestKind::LegacyStatus
        || Kind == EMatchingRequestKind::StartStatus || Kind == EMatchingRequestKind::StartLegacyStatus;
    MatchingRequest->SetVerb(bStatus ? TEXT("GET") : TEXT("POST"));
    MatchingRequest->SetTimeout(15.0f);
    MatchingRequest->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + AccessToken);
    if (!bStatus)
    {
        MatchingRequest->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
        FJsonSerializer::Serialize(Json, TJsonWriterFactory<>::Create(&Body));
        MatchingRequest->SetContentAsString(Body);
    }
    MatchingRequest->OnProcessRequestComplete().BindUObject(this, &USubsystem_Network::OnMatchingResponse);
    if (!MatchingRequest->ProcessRequest())
    {
        MatchingRequest.Reset(); MatchingRequestKind = EMatchingRequestKind::None; StopMatchingPolling();
        UpdateMatchingState(MatchingState, TEXT("RequestStartFailed"));
    }
}

void USubsystem_Network::OnMatchingResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully)
{
    if (Request != MatchingRequest) return;
    const EMatchingRequestKind Kind = MatchingRequestKind;
    MatchingRequest.Reset(); MatchingRequestKind = EMatchingRequestKind::None;
    const FString Error = ResponseError(Response, bConnectedSuccessfully);
    if (!Error.IsEmpty())
    {
        const int32 Code = Response.IsValid() ? Response->GetResponseCode() : 0;
        StopMatchingPolling();
        if ((Kind == EMatchingRequestKind::Status || Kind == EMatchingRequestKind::LegacyStatus
            || Kind == EMatchingRequestKind::StartStatus || Kind == EMatchingRequestKind::StartLegacyStatus)
            && Code == 404 && Error == TEXT("EntryNotFound"))
        {
            // A timed-out start may still commit. Keep its key and intent until its POST is resolved.
            if (MatchingStartRequestId.IsValid() && !CurrentMatching.EntryId.IsValid())
            {
                ApplyMatchingState(MatchingState, {}, true, LastMatchingError);
                return;
            }
            if (Kind == EMatchingRequestKind::Status || Kind == EMatchingRequestKind::StartStatus)
            {
                SendMatchingRequest(Kind == EMatchingRequestKind::StartStatus && !bCancelMatchingPending
                    ? EMatchingRequestKind::StartLegacyStatus : EMatchingRequestKind::LegacyStatus); return;
            }
            // Also resolves a replacement cancellation whose successful reply was lost.
            const bool bRestart = Kind == EMatchingRequestKind::StartLegacyStatus && !bCancelMatchingPending;
            const FString Map = MatchingMapId;
            const FGuid Player = BackendLoginInfo.PlayerId;
            ClearMatchingRequests();
            ApplyMatchingState(EMatchingState::Idle, {}, true);
            if (bRestart && bBackendLoggedIn && BackendLoginInfo.PlayerId == Player
                && MatchingState == EMatchingState::Idle && !MatchingRequest.IsValid()) StartMatching(Map);
            return;
        }
        if (Kind == EMatchingRequestKind::Reserve && Error == TEXT("AlreadyMatching"))
        {
            MatchingStartRequestId.Invalidate();
            SendMatchingRequest(bCancelMatchingPending ? EMatchingRequestKind::Status : EMatchingRequestKind::StartStatus); return;
        }
        if (Kind == EMatchingRequestKind::Reserve && Code >= 400 && Code < 500)
        {
            ClearMatchingRequests();
            ApplyMatchingState(EMatchingState::Idle, {}, bHasMatchingStatus, Error);
            return;
        }
        if (Kind == EMatchingRequestKind::Cancel && Code >= 400 && Code < 500)
        {
            bCancelMatchingPending = false;
            if (Code == 404)
            { SendMatchingRequest(EMatchingRequestKind::Status); return; }
            UpdateMatchingState(EMatchingState::Matching, Error); return;
        }
        if (Kind == EMatchingRequestKind::ReplaceReservation && Code >= 400 && Code < 500)
        {
            if (Code == 404)
            { SendMatchingRequest(bCancelMatchingPending ? EMatchingRequestKind::Status : EMatchingRequestKind::StartStatus); return; }
            UpdateMatchingState(MatchingState, Error); return;
        }
        // Timeout/5xx is uncertain. Preserve the keys and cancellation intent for retry.
        UpdateMatchingState(MatchingState, Error); return;
    }
    if (Kind == EMatchingRequestKind::Status || Kind == EMatchingRequestKind::StartStatus)
    {
        ApplyListenMatchingStatus(Response->GetContentAsString(), Kind == EMatchingRequestKind::StartStatus); return;
    }
    FMatchingReservation Reservation;
    if (!ReadReservation(Response->GetContentAsString(), Reservation))
    { StopMatchingPolling(); UpdateMatchingState(MatchingState, TEXT("InvalidMatchingResponse")); return; }
    if (Kind == EMatchingRequestKind::StartLegacyStatus && Reservation.Status == TEXT("Reserved") && !bCancelMatchingPending)
    {
        ReplaceMatchingReservation(MoveTemp(Reservation));
        return;
    }
    const bool bRestart = Kind == EMatchingRequestKind::ReplaceReservation
        && Reservation.Status == TEXT("Cancelled") && !bCancelMatchingPending;
    const FString Map = MatchingMapId;
    const FGuid Player = BackendLoginInfo.PlayerId;
    ApplyMatchingResult(MoveTemp(Reservation));
    if (bRestart && bBackendLoggedIn && BackendLoginInfo.PlayerId == Player
        && MatchingState == EMatchingState::Idle && CurrentMatching.Status == TEXT("Cancelled") && !MatchingRequest.IsValid())
    { StartMatching(Map); return; }
    if (Kind == EMatchingRequestKind::Reserve && MatchingState == EMatchingState::Matching
        && !bCancelMatchingPending && !MatchingRequest.IsValid())
        SendMatchingRequest(EMatchingRequestKind::Status);
}

void USubsystem_Network::ReplaceMatchingReservation(FMatchingReservation Reservation)
{
    if (Reservation.MapId != MatchingMapId)
    {
        ApplyMatchingState(EMatchingState::Matching, MoveTemp(Reservation), true, TEXT("AlreadyMatching"));
        return;
    }
    const FGuid EntryId = Reservation.EntryId;
    if (!MatchingCancelRequestId.IsValid()) MatchingCancelRequestId = FGuid::NewGuid();
    ApplyMatchingState(EMatchingState::Requesting, MoveTemp(Reservation), true);
    if (bBackendLoggedIn && CurrentMatching.EntryId == EntryId && !MatchingRequest.IsValid() && !bCancelMatchingPending)
        SendMatchingRequest(EMatchingRequestKind::ReplaceReservation);
}

bool USubsystem_Network::ApplyListenMatchingStatus(const FString& Body, bool bForExplicitStart)
{
    FMatchingReservation Reservation; FMatchingGameEntry Entry; bool bReady = false;
    if (!ReadListenMatch(Body, BackendLoginInfo.PlayerId, Reservation, Entry, bReady))
    { StopMatchingPolling(); UpdateMatchingState(MatchingState, TEXT("InvalidMatchingResponse")); return false; }
    // A reservation recovered from an earlier login or a completed round is not
    // participation in this Ready click. Release it before reserving a new seat.
    if (bForExplicitStart && !MatchingStartRequestId.IsValid() && !bCancelMatchingPending)
    {
        ReplaceMatchingReservation(MoveTemp(Reservation));
        return true;
    }
    ApplyMatchingResult(MoveTemp(Reservation), bReady ? &Entry : nullptr);
    return true;
}

void USubsystem_Network::ApplyMatchingResult(FMatchingReservation Reservation, const FMatchingGameEntry* Entry)
{
    if (Reservation.Status == TEXT("Cancelled"))
    {
        ClearMatchingRequests();
        ApplyMatchingState(EMatchingState::Idle, MoveTemp(Reservation), true);
    }
    else if (bCancelMatchingPending)
    {
        ApplyMatchingState(EMatchingState::Canceling, MoveTemp(Reservation), true);
        if (bCancelMatchingPending && !MatchingRequest.IsValid()) CancelMatching();
    }
    else if (Entry)
    {
        StopMatchingPolling();
        // Publish the full cache before either delegate, so BP can inspect it synchronously.
        const FMatchingGameEntry Ready = *Entry;
        CurrentGameEntry = Ready;
        ApplyMatchingState(EMatchingState::Matched, MoveTemp(Reservation), true);
        // A state-change listener can request cancellation or reset/login synchronously.
        if (MatchingState != EMatchingState::Matched || bCancelMatchingPending || !MatchingStartRequestId.IsValid()
            || CurrentGameEntry.MatchId != Ready.MatchId || NotifiedMatchIds.Contains(Ready.MatchId)
            || !OnMatchingReady.IsBound()) return;
        NotifiedMatchIds.Add(Ready.MatchId);
        OnMatchingReady.Broadcast(Ready);
    }
    else
    {
        ApplyMatchingState(EMatchingState::Matching, MoveTemp(Reservation), true);
        if (MatchingState == EMatchingState::Matching && MatchingStartRequestId.IsValid()) StartMatchingPolling();
    }
}

void USubsystem_Network::StartMatchingPolling()
{
    if (UWorld* World = GetWorld())
        World->GetTimerManager().SetTimer(MatchingPollTimer, this, &USubsystem_Network::RefreshMatchingStatus, 2.0f, true);
}
void USubsystem_Network::StopMatchingPolling()
{
    if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(MatchingPollTimer);
    MatchingPollTimer.Invalidate();
}
void USubsystem_Network::ClearMatchingRequests()
{
    StopMatchingPolling();
    if (MatchingRequest.IsValid())
    { MatchingRequest->OnProcessRequestComplete().Unbind(); MatchingRequest->CancelRequest(); MatchingRequest.Reset(); }
    MatchingRequestKind = EMatchingRequestKind::None;
    MatchingStartRequestId.Invalidate(); MatchingCancelRequestId.Invalidate();
    MatchingMapId.Reset(); bCancelMatchingPending = false;
}

void USubsystem_Network::ResetMatchingClient(bool bNotify)
{
    ClearMatchingRequests();
    NotifiedMatchIds.Reset();
    ApplyMatchingState(EMatchingState::Idle, {}, false, {}, bNotify);
}

bool USubsystem_Network::IsMatchingRequestInFlight() const
{
    return MatchingRequest.IsValid();
}

bool USubsystem_Network::GetMatchingGameEntry(FMatchingGameEntry& Entry) const
{
    const bool bReady = MatchingState == EMatchingState::Matched && !bCancelMatchingPending && CurrentGameEntry.MatchId.IsValid();
    Entry = bReady ? CurrentGameEntry : FMatchingGameEntry{};
    return bReady;
}
