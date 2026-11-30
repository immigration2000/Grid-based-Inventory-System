#include "Subsystem/Subsystem_Server.h"
#include "Data/JsonHelper.h"

#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

// Login.

bool USubsystem_Server::LoginRequest(const FString& UserID, const FString& UserPW)
{
    if (bIsRequestInFlight) { LastError = TEXT("RequestAlreadyInFlight"); return false; }
    if (IsLoggedIn()) { LastError = TEXT("AlreadyLoggedIn"); return false; }
    if (UserID.TrimStartAndEnd().IsEmpty() || UserPW.IsEmpty())
    { LastError = TEXT("MissingCredentials"); return false; }

    // Use the JSON serializer so quotes, backslashes and Unicode remain valid JSON.
    const TSharedRef<FJsonObject> BodyObject = MakeShared<FJsonObject>();
    BodyObject->SetStringField(TEXT("userId"), UserID);
    BodyObject->SetStringField(TEXT("password"), UserPW);
    FString Body;
    if (!FJsonSerializer::Serialize(BodyObject, TJsonWriterFactory<>::Create(&Body)))
    { LastError = TEXT("SerializationFailed"); return false; }

    ClearSession();
    return ProcessRequest(TEXT("/auth/login"), TEXT("POST"), Body, &USubsystem_Server::OnLoginResponse);
}

void USubsystem_Server::OnLoginResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully)
{
    if (Request != PendingRequest) return;
    PendingRequest.Reset();
    bIsRequestInFlight = false;
    LastError = ResponseError(Response, bConnectedSuccessfully);
    if (LastError.IsEmpty())
    {
        TSharedPtr<FJsonObject> Json;
        FString Token, UserID, IdText, ExpiryText;
        FGuid Id;
        FDateTime Expiry;
        if (Response->GetResponseCode() != 200
            || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Response->GetContentAsString()), Json) || !Json.IsValid()
            || !Json->TryGetStringField(TEXT("token"), Token) || Token.IsEmpty()
            || !Json->TryGetStringField(TEXT("userId"), UserID) || UserID.TrimStartAndEnd().IsEmpty()
            || !Json->TryGetStringField(TEXT("playerId"), IdText) || !FGuid::Parse(IdText, Id) || !Id.IsValid()
            || !Json->TryGetStringField(TEXT("expiresAt"), ExpiryText) || !FDateTime::ParseIso8601(*ExpiryText, Expiry)
            || Expiry <= FDateTime::UtcNow())
        {
            LastError = TEXT("InvalidLoginResponse");
        }
        else
        {
            // Commit the session only after every required field passes validation.
            AccessToken = MoveTemp(Token);
            LoggedInUserID = MoveTemp(UserID);
            PlayerId = Id;
            SessionExpiresAt = Expiry;
        }
    }

    const bool bSuccess = LastError.IsEmpty();
    if (!bSuccess) ClearSession();
    // No inventory/profile request here: authentication and data loading are separate.
    const FString CompletedError = LastError;
    OnLoginCompleted.Broadcast(bSuccess, CompletedError);
}

// Logout.

bool USubsystem_Server::LogoutRequest()
{
    if (bIsRequestInFlight) { LastError = TEXT("RequestAlreadyInFlight"); return false; }
    if (!IsLoggedIn())
    {
        ClearSession();
        LastError = TEXT("NotLoggedInToServer");
        return false;
    }
    return ProcessRequest(TEXT("/auth/logout"), TEXT("POST"), FString(), &USubsystem_Server::OnLogoutResponse, true);
}

void USubsystem_Server::OnLogoutResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully)
{
    if (Request != PendingRequest) return;
    PendingRequest.Reset();
    bIsRequestInFlight = false;
    LastError = ResponseError(Response, bConnectedSuccessfully);
    if (LastError.IsEmpty() && Response->GetResponseCode() != 204) LastError = TEXT("InvalidLogoutResponse");
    const bool bSuccess = LastError.IsEmpty();
    if (bSuccess || (Response.IsValid() && Response->GetResponseCode() == 401)) ClearSession();
    const FString CompletedError = LastError;
    OnLogoutCompleted.Broadcast(bSuccess, CompletedError);
}

// Player data.

bool USubsystem_Server::PlayerDataRequest()
{
    if (bIsRequestInFlight) { LastError = TEXT("RequestAlreadyInFlight"); return false; }
    if (!IsLoggedIn())
    {
        ClearSession();
        LastError = TEXT("NotLoggedInToServer");
        return false;
    }
    return ProcessRequest(TEXT("/players/me"), TEXT("GET"), FString(), &USubsystem_Server::OnPlayerDataResponse, true);
}

void USubsystem_Server::OnPlayerDataResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully)
{
    if (Request != PendingRequest) return;
    PendingRequest.Reset();
    bIsRequestInFlight = false;
    LastError = ResponseError(Response, bConnectedSuccessfully);
    if (Response.IsValid() && Response->GetResponseCode() == 401) ClearSession();
    if (LastError.IsEmpty())
    {
        TSharedPtr<FJsonObject> Json;
        FServerPlayerData Data;
        FPlayerData InventoryData;
        if (!IsLoggedIn())
        {
            ClearSession();
            LastError = TEXT("SessionExpired");
        }
        else if (Response->GetResponseCode() != 200
            || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Response->GetContentAsString()), Json)
            || !UJsonHelper::MakePlayerDataFromServer(Json, LoggedInUserID, PlayerId, Data, InventoryData))
        {
            LastError = TEXT("InvalidPlayerDataResponse");
        }
        else
        {
            // A failed refresh must not partially overwrite the last valid snapshot.
            CachedPlayerData = MoveTemp(Data);
            CachedInventoryPlayerData = MoveTemp(InventoryData);
            bHasPlayerData = true;
        }
    }
    const bool bSuccess = LastError.IsEmpty();
    const FServerPlayerData CompletedData = bSuccess ? CachedPlayerData : FServerPlayerData();
    const FString CompletedError = LastError;
    OnPlayerDataCompleted.Broadcast(bSuccess, CompletedData, CompletedError);
}

bool USubsystem_Server::HasPlayerData() const
{
    return bHasPlayerData && IsLoggedIn();
}

FServerPlayerData USubsystem_Server::GetPlayerData() const
{
    return HasPlayerData() ? CachedPlayerData : FServerPlayerData();
}

bool USubsystem_Server::GetInventoryPlayerData(FPlayerData& OutData) const
{
    OutData = HasPlayerData() ? CachedInventoryPlayerData : FPlayerData();
    return HasPlayerData();
}

// HTTP helpers.

bool USubsystem_Server::ProcessRequest(const TCHAR* Route, const TCHAR* Verb, const FString& Body,
    FResponseCallback Callback, bool bRequiresAuthentication)
{
    if (bIsRequestInFlight) { LastError = TEXT("RequestAlreadyInFlight"); return false; }
    LastError.Reset();
    PendingRequest = FHttpModule::Get().CreateRequest();
    PendingRequest->SetURL(Endpoint(Route));
    PendingRequest->SetVerb(Verb);
    PendingRequest->SetTimeout(15.0f);
    if (!Body.IsEmpty())
    {
        PendingRequest->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
        PendingRequest->SetContentAsString(Body);
    }
    if (bRequiresAuthentication && !AuthorizeRequest(PendingRequest.ToSharedRef()))
    {
        PendingRequest.Reset();
        ClearSession();
        LastError = TEXT("SessionExpired");
        return false;
    }
    PendingRequest->OnProcessRequestComplete().BindUObject(this, Callback);
    bIsRequestInFlight = true;
    if (!PendingRequest->ProcessRequest())
    {
        PendingRequest->OnProcessRequestComplete().Unbind();
        PendingRequest.Reset();
        bIsRequestInFlight = false;
        LastError = TEXT("RequestStartFailed");
        return false;
    }
    return true;
}

FString USubsystem_Server::Endpoint(const TCHAR* Route) const
{
    FString Root = BaseUrl;
    Root.RemoveFromEnd(TEXT("/"));
    return Root + Route;
}

FString USubsystem_Server::ResponseError(FHttpResponsePtr Response, bool bConnectedSuccessfully)
{
    if (!bConnectedSuccessfully || !Response.IsValid()) return TEXT("ConnectionFailed");
    if (EHttpResponseCodes::IsOk(Response->GetResponseCode())) return FString();
    TSharedPtr<FJsonObject> Json;
    FString Error;
    if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Response->GetContentAsString()), Json)
        && Json.IsValid() && Json->TryGetStringField(TEXT("errorCode"), Error) && !Error.IsEmpty()) return Error;
    return FString::Printf(TEXT("HTTP_%d"), Response->GetResponseCode());
}

// Session helpers.

bool USubsystem_Server::IsLoggedIn() const
{
    return !AccessToken.IsEmpty() && PlayerId.IsValid() && SessionExpiresAt > FDateTime::UtcNow();
}

bool USubsystem_Server::IsRequestInFlight() const
{
    return bIsRequestInFlight;
}

FString USubsystem_Server::GetLastError() const
{
    return LastError;
}

bool USubsystem_Server::AuthorizeRequest(const FHttpRequestRef& Request) const
{
    if (!IsLoggedIn()) return false;
    Request->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + AccessToken);
    return true;
}

void USubsystem_Server::ClearSession()
{
    AccessToken.Reset();
    LoggedInUserID.Reset();
    PlayerId.Invalidate();
    SessionExpiresAt = FDateTime::MinValue();
    bHasPlayerData = false;
    CachedPlayerData = FServerPlayerData();
    CachedInventoryPlayerData = FPlayerData();
}

// Subsystem lifecycle.

void USubsystem_Server::Deinitialize()
{
    if (PendingRequest.IsValid())
    {
        PendingRequest->OnProcessRequestComplete().Unbind();
        PendingRequest->CancelRequest();
        PendingRequest.Reset();
    }
    bIsRequestInFlight = false;
    ClearSession();
    LastError.Reset();
    Super::Deinitialize();
}
