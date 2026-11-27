#include "Subsystem/Subsystem_Network.h"
#include "Components/ItemManagerComponent.h"
#include "Data/JsonHelper.h"
#include "Dom/JsonObject.h"
#include "JsonObjectConverter.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
bool ParseObject(const FString& Body, TSharedPtr<FJsonObject>& Object)
{
    return FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Body), Object) && Object.IsValid();
}
}

FString USubsystem_Network::Endpoint(const TCHAR* Route) const
{
    FString Root = BaseUrl;
    Root.RemoveFromEnd(TEXT("/"));
    return Root + Route;
}

bool USubsystem_Network::UsesBackendApi() const
{
    FString Root = BaseUrl;
    Root.RemoveFromEnd(TEXT("/"));
    return Root.EndsWith(TEXT("/api"));
}

void USubsystem_Network::TryLogin(FNetLoginRequest res)
{
    if (bIsRequestInFlight) { FailLogin(TEXT("RequestAlreadyInFlight")); return; }
    AccessToken.Reset();
    InventoryVersion = 0;
    LastLoginResult = FPlayerData{};
    LastError.Reset();
    ResetMatchingClient();
    if (res.UserID.TrimStartAndEnd().IsEmpty() || res.UserPW.IsEmpty())
    {
        FailLogin(TEXT("MissingCredentials"));
        return;
    }
    PendingRequest = FHttpModule::Get().CreateRequest();
    PendingRequest->SetURL(Endpoint(UsesBackendApi() ? TEXT("/auth/login") : TEXT("/login")));
    PendingRequest->SetVerb(TEXT("POST"));
    PendingRequest->SetTimeout(15.0f);
    PendingRequest->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
    if (UsesBackendApi())
    {
        const TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
        Json->SetStringField(TEXT("userId"), res.UserID);
        Json->SetStringField(TEXT("password"), res.UserPW);
        FString Body;
        FJsonSerializer::Serialize(Json, TJsonWriterFactory<>::Create(&Body));
        PendingRequest->SetContentAsString(Body);
    }
    else PendingRequest->SetContentAsString(UJsonHelper::MakeJsonFromLoginRequest(res));
    PendingRequest->OnProcessRequestComplete().BindUObject(this, &USubsystem_Network::OnTryLoginResponse);
    bIsRequestInFlight = true;
    if (!PendingRequest->ProcessRequest())
    {
        bIsRequestInFlight = false;
        PendingRequest.Reset();
        FailLogin(TEXT("RequestStartFailed"));
    }
}

void USubsystem_Network::OnTryLoginResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully)
{
    if (Request != PendingRequest) return;
    PendingRequest.Reset();
    bIsRequestInFlight = false;
    const FString Error = ResponseError(Response, bConnectedSuccessfully);
    if (!Error.IsEmpty()) { FailLogin(Error); return; }
    if (UsesBackendApi())
    {
        TSharedPtr<FJsonObject> Json;
        FString UserID, Token;
        if (!ParseObject(Response->GetContentAsString(), Json)
            || !Json->TryGetStringField(TEXT("token"), Token) || Token.IsEmpty()
            || !Json->TryGetStringField(TEXT("userId"), UserID) || UserID.IsEmpty())
        { FailLogin(TEXT("InvalidLoginResponse")); return; }
        AccessToken = MoveTemp(Token);
        LastLoginResult.UserID = MoveTemp(UserID);
        PendingRequest = FHttpModule::Get().CreateRequest();
        PendingRequest->SetURL(Endpoint(TEXT("/inventory")));
        PendingRequest->SetVerb(TEXT("GET"));
        PendingRequest->SetTimeout(15.0f);
        PendingRequest->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + AccessToken);
        PendingRequest->OnProcessRequestComplete().BindUObject(this, &USubsystem_Network::OnV1InventoryResponse);
        bIsRequestInFlight = true;
        if (!PendingRequest->ProcessRequest())
        {
            bIsRequestInFlight = false;
            PendingRequest.Reset(); AccessToken.Reset();
            FailLogin(TEXT("RequestStartFailed"));
        }
        return;
    }
    CompleteLoginFromJson(Response->GetContentAsString(), true);
}

void USubsystem_Network::OnV1InventoryResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully)
{
    if (Request != PendingRequest) return;
    PendingRequest.Reset();
    bIsRequestInFlight = false;
    const FString Error = ResponseError(Response, bConnectedSuccessfully);
    if (!Error.IsEmpty()) { AccessToken.Reset(); FailLogin(Error); return; }
    TSharedPtr<FJsonObject> Json;
    FPlayerData Result;
    int64 Revision = 0;
    if (!ParseObject(Response->GetContentAsString(), Json)
        || !UJsonHelper::MakePlayerDataFromInventoryV1(Json, LastLoginResult.UserID, Result, Revision))
    { AccessToken.Reset(); FailLogin(TEXT("InvalidInventoryResponse")); return; }
    InventoryVersion = Revision;
    LastLoginResult = MoveTemp(Result);
    LastError.Reset();
    UE_LOG(LogTemp, Display, TEXT("Inventory v1 login completed: revision=%lld, containers=%d"), InventoryVersion, LastLoginResult.StashContainers.Num());
    OnTryLoginCompleted.Broadcast(true, LastLoginResult);
    RefreshMatchingStatus();
}

void USubsystem_Network::LoadMockLoginResult()
{
    if (bIsRequestInFlight) { FailLogin(TEXT("RequestAlreadyInFlight")); return; }
    AccessToken.Reset();
    InventoryVersion = 0;
    LastLoginResult = FPlayerData{};
    ResetMatchingClient();
    FString Body;
    const FString Path = FPaths::Combine(FPaths::ProjectDir(), TEXT("Fixtures"), TEXT("LoginResponse.json"));
    if (!FFileHelper::LoadFileToString(Body, *Path)) { FailLogin(TEXT("MockFileNotFound")); return; }
    CompleteLoginFromJson(Body);
}

void USubsystem_Network::CompleteLoginFromJson(const FString& Body, bool bRequireSession)
{
    TSharedPtr<FJsonObject> Object;
    FPlayerData Result;
    FString Token;
    int64 Version = 0;
    if (!ParseObject(Body, Object) || !UJsonHelper::MakeLoginResultFromJson(Object, Result)
        || (bRequireSession && (!Object->TryGetStringField(TEXT("AccessToken"), Token) || Token.IsEmpty()
            || !Object->TryGetNumberField(TEXT("InventoryVersion"), Version) || Version <= 0)))
    {
        FailLogin(TEXT("InvalidLoginResponse"));
        return;
    }
    AccessToken = MoveTemp(Token);
    InventoryVersion = Version;
    LastLoginResult = MoveTemp(Result);
    LastError.Reset();
    OnTryLoginCompleted.Broadcast(true, LastLoginResult);
}

void USubsystem_Network::SaveInventory(UItemManagerComponent* ItemManager)
{
    BeginInventoryRequest(ItemManager, false);
}

void USubsystem_Network::LogoutAndSave(UItemManagerComponent* ItemManager)
{
    BeginInventoryRequest(ItemManager, true);
}

void USubsystem_Network::BeginInventoryRequest(UItemManagerComponent* ItemManager, bool bLogout)
{
    if (bIsRequestInFlight) { FailSave(TEXT("RequestAlreadyInFlight"), bLogout); return; }
    if (AccessToken.IsEmpty() || InventoryVersion <= 0) { FailSave(TEXT("NotLoggedInToServer"), bLogout); return; }
    if (UsesBackendApi())
    {
        if (MatchingState != EMatchingState::Idle || MatchingRequest.IsValid())
        { FailSave(TEXT("CancelMatchingBeforeLogout"), bLogout); return; }
        if (!bLogout) { FailSave(TEXT("ServerCommandsRequired")); return; }
        bLogoutRequest = true;
        PendingRequest = FHttpModule::Get().CreateRequest();
        PendingRequest->SetURL(Endpoint(TEXT("/auth/logout")));
        PendingRequest->SetVerb(TEXT("POST"));
        PendingRequest->SetTimeout(15.0f);
        PendingRequest->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + AccessToken);
        PendingRequest->OnProcessRequestComplete().BindUObject(this, &USubsystem_Network::OnSaveInventoryResponse);
        bIsRequestInFlight = true;
        if (!PendingRequest->ProcessRequest())
        {
            bIsRequestInFlight = false; bLogoutRequest = false; PendingRequest.Reset();
            FailSave(TEXT("RequestStartFailed"), true);
        }
        return;
    }
    if (!IsValid(ItemManager)) { FailSave(TEXT("InvalidItemManager"), bLogout); return; }
    FPlayerData Snapshot = LastLoginResult;
    if (!ItemManager->Func_WriteInventoryToPlayerData(Snapshot)) { FailSave(TEXT("SnapshotFailed"), bLogout); return; }
    const TSharedPtr<FJsonObject> Data = FJsonObjectConverter::UStructToJsonObject(Snapshot);
    if (!Data.IsValid()) { FailSave(TEXT("SnapshotSerializationFailed"), bLogout); return; }
    const TSharedRef<FJsonObject> BodyObject = MakeShared<FJsonObject>();
    BodyObject->SetNumberField(TEXT("InventoryVersion"), InventoryVersion);
    BodyObject->SetObjectField(TEXT("PlayerData"), Data);
    FString Body;
    if (!FJsonSerializer::Serialize(BodyObject, TJsonWriterFactory<>::Create(&Body)))
    {
        FailSave(TEXT("SnapshotSerializationFailed"), bLogout);
        return;
    }
    PendingSaveData = MoveTemp(Snapshot);
    bLogoutRequest = bLogout;
    LastError.Reset();
    PendingRequest = FHttpModule::Get().CreateRequest();
    PendingRequest->SetURL(Endpoint(bLogout ? TEXT("/logout") : TEXT("/inventory")));
    PendingRequest->SetVerb(bLogout ? TEXT("POST") : TEXT("PUT"));
    PendingRequest->SetTimeout(15.0f);
    PendingRequest->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
    PendingRequest->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + AccessToken);
    PendingRequest->SetContentAsString(Body);
    PendingRequest->OnProcessRequestComplete().BindUObject(this, &USubsystem_Network::OnSaveInventoryResponse);
    bIsRequestInFlight = true;
    if (!PendingRequest->ProcessRequest())
    {
        bIsRequestInFlight = false;
        PendingRequest.Reset();
        PendingSaveData = FPlayerData{};
        bLogoutRequest = false;
        FailSave(TEXT("RequestStartFailed"), bLogout);
    }
}

void USubsystem_Network::OnSaveInventoryResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully)
{
    if (Request != PendingRequest) return;
    PendingRequest.Reset();
    bIsRequestInFlight = false;
    const bool bLogout = bLogoutRequest;
    bLogoutRequest = false;
    const FString Error = ResponseError(Response, bConnectedSuccessfully);
    if (!Error.IsEmpty())
    {
        PendingSaveData = FPlayerData{};
        FailSave(Error, bLogout);
        return;
    }
    if (UsesBackendApi() && bLogout)
    {
        AccessToken.Reset(); InventoryVersion = 0; LastLoginResult = FPlayerData{};
        LastError.Reset();
        ResetMatchingClient();
        OnLogoutCompleted.Broadcast(true, FString());
        return;
    }
    TSharedPtr<FJsonObject> Object;
    int64 Version = 0;
    if (!ParseObject(Response->GetContentAsString(), Object)
        || !Object->TryGetNumberField(TEXT("InventoryVersion"), Version) || Version != InventoryVersion + 1)
    {
        PendingSaveData = FPlayerData{};
        FailSave(TEXT("InvalidSaveResponse"), bLogout);
        return;
    }
    InventoryVersion = Version;
    LastLoginResult = MoveTemp(PendingSaveData);
    PendingSaveData = FPlayerData{};
    LastError.Reset();
    if (bLogout)
    {
        AccessToken.Reset();
        InventoryVersion = 0;
        LastLoginResult = FPlayerData{};
        OnLogoutCompleted.Broadcast(true, FString());
    }
    else OnSaveInventoryCompleted.Broadcast(true, FString());
}

FString USubsystem_Network::ResponseError(FHttpResponsePtr Response, bool bConnectedSuccessfully)
{
    if (!bConnectedSuccessfully || !Response.IsValid()) return TEXT("ConnectionFailed");
    if (EHttpResponseCodes::IsOk(Response->GetResponseCode())) return FString();
    TSharedPtr<FJsonObject> Object;
    FString Error;
    if (ParseObject(Response->GetContentAsString(), Object) && (Object->TryGetStringField(TEXT("errorCode"), Error)
        || Object->TryGetStringField(TEXT("Error"), Error) || Object->TryGetStringField(TEXT("error"), Error))) return Error;
    return FString::Printf(TEXT("HTTP_%d"), Response->GetResponseCode());
}

void USubsystem_Network::FailLogin(const FString& Error)
{
    LastError = Error;
    UE_LOG(LogTemp, Warning, TEXT("Inventory login failed: %s"), *Error);
    OnTryLoginCompleted.Broadcast(false, FPlayerData{});
}

void USubsystem_Network::FailSave(const FString& Error, bool bLogout)
{
    LastError = Error;
    UE_LOG(LogTemp, Warning, TEXT("Inventory save failed: %s"), *Error);
    if (bLogout) OnLogoutCompleted.Broadcast(false, Error);
    else OnSaveInventoryCompleted.Broadcast(false, Error);
}

void USubsystem_Network::Deinitialize()
{
    ResetMatchingClient(false);
    if (PendingRequest.IsValid())
    {
        PendingRequest->OnProcessRequestComplete().Unbind();
        PendingRequest->CancelRequest();
        PendingRequest.Reset();
    }
    bIsRequestInFlight = false;
    bLogoutRequest = false;
    AccessToken.Reset();
    InventoryVersion = 0;
    PendingSaveData = FPlayerData{};
    Super::Deinitialize();
}
