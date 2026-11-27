#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Data/JsonHelper.h"
#include "Dom/JsonObject.h"
#include "JsonObjectConverter.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Components/ItemManagerComponent.h"
#include "Engine/DataTable.h"

namespace
{
TSharedPtr<FJsonObject> V1Fixture()
{
    FString Body;
    TSharedPtr<FJsonObject> Json;
    if (!FFileHelper::LoadFileToString(Body, *FPaths::Combine(FPaths::ProjectDir(), TEXT("Fixtures/InventorySnapshot.V1.json")))) return nullptr;
    FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Body), Json);
    return Json;
}

bool LoadV1Player(const FPlayerData& Data, FName& Reason)
{
    UItemManagerComponent* Manager = NewObject<UItemManagerComponent>();
    Manager->StorageRules = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DataTables/DT_StorageRules.DT_StorageRules"));
    return Manager->Func_InitStashFromPlayerData(Data,
        LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DataTables/ItemDef/DT_ItemDefinition.DT_ItemDefinition")),
        LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DataTables/ContainerLayout/DT_ContainerLayout.DT_ContainerLayout")), Reason);
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FInventoryV1SnapshotTest, "GridInventory.Network.V1Snapshot",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FInventoryV1SnapshotTest::RunTest(const FString&)
{
    auto Json = V1Fixture();
    if (!TestTrue(TEXT("Read real v1 server fixture"), Json.IsValid())) return false;
    FPlayerData Data;
    int64 Revision = 0;
    if (!TestTrue(TEXT("Adapt v1 snapshot"), UJsonHelper::MakePlayerDataFromInventoryV1(Json, TEXT("demo"), Data, Revision))) return false;
    TestTrue(TEXT("Positive revision"), Revision > 0);
    TestEqual(TEXT("Preserve all seeded items"), Data.StashItems.Num(), 7);
    TestEqual(TEXT("Preserve stored bag container"), Data.StashContainers.Num(), 2);
    FName Reason;
    TestTrue(FString::Printf(TEXT("Native ItemManager accepts v1 snapshot (%s)"), *Reason.ToString()), LoadV1Player(Data, Reason));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FInventoryV1EquipmentTest, "GridInventory.Network.V1EquipmentSnapshot",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FInventoryV1EquipmentTest::RunTest(const FString&)
{
    auto Json = V1Fixture();
    if (!Json.IsValid()) return false;
    FString BagId;
    for (const auto& Value : Json->GetArrayField(TEXT("items")))
    {
        auto Item = Value->AsObject();
        if (Item->GetStringField(TEXT("definitionId")) != TEXT("11080001001")) continue;
        BagId = Item->GetStringField(TEXT("itemId"));
        auto Location = MakeShared<FJsonObject>();
        Location->SetStringField(TEXT("type"), TEXT("EquipmentSlot"));
        Location->SetStringField(TEXT("slotTag"), TEXT("Slot.Backpack"));
        Item->SetObjectField(TEXT("location"), Location);
    }
    for (const auto& Value : Json->GetArrayField(TEXT("slots")))
    {
        auto Slot = Value->AsObject();
        if (Slot->GetStringField(TEXT("slotTag")) == TEXT("Slot.Backpack")) Slot->SetStringField(TEXT("itemId"), BagId);
    }
    FPlayerData Data;
    int64 Revision = 0;
    if (!TestTrue(TEXT("Adapt equipped bag"), UJsonHelper::MakePlayerDataFromInventoryV1(Json, TEXT("demo"), Data, Revision))) return false;
    const auto* Bag = Data.StashContainers.FindByPredicate([](const FStashData& C) { return C.InstalledBoxItem.ItemGUID.IsValid(); });
    TestNotNull(TEXT("Bag is represented once as installed equipment"), Bag);
    TestEqual(TEXT("Bag removed from stash projection"), Data.StashItems.Num(), 6);
    FName Reason;
    TestTrue(TEXT("Native ItemManager accepts equipped bag"), LoadV1Player(Data, Reason));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FInventoryV1MalformedTest, "GridInventory.Network.V1MalformedSnapshot",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FInventoryV1MalformedTest::RunTest(const FString&)
{
    auto Json = V1Fixture();
    if (!Json.IsValid()) return false;
    FPlayerData Data; Data.UserID = TEXT("unchanged");
    int64 Revision = 99;
    Json->SetStringField(TEXT("revision"), TEXT("invalid"));
    TestFalse(TEXT("Reject non-int64 revision"), UJsonHelper::MakePlayerDataFromInventoryV1(Json, TEXT("demo"), Data, Revision));
    TestEqual(TEXT("Failed parse preserves player state"), Data.UserID, FString(TEXT("unchanged")));
    TestEqual(TEXT("Failed parse preserves revision"), Revision, static_cast<int64>(99));
    Json = V1Fixture();
    auto Items = Json->GetArrayField(TEXT("items"));
    const TSharedPtr<FJsonValue> Duplicate = Items[0];
    Items.Add(Duplicate);
    Json->SetArrayField(TEXT("items"), Items);
    TestFalse(TEXT("Reject duplicate item GUID"), UJsonHelper::MakePlayerDataFromInventoryV1(Json, TEXT("demo"), Data, Revision));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FInventoryNetworkContractTest, "GridInventory.Network.SnapshotContract",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FInventoryNetworkContractTest::RunTest(const FString&)
{
    FString Body;
    const FString Fixture = FPaths::Combine(FPaths::ProjectDir(), TEXT("Fixtures/Profiles/LoginResponse.DragDrop.json"));
    if (!TestTrue(TEXT("Read actual login fixture"), FFileHelper::LoadFileToString(Body, *Fixture))) return false;
    TSharedPtr<FJsonObject> Json;
    if (!TestTrue(TEXT("Parse fixture JSON"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Body), Json))) return false;
    FPlayerData Data;
    if (!TestTrue(TEXT("Read native player snapshot"), UJsonHelper::MakeLoginResultFromJson(Json, Data))) return false;
    const TSharedPtr<FJsonObject> Exported = FJsonObjectConverter::UStructToJsonObject(Data);
    if (!TestTrue(TEXT("Serialize native player snapshot"), Exported.IsValid())) return false;
    FString ExportBody;
    if (!TestTrue(TEXT("Write native JSON"), FJsonSerializer::Serialize(Exported.ToSharedRef(), TJsonWriterFactory<>::Create(&ExportBody)))) return false;
    // Used by the .NET HTTP checks to verify real UE reflection output, not an approximation.
    const FString Output = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("NativePlayerData.json"));
    TestTrue(TEXT("Export contract fixture"), FFileHelper::SaveStringToFile(ExportBody, *Output, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
    AddInfo(FString::Printf(TEXT("Native contract JSON: %s"), *Output));
    return true;
}

#endif
