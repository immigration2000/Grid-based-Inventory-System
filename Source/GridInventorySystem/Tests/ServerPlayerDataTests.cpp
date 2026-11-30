#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Data/JsonHelper.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
const FGuid FixturePlayerId(0x11111111, 0x11114111, 0x81111111, 0x11111111);

TSharedPtr<FJsonObject> PlayerFixture()
{
    FString InventoryBody;
    TSharedPtr<FJsonObject> Inventory, Json;
    if (!FFileHelper::LoadFileToString(InventoryBody, *FPaths::Combine(FPaths::ProjectDir(), TEXT("Fixtures/InventorySnapshot.V1.json")))
        || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(InventoryBody), Inventory)) return nullptr;
    const FString Body = TEXT(R"({
        "schemaVersion":1,
        "profile":{"playerId":"11111111-1111-4111-8111-111111111111","nickname":"Nickname","level":5,
            "experience":"9223372036854775807","avatarId":null,"dogtagImageId":null},
        "blackSite":{"stashLevel":2,"commandCenterLevel":3,"trainingCenterLevel":4,
            "firingRangeLevel":5,"divingCenterLevel":6,"collectionRoomLevel":7,"decontaminationRoomLevel":8},
        "crafting":[],
        "runtime":{"login":{"isLoggedIn":true,"loggedInAt":"2026-11-27T00:00:00Z",
            "expiresAt":"2026-11-27T08:00:00Z","lastSeenAt":"2026-11-27T01:00:00Z"},
            "currentPartyId":null,"matching":{"status":"Idle","reservation":null},
            "raid":{"status":"None","raidId":null}}
    })");
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Body), Json)) return nullptr;
    Json->SetObjectField(TEXT("inventory"), Inventory);
    return Json;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FServerPlayerDataSnapshotTest, "GridInventory.Server.PlayerDataSnapshot",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FServerPlayerDataSnapshotTest::RunTest(const FString&)
{
    auto Json = PlayerFixture();
    if (!TestTrue(TEXT("Load inventory-backed player fixture"), Json.IsValid())) return false;
    FServerPlayerData Data;
    FPlayerData Legacy;
    if (!TestTrue(TEXT("Read the complete aggregate"), UJsonHelper::MakePlayerDataFromServer(Json, TEXT("demo"), FixturePlayerId, Data, Legacy))) return false;
    TestEqual(TEXT("Preserve int64 without floating-point rounding"), Data.Profile.Experience, FString(TEXT("9223372036854775807")));
    TestTrue(TEXT("Null images and party are represented as empty values"), Data.Profile.AvatarId.IsEmpty()
        && Data.Profile.DogtagImageId.IsEmpty() && !Data.Runtime.CurrentPartyId.IsValid());
    TestTrue(TEXT("Idle has no reservation or raid"), Data.Runtime.Matching.Status == EServerMatchingStatus::Idle
        && !Data.Runtime.Matching.Reservation.EntryId.IsValid() && Data.Runtime.Raid.Status == EServerRaidStatus::None);
    TestEqual(TEXT("Keep all inventory items"), Data.Inventory.Items.Num(), 7);
    TestEqual(TEXT("Keep all containers"), Data.Inventory.Containers.Num(), 2);
    TestEqual(TEXT("Keep empty equipment slots"), Data.Inventory.Slots.Num(), 10);
    const auto* Main = Data.Inventory.Containers.FindByPredicate([](const FServerInventoryContainer& Container) { return !Container.OwnerItemId.IsValid(); });
    TestTrue(TEXT("Keep server access and grid geometry"), Main && Main->bIsAccessible && Main->Grids.Num() == 1 && Main->Grids[0] == FIntPoint(9, 35));
    TestEqual(TEXT("Map profile level to the existing UI"), Legacy.Level, 5);
    TestEqual(TEXT("Map facility levels to the existing UI"), Legacy.BlackSiteLevels.DecontaminationRoomLevel, 8);
    TestEqual(TEXT("Login ID is independent of nickname"), Legacy.UserID, FString(TEXT("demo")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FServerPlayerDataRuntimeTest, "GridInventory.Server.PlayerDataRuntime",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FServerPlayerDataRuntimeTest::RunTest(const FString&)
{
    auto Json = PlayerFixture();
    if (!TestTrue(TEXT("Load fixture"), Json.IsValid())) return false;
    TSharedPtr<FJsonObject> Job, Reservation;
    FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(FString(TEXT(R"({"jobId":"22222222-2222-4222-8222-222222222222",
        "facilityId":"craft","recipeId":"recipe","quantity":2,"startedAt":"2026-11-27T09:00:00+09:00",
        "completesAt":"2026-11-27T10:00:00+09:00","status":"ReadyToClaim"})"))), Job);
    Json->SetArrayField(TEXT("crafting"), { MakeShared<FJsonValueObject>(Job) });
    FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(FString(TEXT(R"({"raidId":"33333333-3333-4333-8333-333333333333",
        "entryId":"44444444-4444-4444-8444-444444444444","mapId":"beacon","status":"Reserved","createdAt":"2026-11-27T00:00:00Z"})"))), Reservation);
    auto Runtime = Json->GetObjectField(TEXT("runtime"));
    Runtime->SetStringField(TEXT("currentPartyId"), TEXT("55555555-5555-4555-8555-555555555555"));
    Runtime->GetObjectField(TEXT("matching"))->SetStringField(TEXT("status"), TEXT("Matching"));
    Runtime->GetObjectField(TEXT("matching"))->SetObjectField(TEXT("reservation"), Reservation);
    Runtime->GetObjectField(TEXT("raid"))->SetStringField(TEXT("status"), TEXT("Joining"));
    Runtime->GetObjectField(TEXT("raid"))->SetStringField(TEXT("raidId"), TEXT("33333333-3333-4333-8333-333333333333"));
    FServerPlayerData Data;
    FPlayerData Legacy;
    if (!TestTrue(TEXT("Read nonempty crafting and runtime"), UJsonHelper::MakePlayerDataFromServer(Json, TEXT("demo"), FixturePlayerId, Data, Legacy))) return false;
    TestTrue(TEXT("Keep crafting status and quantity"), Data.Crafting.Num() == 1 && Data.Crafting[0].Quantity == 2
        && Data.Crafting[0].Status == EServerCraftingStatus::ReadyToClaim);
    TestEqual(TEXT("ISO offset is converted to UTC"), Data.Crafting[0].StartedAt, FDateTime(2026, 11, 27, 0, 0));
    TestTrue(TEXT("Keep party, reservation and raid state"), Data.Runtime.CurrentPartyId.IsValid()
        && Data.Runtime.Matching.Status == EServerMatchingStatus::Matching
        && Data.Runtime.Matching.Reservation.MapId == TEXT("beacon") && Data.Runtime.Raid.Status == EServerRaidStatus::Joining);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FServerPlayerDataInvalidTest, "GridInventory.Server.PlayerDataInvalid",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FServerPlayerDataInvalidTest::RunTest(const FString&)
{
    FServerPlayerData Data;
    Data.Profile.Nickname = TEXT("last valid snapshot");
    FPlayerData Legacy;
    Legacy.UserID = TEXT("unchanged");
    auto Reject = [this, &Data, &Legacy](const TSharedPtr<FJsonObject>& Json, const TCHAR* Message)
    {
        TestFalse(Message, UJsonHelper::MakePlayerDataFromServer(Json, TEXT("demo"), FixturePlayerId, Data, Legacy));
        TestEqual(TEXT("Invalid input cannot partially overwrite profile"), Data.Profile.Nickname, FString(TEXT("last valid snapshot")));
        TestEqual(TEXT("Invalid input cannot partially overwrite inventory"), Legacy.UserID, FString(TEXT("unchanged")));
    };
    auto Json = PlayerFixture();
    if (!TestTrue(TEXT("Load fixture"), Json.IsValid())) return false;
    Json->SetNumberField(TEXT("schemaVersion"), 2);
    Reject(Json, TEXT("Reject unsupported schema"));
    Json = PlayerFixture();
    Json->GetObjectField(TEXT("profile"))->SetStringField(TEXT("playerId"), TEXT("99999999-9999-4999-8999-999999999999"));
    Reject(Json, TEXT("Reject a different account's response"));
    Json = PlayerFixture();
    Json->GetObjectField(TEXT("profile"))->SetStringField(TEXT("experience"), TEXT("9223372036854775808"));
    Reject(Json, TEXT("Reject int64 overflow"));
    Json = PlayerFixture();
    Json->GetObjectField(TEXT("profile"))->SetNumberField(TEXT("level"), 1.5);
    Reject(Json, TEXT("Reject fractional progression values"));
    Json = PlayerFixture();
    Json->RemoveField(TEXT("runtime"));
    Reject(Json, TEXT("Reject missing required sections"));
    Json = PlayerFixture();
    Json->GetObjectField(TEXT("runtime"))->GetObjectField(TEXT("matching"))->SetStringField(TEXT("status"), TEXT("Unknown"));
    Reject(Json, TEXT("Reject unknown runtime states"));
    Json = PlayerFixture();
    Json->GetObjectField(TEXT("inventory"))->GetArrayField(TEXT("containers"))[0]->AsObject()->SetStringField(TEXT("isAccessible"), TEXT("yes"));
    Reject(Json, TEXT("Reject malformed inventory metadata"));
    return true;
}

#endif
