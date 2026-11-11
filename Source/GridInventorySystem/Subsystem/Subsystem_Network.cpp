// Fill out your copyright notice in the Description page of Project Settings.


#include "Subsystem/Subsystem_Network.h"
#include "Dom/JsonObject.h"					// JSON 객체를 사용하기 위한 헤더
#include "Dom/JsonValue.h"					// JSON 배열 값을 사용하기 위한 헤더
#include "Serialization/JsonReader.h"		// JSON 문자열을 읽기 위한 헤더
#include "Serialization/JsonSerializer.h"	// JSON 직렬화와 역직렬화 를 위한 헤더
#include "Serialization/JsonWriter.h"		// JSON 문자열을 만들기 위한 헤더

// JSON 객체 하나를 FGameResult 구조체로 변환하는 내부용 함수
static void JsonObjectToGameResult(const TSharedPtr<FJsonObject>& JsonObject, OUT FGameResult& OutResult)
{
	if (!JsonObject.IsValid()) // JSON 객체가 유효하지 않으면 처리 안함
		return;

	// JSON 의 숫자 값은 Double로 읽히기 때문에 만든 임시 변환 변수
	double IdValue = 0.0;
	// JSON 문자열에서 Key 값이 "id" 이거나 "Id" 인 애를 찾으면 IdValue 변수에 해당 Value 를 넣어줘
	if (JsonObject->TryGetNumberField(TEXT("id"), IdValue) || JsonObject->TryGetNumberField(TEXT("Id"), IdValue))
		OutResult.Id = static_cast<int32>(IdValue);

	double UserIdValue = 0.0;
	if (JsonObject->TryGetNumberField(TEXT("userId"), UserIdValue) || JsonObject->TryGetNumberField(TEXT("UserId"), UserIdValue))
		OutResult.UserId = static_cast<int32>(UserIdValue);

	if (JsonObject->TryGetStringField(TEXT("userName"), OutResult.UserName) || JsonObject->TryGetStringField(TEXT("UserName"), OutResult.UserName))
	{
		// 필요하면 이프문 사용하기
	}

	if (JsonObject->TryGetStringField(TEXT("userEmail"), OutResult.UserEmail) || JsonObject->TryGetStringField(TEXT("UserEmail"), OutResult.UserEmail))
	{
		// 필요하면 이프문 사용하기
	}

	double ScoreValue = 0.0;
	if (JsonObject->TryGetNumberField(TEXT("score"), ScoreValue) || JsonObject->TryGetNumberField(TEXT("Score"), ScoreValue))
		OutResult.Score = static_cast<int32>(ScoreValue);

	if (JsonObject->TryGetStringField(TEXT("date"), OutResult.Date) || JsonObject->TryGetStringField(TEXT("Date"), OutResult.Date))
	{
		// 필요하면 이프문 사용하기
	}
}

// FGameResult 를 JSON 문자열로 바꾸는 함수
static FString MakeJsonFromGameResult(const FGameResult& Result)
{
	// 새로운 JSON 객체를 생성 -> 스마트포인터를 통해서 참조가 끝나면 메모리 관리를 알아서 해줌, delete 챙길 필요 없음, 참조가 없으면 메모리 정리됨
	TSharedPtr<FJsonObject> JsonObject = MakeShareable(new FJsonObject());

	// id 라는 필드에 FGameResult.Id 값을 넣기
	JsonObject->SetNumberField(TEXT("id"), Result.Id);

	// userId 라는 필드에 FGameResult.UserId 값을 넣기
	JsonObject->SetNumberField(TEXT("userId"), Result.UserId);

	// userName 라는 필드에 FGameResult.UserName 값을 넣기
	JsonObject->SetStringField(TEXT("userName"), Result.UserName);

	// userEmail 라는 필드에 FGameResult.UserEmail 값을 넣기
	JsonObject->SetStringField(TEXT("userEmail"), Result.UserEmail);

	// score 라는 필드에 FGameResult.Score 값을 넣기
	JsonObject->SetNumberField(TEXT("score"), Result.Score);

	// date 라는 필드에 FGameResult.Date 값을 넣기
	JsonObject->SetStringField(TEXT("date"), Result.Date);

	// JSON 문자열로 변환하고 담아둘 임시 변수
	FString JsonString;

	// FString에 JSON을 쓰는 Writer를 생성
	TSharedPtr<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&JsonString);

	// JSON 객체를 문자열로 변환 합니다.
	FJsonSerializer::Serialize(JsonObject.ToSharedRef(), *Writer);

	return JsonString;
}

void USubsystem_Network::GetGameResult(int32 TargetId)
{
	//// 쿼리파라미터가 담긴 Url 생성 ex) localhost:9999/api/ranking/5
	//FString Url = BaseUrl + TEXT("/") + FString::FromInt(TargetId);

	//// HTTP 요청 객체를 생성
	//TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();

	//// 요청을 보낼 URL(엔드포인트)설정
	//Request->SetURL(Url);

	//// 요청을 보낼 Verb 설정
	//Request->SetVerb(TEXT("GET"));

	//// 요청을 보낼때 내가 어떤 타입의 데이터를 보내는지 설정
	//Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));

	//// 요청 완료(응답) 시 실행할 콜백 함수 연결
	//Request->OnProcessRequestComplete().BindUObject(this, &USubsystem_Network::OnGetGameResultResponse);

	//// HTTP 요청을 서버로 전송
	//Request->ProcessRequest();
	//OnGetGameResultResponse();
}

void USubsystem_Network::OnGetGameResultResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully)
{
	FGameResult Result;

	// 서버 연결에 실패 했거나, 응답이 유효하지 않은지 확인
	if (!bConnectedSuccessfully || !Response.IsValid())
	{
		// 요청이 실패했거나, 유효하지 않다면, 실패 했다고 방송
		OnGetSingleRankingCompleted.Broadcast(false, Result);
		return;
	}

	// 응답 객체로 부터 콘텐츠(결과값을 문자열로) 가져오기
	FString ResponseString = Response->GetContentAsString();

	// 응답이 비어있거나, null 이라는게 왔는지 확인
	if (ResponseString.IsEmpty() || ResponseString.Equals(TEXT("null"), ESearchCase::IgnoreCase))
	{
		OnGetSingleRankingCompleted.Broadcast(false, Result);
		return;
	}

	// FGameResult 로 변환할 JSON 객체를 임시로 담아둘 변수
	TSharedPtr<FJsonObject> JsonObject;

	// JSON 문자열을 읽는 Reader 객체 생성
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(ResponseString);

	// JSON 문자열을 JSON 배열로 변환
	bool bParseSuccess = FJsonSerializer::Deserialize(Reader, JsonObject);

	if (!bParseSuccess || !JsonObject.IsValid())
	{
		OnGetSingleRankingCompleted.Broadcast(false, Result);
		return;
	}

	// JSON 오브젝트를 게임 구조체로 변경
	JsonObjectToGameResult(JsonObject, Result);

	// JSON 변환이 성공했다는 것과 FGameResult 방송
	OnGetSingleRankingCompleted.Broadcast(true, Result);
}