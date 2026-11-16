// Fill out your copyright notice in the Description page of Project Settings.


#include "Data/JsonHelper.h"

FString UJsonHelper::MakeJsonFromLoginRequest(const FNetLoginRequest res)
{
	TSharedPtr<FJsonObject> JsonObject = MakeShareable(new FJsonObject());

	JsonObject->SetStringField(TEXT("UserID"), res.UserID);

	JsonObject->SetStringField(TEXT("UserName"), res.UserName);

	FString json;

	TSharedPtr<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&json);

	FJsonSerializer::Serialize(JsonObject.ToSharedRef(), *Writer);

	return json;
}
