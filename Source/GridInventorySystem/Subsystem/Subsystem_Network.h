// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "http.h"

#include "Subsystem_Network.generated.h"

// 반드시 FGameResult 선언/정의 전에 USTRUCT(BlueprintType)로 정의되어야 하며, 
// 델리게이트 선언 전에 FGameResult가 완전히 정의되어야 합니다.

USTRUCT(BlueprintType)
struct FGameResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "Ranking")
	int32 Id = 0;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "Ranking")
	int32 UserId;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "Ranking")
	FString UserName;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "Ranking")
	FString UserEmail;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "Ranking")
	int32 Score = 0;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "Ranking")
	FString Date;
};

// 델리게이트 선언은 반드시 FGameResult 정의 이후에 위치해야 합니다.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnGetSingleRankingSignature, bool, bSuccess, const FGameResult&, SingleResult);

UCLASS()
class GRIDINVENTORYSYSTEM_API USubsystem_Network : public UGameInstanceSubsystem
{
	GENERATED_BODY()

//Sample
public:

	UFUNCTION(BlueprintCallable, Category = "Ranking")
	void GetGameResult(int32 TargetId);

	UPROPERTY(BlueprintAssignable , Category = "Ranking/Event")
	FOnGetSingleRankingSignature OnGetSingleRankingCompleted;

private:
	// ASP.NET Web 서버 주소
	FString BaseUrl = TEXT("http://localhost:9999/api/ranking");

	void OnGetGameResultResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully);


public:
	/*UFUNCTION(BlueprintCallable)
	void RequestStashData();
	UFUNCTION(BlueprintCallable)
	void LoadMockStashData();

	void OnStashDataResponse(FHttpRequestPtr Request,FHttpResponsePtr Response,bool bConnectedSuccessfully);

	void ProcessStashResponse(const FString& JsonString);*/

	//bool TryParseStashData(const FString& JsonString,FStashData& OutStashData,FString& OutError);
};
