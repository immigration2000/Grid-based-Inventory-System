#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Data/JsonHelper.h"
#include "Dom/JsonObject.h"
#include "JsonObjectConverter.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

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
