#include "Subsystem/Subsystem_Server.h"

#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

FString USubsystem_Server::Endpoint(const TCHAR* Route) const
{
    FString Root = BaseUrl;
    Root.RemoveFromEnd(TEXT("/"));
    return Root + Route;
}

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
    LastError.Reset();
    PendingRequest = FHttpModule::Get().CreateRequest();
    PendingRequest->SetURL(Endpoint(TEXT("/auth/login")));
    PendingRequest->SetVerb(TEXT("POST"));
    PendingRequest->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
    PendingRequest->SetTimeout(15.0f);
    PendingRequest->SetContentAsString(Body);
    PendingRequest->OnProcessRequestComplete().BindUObject(this, &USubsystem_Server::OnLoginResponse);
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

bool USubsystem_Server::IsLoggedIn() const
{
    return !AccessToken.IsEmpty() && PlayerId.IsValid() && SessionExpiresAt > FDateTime::UtcNow();
}

bool USubsystem_Server::AuthorizeRequest(const FHttpRequestRef& Request) const
{
    if (!IsLoggedIn()) return false;
    Request->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + AccessToken);
    return true;
}

bool USubsystem_Server::LogoutRequest()
{
    if (bIsRequestInFlight) { LastError = TEXT("RequestAlreadyInFlight"); return false; }
    if (!IsLoggedIn())
    {
        ClearSession();
        LastError = TEXT("NotLoggedInToServer");
        return false;
    }
    LastError.Reset();
    PendingRequest = FHttpModule::Get().CreateRequest();
    PendingRequest->SetURL(Endpoint(TEXT("/auth/logout")));
    PendingRequest->SetVerb(TEXT("POST"));
    PendingRequest->SetTimeout(15.0f);
    if (!AuthorizeRequest(PendingRequest.ToSharedRef()))
    {
        PendingRequest.Reset();
        ClearSession();
        LastError = TEXT("SessionExpired");
        return false;
    }
    PendingRequest->OnProcessRequestComplete().BindUObject(this, &USubsystem_Server::OnLogoutResponse);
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

bool USubsystem_Server::PlayerDataRequest()
{
    if (!IsLoggedIn()) { LastError = TEXT("NotLoggedInToServer"); return false; }
	if (bIsRequestInFlight) { LastError = TEXT("RequestAlreadyInFlight"); return false; }
    return false;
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

bool USubsystem_Server::ProcessRequest(const TCHAR* Route, const TCHAR* Verb, const FString& Body, TFunction<void(FHttpRequestPtr, FHttpResponsePtr, bool)> Callback)
{
    ClearSession();
    LastError.Reset();
    PendingRequest = FHttpModule::Get().CreateRequest();
    PendingRequest->SetURL(Endpoint(Route));
    PendingRequest->SetVerb(Verb);
    PendingRequest->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
    PendingRequest->SetTimeout(15.0f);
    PendingRequest->SetContentAsString(Body);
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

void USubsystem_Server::ClearSession()
{
    AccessToken.Reset();
    LoggedInUserID.Reset();
    PlayerId.Invalidate();
    SessionExpiresAt = FDateTime::MinValue();
}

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
