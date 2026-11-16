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

void USubsystem_Network::OnTryLoginResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully)
{
	// 서버 연결에 실패 했거나, 응답이 유효하지 않은지 확인
	if (!bConnectedSuccessfully || !Response.IsValid())
	{
		// 요청이 실패했거나, 유효하지 않다면, 실패 했다고 방송
		OnTryLogin.Broadcast(false, TEXT("POST"));
		return;
	}

	// 응답 객체로 부터 콘텐츠(결과값을 문자열로) 가져오기
	FString ResponseString = Response->GetContentAsString();
	// 결과값 문자열이 대소문자 구분없이 "true" 라면 bool == true;
	bool bSuccess = ResponseString.Equals(TEXT("true"), ESearchCase::IgnoreCase);

	// 성공/실패 여부 방송
	//OnActionCompleted.Broadcast(bSuccess, TEXT("POST"));
}
	
