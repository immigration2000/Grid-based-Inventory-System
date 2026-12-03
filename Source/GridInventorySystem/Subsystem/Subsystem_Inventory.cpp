#include "Subsystem/Subsystem_Network.h"
#include "Components/ItemManagerComponent.h"
#include "Data/BackendInventoryJson.h"

void USubsystem_Network::BeginBackendSnapshot(bool bForLogin)
{
    if (bIsRequestInFlight || AccessToken.IsEmpty())
    { const FString Error = bIsRequestInFlight ? TEXT("RequestAlreadyInFlight") : TEXT("NotLoggedInToServer"); if (bForLogin) FailLogin(Error); else OnBackendInventoryLoaded.Broadcast(false, Error); return; }
    bBackendSnapshotForLogin = bForLogin;
    PendingRequest = FHttpModule::Get().CreateRequest(); PendingRequest->SetURL(Endpoint(TEXT("/inventory")));
    PendingRequest->SetVerb(TEXT("GET")); PendingRequest->SetTimeout(15.0f);
    PendingRequest->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + AccessToken);
    PendingRequest->OnProcessRequestComplete().BindUObject(this, &USubsystem_Network::OnBackendInventoryResponse);
    bIsRequestInFlight = true;
    if (!PendingRequest->ProcessRequest())
    { PendingRequest.Reset(); bIsRequestInFlight = false; if (bForLogin) FailLogin(TEXT("RequestStartFailed")); else OnBackendInventoryLoaded.Broadcast(false, TEXT("RequestStartFailed")); }
}

void USubsystem_Network::RefreshBackendInventory()
{
    if (bHasPendingBackendOperation) { LastError = TEXT("ResolvePendingOperationFirst"); OnBackendInventoryLoaded.Broadcast(false, LastError); return; }
    BeginBackendSnapshot(false);
}

void USubsystem_Network::OnBackendInventoryResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnected)
{
    if (Request != PendingRequest) return;
    const bool bLogin = bBackendSnapshotForLogin;
    PendingRequest.Reset();
    FString Error = ResponseError(Response, bConnected);
    FBackendInventorySnapshot State; FName Reason;
    const bool bSuccess = Error.IsEmpty() && BackendInventoryJson::ReadSnapshot(Response->GetContentAsString(), State, Error)
        && GetBackendItemManager()->Func_LoadBackendSnapshot(State, Reason);
    bIsRequestInFlight = false;
    if (!bSuccess)
    {
        if (Error.IsEmpty()) Error = Reason.ToString();
        LastError = Error;
        if (bLogin) FailLogin(Error);
        else { if (Response.IsValid() && Response->GetResponseCode() == 401) bBackendLoggedIn = false; OnBackendInventoryLoaded.Broadcast(false, Error); }
        return;
    }
    InventoryVersion = FCString::Atoi64(*State.Revision); bBackendLoggedIn = true; LastError.Reset();
    // The inventory is owned by ItemManager. Network never caches a second Snapshot copy.
    if (bLogin) { RefreshMatchingStatus(); OnBackendLoginCompleted.Broadcast(true, FString()); }
    OnBackendInventoryLoaded.Broadcast(true, FString());
}

void USubsystem_Network::OnBackendSnapshotRequired(FName)
{
    if (!bIsRequestInFlight && !bHasPendingBackendOperation && bBackendLoggedIn) BeginBackendSnapshot(false);
}

FGuid USubsystem_Network::RequestBackendInventoryOperation(EBackendInventoryOperation Operation, FGuid ItemId,
    const FBackendInventoryLocation& Destination, FGuid TargetItemId, int32 Quantity)
{
    if (bIsRequestInFlight || bHasPendingBackendOperation || !bBackendLoggedIn || AccessToken.IsEmpty()
        || !GetBackendItemManager()->Func_HasBackendSnapshot() || GetBackendItemManager()->Func_IsBackendSnapshotRequired())
    {
        LastError = bHasPendingBackendOperation ? TEXT("ResolvePendingOperationFirst")
            : bIsRequestInFlight ? TEXT("RequestAlreadyInFlight") : TEXT("BackendInventoryNotReady");
        OnBackendOperationCompleted.Broadcast(FGuid{}, false, FBackendInventoryOperationResult{}, LastError); return FGuid{};
    }
    FBackendInventoryItem Item;
    if (!GetBackendItemManager()->Func_GetBackendItem(ItemId, Item))
    { LastError = TEXT("ItemNotFound"); OnBackendOperationCompleted.Broadcast(FGuid{}, false, FBackendInventoryOperationResult{}, LastError); return FGuid{}; }
    const auto State = GetBackendItemManager()->Func_GetBackendSnapshot();
    FBackendInventoryCommand Command;
    Command.RequestId = FGuid::NewGuid(); Command.ItemId = ItemId; Command.Operation = Operation;
    Command.Source = Item.Location; Command.Destination = Destination; Command.TargetItemId = TargetItemId;
    Command.bHasQuantity = Quantity != 0; Command.Quantity = Quantity; Command.DefinitionVersion = State.DefinitionVersion;
    FBackendScopeRevision Revision; Revision.ScopeId = State.InventoryScope; Revision.Revision = State.Revision; Command.ExpectedRevisions.Add(Revision);
    FString Body, Error;
    if (!BackendInventoryJson::WriteCommand(Command, Body, Error))
    { LastError = Error; OnBackendOperationCompleted.Broadcast(Command.RequestId, false, FBackendInventoryOperationResult{}, Error); return FGuid{}; }
    PendingBackendCommand = Command; PendingBackendBody = MoveTemp(Body); bHasPendingBackendOperation = true; LastError.Reset();
    LastBackendOperationResult = FBackendInventoryOperationResult{};
    SendBackendOperation(false);
    return Command.RequestId;
}

FGuid USubsystem_Network::RequestBackendItemMove(FGuid ItemId, const FBackendInventoryLocation& Destination)
{
    FBackendInventoryItem Item;
    EBackendInventoryOperation Operation = EBackendInventoryOperation::Move;
    if (GetBackendItemManager()->Func_GetBackendItem(ItemId, Item))
    {
        if (Destination.Type == EBackendInventoryLocationType::EquipmentSlot) Operation = EBackendInventoryOperation::Equip;
        else if (Item.Location.Type == EBackendInventoryLocationType::EquipmentSlot) Operation = EBackendInventoryOperation::Unequip;
        else if (Item.Location.ContainerId == Destination.ContainerId && Item.Location.GridIndex == Destination.GridIndex
            && Item.Location.CellPosition == Destination.CellPosition && Item.Location.bRotated != Destination.bRotated) Operation = EBackendInventoryOperation::Rotate;
    }
    return RequestBackendInventoryOperation(Operation, ItemId, Destination, FGuid{}, 0);
}

void USubsystem_Network::RetryPendingBackendOperation()
{
    if (!bHasPendingBackendOperation || bIsRequestInFlight || !bBackendLoggedIn || AccessToken.IsEmpty())
    { LastError = TEXT("PendingOperationNotReady"); return; }
    SendBackendOperation(true);
}
FGuid USubsystem_Network::GetPendingBackendRequestId() const
{ return bHasPendingBackendOperation ? PendingBackendCommand.RequestId : FGuid{}; }
void USubsystem_Network::ClearPendingBackendOperation()
{ bHasPendingBackendOperation = false; PendingBackendCommand = FBackendInventoryCommand{}; PendingBackendBody.Reset(); }

void USubsystem_Network::SendBackendOperation(bool bLookup)
{
    bBackendOperationLookup = bLookup;
    PendingRequest = FHttpModule::Get().CreateRequest();
    const FString Route = bLookup ? TEXT("/inventory/operations/") + PendingBackendCommand.RequestId.ToString(EGuidFormats::DigitsWithHyphens).ToLower() : TEXT("/inventory/operations");
    PendingRequest->SetURL(Endpoint(*Route)); PendingRequest->SetVerb(bLookup ? TEXT("GET") : TEXT("POST")); PendingRequest->SetTimeout(15.0f);
    PendingRequest->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + AccessToken);
    if (!bLookup) { PendingRequest->SetHeader(TEXT("Content-Type"), TEXT("application/json")); PendingRequest->SetContentAsString(PendingBackendBody); }
    PendingRequest->OnProcessRequestComplete().BindUObject(this, &USubsystem_Network::OnBackendOperationResponse);
    bIsRequestInFlight = true;
    if (!PendingRequest->ProcessRequest())
    { PendingRequest.Reset(); bIsRequestInFlight = false; BackendOperationUncertain(TEXT("RequestStartFailed")); }
}
void USubsystem_Network::BackendOperationUncertain(const FString& Error)
{
    LastError = Error;
    FBackendInventoryOperationResult Pending; Pending.RequestId = PendingBackendCommand.RequestId;
    Pending.Status = TEXT("Pending"); Pending.bRetryable = true;
    LastBackendOperationResult = Pending;
    OnBackendOperationCompleted.Broadcast(Pending.RequestId, false, Pending, Error);
}
void USubsystem_Network::OnBackendOperationResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnected)
{
    if (Request != PendingRequest) return;
    const bool bLookup = bBackendOperationLookup;
    PendingRequest.Reset(); bIsRequestInFlight = false;
    const int32 Code = Response.IsValid() ? Response->GetResponseCode() : 0;
    if (!bConnected || !Response.IsValid() || Code <= 0 || Code >= 500 || Code == 429 || Code == 408 || Code == 401)
    { if (Code == 401) bBackendLoggedIn = false; BackendOperationUncertain(ResponseError(Response, bConnected)); return; }
    const FString HttpError = ResponseError(Response, true);
    if (bLookup && Code == 404 && HttpError == TEXT("RequestNotRecorded")) { SendBackendOperation(false); return; }
    FBackendInventoryOperationResult Result; FString Error;
    if (!BackendInventoryJson::ReadResult(Response->GetContentAsString(), Result, Error))
    {
        // A malformed success response may still have committed; keep the original request for lookup.
        if (EHttpResponseCodes::IsOk(Code) || bLookup) { BackendOperationUncertain(Error); return; }
        const FGuid Id = PendingBackendCommand.RequestId; ClearPendingBackendOperation(); LastError = HttpError;
        OnBackendOperationCompleted.Broadcast(Id, false, Result, HttpError);
        if (Code == 409) RefreshBackendInventory(); return;
    }
    if (Result.RequestId != PendingBackendCommand.RequestId
        || (Result.Status == TEXT("Applied") && !EHttpResponseCodes::IsOk(Code)))
    { BackendOperationUncertain(TEXT("OperationResponseMismatch")); return; }
    // The result is now definitive. Clear pending intent before state events can execute BP.
    ClearPendingBackendOperation();
    LastBackendOperationResult = Result;
    if (Result.Status == TEXT("Applied"))
    {
        FName Reason;
        const auto Applied = GetBackendItemManager()->Func_ApplyBackendDelta(Result.Delta, Reason);
        const bool bSynchronized = Applied == EBackendInventoryDeltaApplyResult::Applied || Applied == EBackendInventoryDeltaApplyResult::AlreadyApplied;
        InventoryVersion = FCString::Atoi64(*GetBackendItemManager()->Func_GetBackendSnapshot().Revision);
        LastError = bSynchronized ? FString() : TEXT("InventoryResyncRequired");
        OnBackendOperationCompleted.Broadcast(Result.RequestId, true, Result, LastError);
        if (!bSynchronized && !bIsRequestInFlight) RefreshBackendInventory();
    }
    else
    {
        LastError = Result.ErrorCode;
        OnBackendOperationCompleted.Broadcast(Result.RequestId, false, Result, LastError);
        if ((Result.ErrorCode == TEXT("RevisionMismatch") || Result.ErrorCode == TEXT("DefinitionMismatch")) && !bIsRequestInFlight) RefreshBackendInventory();
    }
}
