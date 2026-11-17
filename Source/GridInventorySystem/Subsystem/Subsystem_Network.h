// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "http.h"
#include "../Data/JsonHelper.h"

#include "Subsystem_Network.generated.h"


DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnOnTryLoginSignature, bool, bSuccess, const FPlayerData&, NetLoginResult);

UCLASS(BlueprintType)
class GRIDINVENTORYSYSTEM_API USubsystem_Network : public UGameInstanceSubsystem
{
	GENERATED_BODY()

//Sample
public:
	UFUNCTION(BlueprintCallable, Category = "Login")
	void TryLogin(FNetLoginRequest res);

private:
	// ASP.NET Web 서버 주소
	FString BaseUrl = TEXT("http://localhost:9999/api");

	void OnTryLoginResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully);

	
public:
	UPROPERTY(BlueprintAssignable, Category = "Login")
	FOnOnTryLoginSignature OnTryLoginCompleted;

	UPROPERTY(BlueprintReadOnly, Category = "Login")
	FPlayerData LastLoginResult;

	UFUNCTION(BlueprintCallable, Category = "Login")
	void LoadMockLoginResult();

private:
	void CompleteLoginFromJson(const FString& Body);

};
