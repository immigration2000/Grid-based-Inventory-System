#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Data/BackendInventoryJson.h"
#include "Components/ItemManagerComponent.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace BackendCodecTests
{
FString Fixture()
{ FString Body; FFileHelper::LoadFileToString(Body, *FPaths::Combine(FPaths::ProjectDir(), TEXT("Fixtures/InventorySnapshot.V1.json"))); return Body; }
TSharedPtr<FJsonObject> Object()
{ TSharedPtr<FJsonObject> J; FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Fixture()), J); return J; }
FString Body(TSharedPtr<FJsonObject> J)
{ FString Result; FJsonSerializer::Serialize(J.ToSharedRef(), TJsonWriterFactory<>::Create(&Result)); return Result; }
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBackendCodecSnapshotTest, "GridInventory.BackendCodec.Snapshot", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBackendCodecSnapshotTest::RunTest(const FString&)
{
    FBackendInventorySnapshot S; FString Error;
    if (!TestTrue(TEXT("Read real M1 fixture directly"), BackendInventoryJson::ReadSnapshot(BackendCodecTests::Fixture(), S, Error))) return false;
    TestEqual(TEXT("Seven items in one collection"), S.Items.Num(), 7);
    TestEqual(TEXT("Both containers"), S.Containers.Num(), 2);
    TestFalse(TEXT("Preserve definition version"), S.DefinitionVersion.IsEmpty());
    FName Reason; auto* Manager = NewObject<UItemManagerComponent>();
    TestTrue(TEXT("Native store accepts direct server shape"), Manager->Func_LoadBackendSnapshot(S, Reason));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBackendCodecEquipmentTest, "GridInventory.BackendCodec.Equipment", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBackendCodecEquipmentTest::RunTest(const FString&)
{
    auto J = BackendCodecTests::Object(); if (!J.IsValid()) return false; FString Bag;
    for (const auto& V : J->GetArrayField(TEXT("items")))
    {
        auto I = V->AsObject(); if (I->GetStringField(TEXT("definitionId")) != TEXT("11080001001")) continue;
        Bag = I->GetStringField(TEXT("itemId"));
        auto L = MakeShared<FJsonObject>(); L->SetStringField(TEXT("type"), TEXT("EquipmentSlot"));
        L->SetField(TEXT("containerId"), MakeShared<FJsonValueNull>()); L->SetNumberField(TEXT("gridIndex"), -1);
        L->SetField(TEXT("cellPosition"), MakeShared<FJsonValueNull>()); L->SetBoolField(TEXT("rotated"), false); L->SetStringField(TEXT("slotTag"), TEXT("Slot.Backpack")); I->SetObjectField(TEXT("location"), L);
    }
    for (const auto& V : J->GetArrayField(TEXT("slots")))
        if (V->AsObject()->GetStringField(TEXT("slotTag")) == TEXT("Slot.Backpack")) V->AsObject()->SetStringField(TEXT("itemId"), Bag);
    FBackendInventorySnapshot S; FString Error; FName Reason;
    if (!TestTrue(TEXT("Decode null equipment coordinates"), BackendInventoryJson::ReadSnapshot(BackendCodecTests::Body(J), S, Error))) return false;
    auto* Manager = NewObject<UItemManagerComponent>();
    TestTrue(TEXT("Load equipment without legacy reconstruction"), Manager->Func_LoadBackendSnapshot(S, Reason));
    FBackendInventoryItem Item;
    TestTrue(TEXT("Resolve bag through slot"), Manager->Func_GetBackendEquippedItem(TEXT("Slot.Backpack"), Item));
    TestEqual(TEXT("No duplication or removal from canonical item list"), S.Items.Num(), 7);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBackendCodecMalformedTest, "GridInventory.BackendCodec.Malformed", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBackendCodecMalformedTest::RunTest(const FString&)
{
    auto J = BackendCodecTests::Object(); if (!J.IsValid()) return false;
    FBackendInventorySnapshot S; S.Revision = TEXT("unchanged"); FString Error;
    J->SetStringField(TEXT("revision"), TEXT("9223372036854775808"));
    TestFalse(TEXT("Reject int64 overflow before storing"), BackendInventoryJson::ReadSnapshot(BackendCodecTests::Body(J), S, Error));
    TestEqual(TEXT("Decode failure preserves output"), S.Revision, FString(TEXT("unchanged")));
    J->SetNumberField(TEXT("revision"), 1);
    TestFalse(TEXT("Numeric revision is not the string contract"), BackendInventoryJson::ReadSnapshot(BackendCodecTests::Body(J), S, Error));
    J = BackendCodecTests::Object(); auto Items = J->GetArrayField(TEXT("items")); auto Duplicate = Items[0]; Items.Add(Duplicate); J->SetArrayField(TEXT("items"), Items);
    TestTrue(TEXT("Wire syntax can decode duplicate identities"), BackendInventoryJson::ReadSnapshot(BackendCodecTests::Body(J), S, Error));
    auto* Manager = NewObject<UItemManagerComponent>(); FName Reason;
    TestFalse(TEXT("State validation rejects duplicate identities"), Manager->Func_LoadBackendSnapshot(S, Reason));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBackendCommandWireTest, "GridInventory.BackendCodec.CommandWire", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBackendCommandWireTest::RunTest(const FString&)
{
    FBackendInventoryCommand C; C.RequestId = FGuid::NewGuid(); C.ItemId = FGuid::NewGuid(); C.Operation = EBackendInventoryOperation::Equip;
    C.Source.Type = EBackendInventoryLocationType::Grid; C.Source.ContainerId = FGuid::NewGuid(); C.Source.GridIndex = 0;
    C.Destination.Type = EBackendInventoryLocationType::EquipmentSlot; C.Destination.SlotTag = TEXT("Slot.Helmet");
    C.DefinitionVersion = TEXT("sha256:fixture"); FBackendScopeRevision R; R.ScopeId = TEXT("persistent:self"); R.Revision = TEXT("9007199254740993"); C.ExpectedRevisions.Add(R);
    FString Body, Error;
    if (!TestTrue(TEXT("Write exact command contract"), BackendInventoryJson::WriteCommand(C, Body, Error))) return false;
    TSharedPtr<FJsonObject> J; FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Body), J);
    TestEqual(TEXT("String enum"), J->GetStringField(TEXT("operation")), FString(TEXT("Equip")));
    TestTrue(TEXT("Null root container on equipment destination"), J->GetObjectField(TEXT("destination"))->HasTypedField<EJson::Null>(TEXT("containerId")));
    TestFalse(TEXT("Presence flag never leaks into request"), J->HasField(TEXT("hasQuantity")));
    TestFalse(TEXT("Absent quantity stays absent"), J->HasField(TEXT("quantity")));
    TestEqual(TEXT("Revision precision preserved"), J->GetArrayField(TEXT("expectedRevisions"))[0]->AsObject()->GetStringField(TEXT("revision")), R.Revision);
    C.Source.Type = EBackendInventoryLocationType::Unplaced;
    TestFalse(TEXT("Unplaced cannot be serialized as equipment"), BackendInventoryJson::WriteCommand(C, Body, Error));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBackendResultWireTest, "GridInventory.BackendCodec.ResultWire", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBackendResultWireTest::RunTest(const FString&)
{
    const FString Body = TEXT("{\"requestId\":\"11111111-1111-4111-8111-111111111111\",\"status\":\"Rejected\",\"errorCode\":\"OutOfBounds\",\"retryable\":false,\"baseRevisions\":[],\"newRevisions\":[],\"delta\":null}");
    FBackendInventoryOperationResult R; FString Error;
    TestTrue(TEXT("Read rejection with null delta"), BackendInventoryJson::ReadResult(Body, R, Error));
    TestTrue(TEXT("Error presence retained"), R.bHasErrorCode && R.ErrorCode == TEXT("OutOfBounds") && !R.bHasDelta);
    FString Invalid = Body.Replace(TEXT("Rejected"), TEXT("Applied"));
    TestFalse(TEXT("Applied without delta is not accepted"), BackendInventoryJson::ReadResult(Invalid, R, Error));
    TestEqual(TEXT("Invalid result preserves previous output"), R.Status, FString(TEXT("Rejected")));
    return true;
}
#endif
