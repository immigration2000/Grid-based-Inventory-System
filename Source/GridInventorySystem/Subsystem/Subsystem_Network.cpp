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

void USubsystem_Network::TryLogin(FNetLoginRequest res)
{
    if (bIsRequestInFlight) { FailLogin(TEXT("RequestAlreadyInFlight")); return; }
    AccessToken.Reset();
    InventoryVersion = 0;
    LastLoginResult = FPlayerData{};
    LastError.Reset();
    if (res.UserID.TrimStartAndEnd().IsEmpty() || res.UserPW.IsEmpty())
    {
        FailLogin(TEXT("MissingCredentials"));
        return;
    }
    PendingRequest = FHttpModule::Get().CreateRequest();
    PendingRequest->SetURL(Endpoint(TEXT("/login")));
    PendingRequest->SetVerb(TEXT("POST"));
    PendingRequest->SetTimeout(15.0f);
    PendingRequest->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
    PendingRequest->SetContentAsString(UJsonHelper::MakeJsonFromLoginRequest(res));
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
    CompleteLoginFromJson(Response->GetContentAsString(), true);
}

void USubsystem_Network::LoadMockLoginResult()
{
    if (bIsRequestInFlight) { FailLogin(TEXT("RequestAlreadyInFlight")); return; }
    AccessToken.Reset();
    InventoryVersion = 0;
    LastLoginResult = FPlayerData{};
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
    if (ParseObject(Response->GetContentAsString(), Object) && (Object->TryGetStringField(TEXT("Error"), Error) || Object->TryGetStringField(TEXT("error"), Error))) return Error;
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
