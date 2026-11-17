// Fill out your copyright notice in the Description page of Project Settings.


#include "Subsystem/Subsystem_Network.h"
#include "Dom/JsonObject.h"					// JSON 객체를 사용하기 위한 헤더
#include "Dom/JsonValue.h"					// JSON 배열 값을 사용하기 위한 헤더
#include "Serialization/JsonReader.h"		// JSON 문자열을 읽기 위한 헤더
#include "Serialization/JsonSerializer.h"	// JSON 직렬화와 역직렬화 를 위한 헤더
#include "Serialization/JsonWriter.h"		// JSON 문자열을 만들기 위한 헤더

void USubsystem_Network::TryLogin(FNetLoginRequest res)
{
	// HTTP 요청 객체를 생성
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();

	// 요청을 보낼 URL(엔드포인트)설정
	Request->SetURL(BaseUrl);

	// 요청을 보낼 Verb 설정
	Request->SetVerb(TEXT("POST"));

	// 서버로 보낼 JSON Body 만들기
	FString JSonBody = UJsonHelper::MakeJsonFromLoginRequest(res);


	// 요청을 보낼때 내가 어떤 타입의 데이터를 보내는지 설정
	Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));

	// 요청에 Body JSON 넣기
	Request->SetContentAsString(JSonBody);

	// 요청 완료(응답) 시 실행할 콜백 함수 연결
	Request->OnProcessRequestComplete().BindUObject(this, &USubsystem_Network::OnTryLoginResponse);

	// HTTP 요청을 서버로 전송
	Request->ProcessRequest();
}

void USubsystem_Network::OnTryLoginResponse(
    FHttpRequestPtr Request,
    FHttpResponsePtr Response,
    bool bConnectedSuccessfully)
{
    if (!bConnectedSuccessfully
        || !Response.IsValid()
        || !EHttpResponseCodes::IsOk(Response->GetResponseCode()))
    {
        OnTryLoginCompleted.Broadcast(false, FPlayerData{});
        return;
    }

    CompleteLoginFromJson(Response->GetContentAsString());
}

void USubsystem_Network::LoadMockLoginResult()
{
    const FString Path = FPaths::Combine(
        FPaths::ProjectDir(), TEXT("Fixtures"), TEXT("LoginResponse.json"));

    FString Body;
    if (!FFileHelper::LoadFileToString(Body, *Path))
    {
        OnTryLoginCompleted.Broadcast(false, FPlayerData{});
        return;
    }

    CompleteLoginFromJson(Body);
}

void USubsystem_Network::CompleteLoginFromJson(const FString& Body)
{
    TSharedPtr<FJsonObject> JsonObject;
    const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Body);

    FPlayerData Result{};
    if (!FJsonSerializer::Deserialize(Reader, JsonObject)
        || !UJsonHelper::MakeLoginResultFromJson(JsonObject, Result))
    {
        OnTryLoginCompleted.Broadcast(false, FPlayerData{});
        return;
    }

    LastLoginResult = Result;
    OnTryLoginCompleted.Broadcast(true, Result);
}
	
