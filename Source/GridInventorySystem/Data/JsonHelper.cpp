// Fill out your copyright notice in the Description page of Project Settings.


#include "Data/JsonHelper.h"

#include "Dom/JsonObject.h"
#include "JsonObjectConverter.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
bool IsValidLevel(double Level)
{
    return Level >= 0 && Level <= MAX_int32 && Level == FMath::FloorToDouble(Level);
}
}

FString UJsonHelper::MakeJsonFromLoginRequest(const FNetLoginRequest res)
{
	TSharedPtr<FJsonObject> JsonObject = MakeShareable(new FJsonObject());

	JsonObject->SetStringField(TEXT("UserID"), res.UserID);

	JsonObject->SetStringField(TEXT("UserPW"), res.UserPW);

	FString json;

	TSharedPtr<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&json);

	FJsonSerializer::Serialize(JsonObject.ToSharedRef(), *Writer);

	return json;
}

bool UJsonHelper::MakeLoginResultFromJson(const TSharedPtr<FJsonObject>& JsonObject, FPlayerData& OutResult)
{
	if (!JsonObject.IsValid()) // JSON 객체가 유효하지 않으면 처리 안함
		return false;

    FString UserID;
    double Level = 0.0;

    if (!(JsonObject->TryGetStringField(TEXT("UserID"), UserID)
        || JsonObject->TryGetStringField(TEXT("UserId"), UserID))
        || UserID.TrimStartAndEnd().IsEmpty()
        || !(JsonObject->TryGetNumberField(TEXT("Level"), Level)
        || JsonObject->TryGetNumberField(TEXT("level"), Level))
        || !IsValidLevel(Level))
    {
        return false;
    }

    FBlackSiteLevels BlackSiteLevels;
    if (JsonObject->HasField(TEXT("BlackSiteLevels")))
    {
        const TSharedPtr<FJsonObject>* BlackSiteObject = nullptr;
        if (!JsonObject->TryGetObjectField(TEXT("BlackSiteLevels"), BlackSiteObject)
            || !BlackSiteObject || !BlackSiteObject->IsValid())
        {
            return false;
        }

        const FJsonObject& LevelsJson = **BlackSiteObject;
        const auto ReadLevel = [&LevelsJson](const TCHAR* Field, int32& OutLevel)
        {
            if (!LevelsJson.HasField(Field))
            {
                return true;
            }

            double Value = 0.0;
            if (!LevelsJson.TryGetNumberField(Field, Value) || !IsValidLevel(Value))
            {
                return false;
            }

            OutLevel = static_cast<int32>(Value);
            return true;
        };

        if (!ReadLevel(TEXT("StashLevel"), BlackSiteLevels.StashLevel)
            || !ReadLevel(TEXT("CommandCenterLevel"), BlackSiteLevels.CommandCenterLevel)
            || !ReadLevel(TEXT("TrainingCenterLevel"), BlackSiteLevels.TrainingCenterLevel)
            || !ReadLevel(TEXT("FiringRangeLevel"), BlackSiteLevels.FiringRangeLevel)
            || !ReadLevel(TEXT("DivingCenterLevel"), BlackSiteLevels.DivingCenterLevel)
            || !ReadLevel(TEXT("CollectionRoomLevel"), BlackSiteLevels.CollectionRoomLevel)
            || !ReadLevel(TEXT("DecontaminationRoomLevel"), BlackSiteLevels.DecontaminationRoomLevel))
        {
            return false;
        }
    }

    TArray<FInventoryItem> StashItems;
    if (JsonObject->HasField(TEXT("StashItems")))
    {
        const TArray<TSharedPtr<FJsonValue>>* ItemsJson = nullptr;
        if (!JsonObject->TryGetArrayField(TEXT("StashItems"), ItemsJson)
            || !ItemsJson
            || !FJsonObjectConverter::JsonArrayToUStruct(*ItemsJson, &StashItems))
        {
            return false;
        }

        for (int32 Index = 0; Index < StashItems.Num(); ++Index)
        {
            FInventoryItem& Item = StashItems[Index];
            const TSharedPtr<FJsonObject>& ItemJson = (*ItemsJson)[Index]->AsObject();
            FItemLocation& Location = Item.Location;

            // Older login responses store grid location fields directly on the item.
            if (!ItemJson->HasField(TEXT("Location")))
            {
                if (!FJsonObjectConverter::JsonObjectToUStruct(ItemJson.ToSharedRef(), &Location))
                {
                    return false;
                }

                Location.LocationType = EItemLocationType::Grid;
            }

            if (!Item.ItemGUID.IsValid() || Item.ItemDefinitionID.IsNone() || Item.Quantity <= 0
                || Location.LocationType != EItemLocationType::Grid || !Location.ContainerGUID.IsValid()
                || Location.GridIndex < 0 || Location.CellPosition.X < 0 || Location.CellPosition.Y < 0)
            {
                return false;
            }
        }
    }

    OutResult.UserID = MoveTemp(UserID);
    OutResult.Level = static_cast<int32>(Level);
    OutResult.BlackSiteLevels = BlackSiteLevels;
    OutResult.StashItems = MoveTemp(StashItems);

    return true;
}
