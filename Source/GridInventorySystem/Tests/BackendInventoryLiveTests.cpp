#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Engine/GameInstance.h"
#include "Subsystem/Subsystem_Network.h"
#include "Components/ItemManagerComponent.h"
#include "UObject/StrongObjectPtr.h"

namespace BackendLiveTests
{
class FFlow : public IAutomationLatentCommand
{
    FAutomationTestBase* Test;
    TStrongObjectPtr<UGameInstance> GI;
    TStrongObjectPtr<USubsystem_Network> Network;
    double Started = FPlatformTime::Seconds();
    int32 Stage = 0;
    FGuid ItemId;
    FBackendInventoryLocation Original, Moved;
    FString MovedRevision;
public:
    FFlow(FAutomationTestBase* InTest, const FString& Url) : Test(InTest), GI(NewObject<UGameInstance>()), Network(NewObject<USubsystem_Network>(GI.Get()))
    { Network->BaseUrl = Url; Login(); }
    ~FFlow() { Network->Deinitialize(); }
    void Login() { FNetLoginRequest R; R.UserID = TEXT("demo"); R.UserPW = TEXT("1234"); Network->TryLogin(R); }
    bool Update() override
    {
        if (FPlatformTime::Seconds() - Started > 90) { Test->AddError(TEXT("Backend inventory flow timed out: ") + Network->LastError); return true; }
        if (Network->bIsRequestInFlight || Network->IsMatchingRequestInFlight()) return false;
        auto* Manager = Network->GetBackendItemManager();
        FBackendInventoryItem Item;
        switch (Stage)
        {
        case 0:
            if (!Test->TestTrue(TEXT("Login loads canonical store without legacy projection"), Network->IsBackendLoggedIn() && Manager->Func_HasBackendSnapshot() && Network->LastLoginResult.StashContainers.IsEmpty())) return true;
            for (const auto& I : Manager->Func_GetBackendSnapshot().Items) if (I.DefinitionId == TEXT("11010006002")) { Item = I; break; }
            if (!Test->TestTrue(TEXT("Seed item found"), Item.ItemId.IsValid())) return true;
            ItemId = Item.ItemId; Original = Item.Location; Moved = Original; Moved.CellPosition = FIntPoint(0, 20);
            if (!Test->TestTrue(TEXT("Move request started"), Network->RequestBackendItemMove(ItemId, Moved).IsValid())) return true;
            Stage = 1; return false;
        case 1:
            if (!Test->TestTrue(TEXT("Move acknowledged by server"), Network->LastBackendOperationResult.Status == TEXT("Applied") && !Network->HasPendingBackendOperation())) return true;
            if (!Test->TestTrue(TEXT("Confirmed delta updates same item"), Manager->Func_GetBackendItem(ItemId, Item) && Item.Location.CellPosition == Moved.CellPosition)) return true;
            MovedRevision = Manager->Func_GetBackendSnapshot().Revision;
            Network->RequestBackendItemMove(ItemId, Moved); Stage = 2; return false;
        case 2:
            if (!Test->TestTrue(TEXT("No-op acknowledged without revision change"), Network->LastBackendOperationResult.Status == TEXT("Applied") && Manager->Func_GetBackendSnapshot().Revision == MovedRevision && !Manager->Func_IsBackendSnapshotRequired())) return true;
            { auto Invalid = Moved; Invalid.CellPosition.X = 999; Network->RequestBackendItemMove(ItemId, Invalid); }
            Stage = 3; return false;
        case 3:
            if (!Test->TestTrue(TEXT("Server rejects invalid placement"), Network->LastBackendOperationResult.Status == TEXT("Rejected") && Network->LastBackendOperationResult.ErrorCode == TEXT("OutOfBounds"))) return true;
            Test->TestTrue(TEXT("Rejected move preserves confirmed location and revision"), Manager->Func_GetBackendItem(ItemId, Item) && Item.Location.CellPosition == Moved.CellPosition && Manager->Func_GetBackendSnapshot().Revision == MovedRevision);
            Network->RefreshBackendInventory(); Stage = 4; return false;
        case 4:
            Test->TestTrue(TEXT("Refetch reads committed location"), Manager->Func_GetBackendItem(ItemId, Item) && Item.Location.CellPosition == Moved.CellPosition);
            Network->LogoutAndSave(nullptr); Stage = 5; return false;
        case 5:
            if (!Test->TestTrue(TEXT("Logout clears canonical inventory and identity"), !Network->IsBackendLoggedIn() && !Manager->Func_HasBackendSnapshot() && !Network->BackendLoginInfo.PlayerId.IsValid())) return true;
            Login(); Stage = 6; return false;
        case 6:
            if (!Test->TestTrue(TEXT("Re-login restores committed state"), Network->IsBackendLoggedIn() && Manager->Func_GetBackendItem(ItemId, Item) && Item.Location.CellPosition == Moved.CellPosition)) return true;
            Network->RequestBackendItemMove(ItemId, Original); Stage = 7; return false;
        case 7:
            if (!Test->TestTrue(TEXT("Move back applied"), Network->LastBackendOperationResult.Status == TEXT("Applied") && Manager->Func_GetBackendItem(ItemId, Item) && Item.Location.CellPosition == Original.CellPosition)) return true;
            Network->LogoutAndSave(nullptr); Stage = 8; return false;
        default:
            Test->TestTrue(TEXT("Final logout completed"), !Network->IsBackendLoggedIn() && Network->InventoryVersion == 0 && Network->LastError.IsEmpty()); return true;
        }
    }
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBackendTransportLiveTest, "GridInventory.Network.BackendInventoryLive", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBackendTransportLiveTest::RunTest(const FString&)
{
    FString Url;
    if (!FParse::Value(FCommandLine::Get(), TEXT("MatchingTestBaseUrl="), Url))
    { AddInfo(TEXT("Live test requires an isolated API URL through -MatchingTestBaseUrl.")); return true; }
    ADD_LATENT_AUTOMATION_COMMAND(BackendLiveTests::FFlow(this, Url)); return true;
}
#endif
