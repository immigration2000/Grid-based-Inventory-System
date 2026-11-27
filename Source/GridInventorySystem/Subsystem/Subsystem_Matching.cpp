#include "Subsystem/Subsystem_Network.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "TimerManager.h"

namespace
{
FString WireGuid(const FGuid& Id) { return Id.ToString(EGuidFormats::DigitsWithHyphens).ToLower(); }
bool ReadReservation(const FString& Body, FMatchingReservation& Result)
{
    TSharedPtr<FJsonObject> Json;
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Body), Json) || !Json.IsValid()) return false;
    FString Raid, Entry, Created;
    return Json->TryGetStringField(TEXT("raidId"), Raid) && FGuid::Parse(Raid, Result.RaidId) && Result.RaidId.IsValid()
        && Json->TryGetStringField(TEXT("entryId"), Entry) && FGuid::Parse(Entry, Result.EntryId) && Result.EntryId.IsValid()
        && Json->TryGetStringField(TEXT("mapId"), Result.MapId) && !Result.MapId.IsEmpty()
        && Json->TryGetStringField(TEXT("status"), Result.Status)
        && (Result.Status == TEXT("Reserved") || Result.Status == TEXT("Cancelled"))
        && Json->TryGetStringField(TEXT("createdAt"), Created) && FDateTime::ParseIso8601(*Created, Result.CreatedAt);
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
    LastMatchingError = Error;
    if (bChanged && bNotify) OnMatchingStateChanged.Broadcast(State, Reservation, Error);
}

void USubsystem_Network::StartMatching(const FString& MapId)
{
    if (!UsesBackendApi()) { UpdateMatchingState(MatchingState, TEXT("MatchingRequiresBackendApi")); return; }
    if (AccessToken.IsEmpty() || InventoryVersion <= 0) { UpdateMatchingState(MatchingState, TEXT("NotLoggedInToServer")); return; }
    if (bIsRequestInFlight || MatchingRequest.IsValid()) { UpdateMatchingState(MatchingState, TEXT("RequestAlreadyInFlight")); return; }
    const FString RequestedMap = MapId.IsEmpty() ? TEXT("beacon") : MapId;
    if (CurrentMatching.Status == TEXT("Reserved"))
    {
        if (CurrentMatching.MapId != RequestedMap) UpdateMatchingState(MatchingState, TEXT("AlreadyMatching"));
        else RefreshMatchingStatus();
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
        Route = TEXT("/raids/reservations");
        Json->SetStringField(TEXT("requestId"), WireGuid(MatchingStartRequestId));
        Json->SetStringField(TEXT("mapId"), MatchingMapId);
    }
    else if (Kind == EMatchingRequestKind::Cancel)
    {
        Route = TEXT("/raids/") + WireGuid(CurrentMatching.RaidId) + TEXT("/entry/cancel");
        Json->SetStringField(TEXT("requestId"), WireGuid(MatchingCancelRequestId));
        Json->SetStringField(TEXT("entryId"), WireGuid(CurrentMatching.EntryId));
    }
    else Route = TEXT("/raids/current-entry");
    MatchingRequestKind = Kind;
    MatchingRequest = FHttpModule::Get().CreateRequest();
    MatchingRequest->SetURL(Endpoint(*Route));
    MatchingRequest->SetVerb(Kind == EMatchingRequestKind::Status ? TEXT("GET") : TEXT("POST"));
    MatchingRequest->SetTimeout(15.0f);
    MatchingRequest->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + AccessToken);
    if (Kind != EMatchingRequestKind::Status)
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
        if (Kind == EMatchingRequestKind::Status && Code == 404 && Error == TEXT("EntryNotFound"))
        {
            // A timed-out start may still commit. Keep its key and intent until its POST is resolved.
            if (MatchingStartRequestId.IsValid() && !CurrentMatching.EntryId.IsValid())
            {
                ApplyMatchingState(MatchingState, {}, true, LastMatchingError);
                return;
            }
            ClearMatchingRequests();
            ApplyMatchingState(EMatchingState::Idle, {}, true);
            return;
        }
        if (Kind == EMatchingRequestKind::Reserve && Error == TEXT("AlreadyMatching"))
        {
            MatchingStartRequestId.Invalidate();
            SendMatchingRequest(EMatchingRequestKind::Status); return;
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
        // Timeout/5xx is uncertain. Preserve the keys and cancellation intent for retry.
        UpdateMatchingState(MatchingState, Error); return;
    }
    FMatchingReservation Reservation;
    if (!ReadReservation(Response->GetContentAsString(), Reservation))
    { StopMatchingPolling(); UpdateMatchingState(MatchingState, TEXT("InvalidMatchingResponse")); return; }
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
    else
    {
        ApplyMatchingState(EMatchingState::Matching, MoveTemp(Reservation), true);
        if (MatchingState == EMatchingState::Matching) StartMatchingPolling();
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
    ApplyMatchingState(EMatchingState::Idle, {}, false, {}, bNotify);
}

bool USubsystem_Network::IsMatchingRequestInFlight() const
{
    return MatchingRequest.IsValid();
}
