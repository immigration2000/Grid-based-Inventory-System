#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Engine/GameInstance.h"
#include "InventoryTestTypes.h"
#include "Subsystem/Subsystem_Network.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
class FMatchingLiveCommand : public IAutomationLatentCommand
{
    FAutomationTestBase* Test;
    TStrongObjectPtr<UGameInstance> GameInstance;
    TStrongObjectPtr<USubsystem_Network> Network;
    TStrongObjectPtr<UMatchingStateTestObserver> Observer;
    double Started = FPlatformTime::Seconds();
    int32 Stage = 0;
    FGuid FirstEntry;
    int32 EventsBeforeRefresh = 0;
public:
    FMatchingLiveCommand(FAutomationTestBase* InTest, const FString& BaseUrl)
        : Test(InTest), GameInstance(NewObject<UGameInstance>()),
          Network(NewObject<USubsystem_Network>(GameInstance.Get())),
          Observer(NewObject<UMatchingStateTestObserver>())
    {
        Network->BaseUrl = BaseUrl;
        Network->OnMatchingStateChanged.AddDynamic(Observer.Get(), &UMatchingStateTestObserver::Changed);
        FNetLoginRequest Request; Request.UserID = TEXT("demo"); Request.UserPW = TEXT("1234");
        Network->TryLogin(Request);
    }
    ~FMatchingLiveCommand() { Network->Deinitialize(); }
    virtual bool Update() override
    {
        if (FPlatformTime::Seconds() - Started > 60)
        { Test->AddError(TEXT("Live matching flow timed out: ") + Network->LastMatchingError + TEXT(" / ") + Network->LastError); return true; }
        if (Network->bIsRequestInFlight || Network->IsMatchingRequestInFlight()) return false;
        if (!Network->LastMatchingError.IsEmpty() || !Network->LastError.IsEmpty())
        { Test->AddError(TEXT("Live matching flow failed: ") + Network->LastMatchingError + TEXT(" / ") + Network->LastError); return true; }
        switch (Stage)
        {
        case 0:
            if (!Test->TestTrue(TEXT("v1 login and snapshot completed"), Network->InventoryVersion > 0)) return true;
            if (!Test->TestTrue(TEXT("Test account starts idle"), Network->MatchingState == EMatchingState::Idle)) return true;
            Test->TestTrue(TEXT("Initial server Idle is announced once"), Network->bHasMatchingStatus
                && Observer->Count == 1 && Observer->State == EMatchingState::Idle && !Observer->EntryId.IsValid());
            Network->StartMatching(TEXT("beacon"));
            Network->CancelMatching(); // Deliberately cancel before the reserve POST response.
            Test->TestTrue(TEXT("Immediate cancel preserves pending start"), Network->MatchingState == EMatchingState::Canceling);
            Stage = 1; return false;
        case 1:
            if (!Test->TestTrue(TEXT("Pending start is resolved then cancelled"), Network->MatchingState == EMatchingState::Idle
                && Network->CurrentMatching.Status == TEXT("Cancelled"))) return true;
            FirstEntry = Network->CurrentMatching.EntryId;
            Network->StartMatching(TEXT("beacon")); Stage = 2; return false;
        case 2:
            if (!Test->TestTrue(TEXT("Successful reserve enters Matching"), Network->MatchingState == EMatchingState::Matching
                && Network->CurrentMatching.Status == TEXT("Reserved"))) return true;
            Test->TestTrue(TEXT("New intent creates a new entry"), Network->CurrentMatching.EntryId != FirstEntry);
            Test->TestEqual(TEXT("Server map ID survives transport"), Network->CurrentMatching.MapId, FString(TEXT("beacon")));
            Test->TestTrue(TEXT("Delegate carries the cached server reservation"), Observer->State == EMatchingState::Matching
                && Observer->EntryId == Network->CurrentMatching.EntryId);
            EventsBeforeRefresh = Observer->Count;
            Network->RefreshMatchingStatus(); Stage = 3; return false;
        case 3:
            Test->TestTrue(TEXT("Status polling preserves authoritative Matching"), Network->MatchingState == EMatchingState::Matching);
            Test->TestEqual(TEXT("Identical server status does not duplicate the event"), Observer->Count, EventsBeforeRefresh);
            Network->CancelMatching(); Stage = 4; return false;
        case 4:
            Test->TestTrue(TEXT("Cancel returns Idle only after server acknowledgement"), Network->MatchingState == EMatchingState::Idle
                && Network->CurrentMatching.Status == TEXT("Cancelled"));
            Test->TestTrue(TEXT("Cancel event includes the acknowledged entry"), Observer->State == EMatchingState::Idle
                && Observer->EntryId == Network->CurrentMatching.EntryId);
            Network->LogoutAndSave(nullptr); Stage = 5; return false;
        default:
            Test->TestEqual(TEXT("Matching cleanup permits v1 logout"), Network->InventoryVersion, static_cast<int64>(0));
            Test->TestTrue(TEXT("Logout clears and publishes the reset"), !Network->bHasMatchingStatus
                && !Network->CurrentMatching.EntryId.IsValid() && !Observer->EntryId.IsValid());
            return true;
        }
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMatchingLiveTest, "GridInventory.Network.MatchingLive",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMatchingLiveTest::RunTest(const FString&)
{
    FString BaseUrl;
    if (!FParse::Value(FCommandLine::Get(), TEXT("MatchingTestBaseUrl="), BaseUrl))
    {
        AddInfo(TEXT("Live test not requested. Pass -MatchingTestBaseUrl=http://127.0.0.1:5099/api to exercise the real server."));
        return true;
    }
    ADD_LATENT_AUTOMATION_COMMAND(FMatchingLiveCommand(this, BaseUrl));
    return true;
}
#endif
