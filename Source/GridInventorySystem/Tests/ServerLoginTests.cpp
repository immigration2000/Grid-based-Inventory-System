#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Engine/GameInstance.h"
#include "Subsystem/Subsystem_Server.h"
#include "InventoryTestTypes.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FServerLoginInputTest, "GridInventory.Server.LoginInput",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FServerLoginInputTest::RunTest(const FString&)
{
    const TStrongObjectPtr<UGameInstance> GameInstance(NewObject<UGameInstance>());
    const TStrongObjectPtr<USubsystem_Server> Server(NewObject<USubsystem_Server>(GameInstance.Get()));
    const TStrongObjectPtr<UServerLoginTestObserver> Observer(NewObject<UServerLoginTestObserver>());
    Server->OnLoginCompleted.AddDynamic(Observer.Get(), &UServerLoginTestObserver::LoginCompleted);
    Server->OnPlayerDataCompleted.AddDynamic(Observer.Get(), &UServerLoginTestObserver::PlayerDataCompleted);
    TestFalse(TEXT("Empty ID does not start a request"), Server->LoginRequest(TEXT("  "), TEXT("1234")));
    TestEqual(TEXT("Missing ID is reported"), Server->GetLastError(), FString(TEXT("MissingCredentials")));
    TestFalse(TEXT("Empty password does not start a request"), Server->LoginRequest(TEXT("demo"), TEXT("")));
    TestFalse(TEXT("Rejected input leaves no request in flight"), Server->IsRequestInFlight());
    TestEqual(TEXT("Rejected input has no completion"), Observer->LoginCount, 0);
    TestFalse(TEXT("Logged-out data request is rejected"), Server->PlayerDataRequest());
    TestEqual(TEXT("No data completion for rejected requests"), Observer->PlayerDataCount, 0);
    TestFalse(TEXT("Logged-out cache is not ready"), Server->HasPlayerData());
    TestEqual(TEXT("Logged-out getter returns empty data"), Server->GetPlayerData().SchemaVersion, 0);
    FPlayerData Inventory;
    Inventory.UserID = TEXT("old account");
    TestFalse(TEXT("Logged-out inventory getter returns false"), Server->GetInventoryPlayerData(Inventory));
    TestTrue(TEXT("Logged-out inventory getter clears old output"), Inventory.UserID.IsEmpty());
    TestFalse(TEXT("Logged-out logout is rejected"), Server->LogoutRequest());
    static_cast<UGameInstanceSubsystem*>(Server.Get())->Deinitialize();
    return true;
}

namespace
{
class FServerPlayerDataLiveCommand : public IAutomationLatentCommand
{
    FAutomationTestBase* Test;
    TStrongObjectPtr<UGameInstance> GameInstance;
    TStrongObjectPtr<USubsystem_Server> Server;
    TStrongObjectPtr<UServerLoginTestObserver> Observer;
    double Started = FPlatformTime::Seconds();
    int32 Stage = 0;
    FGuid FirstPlayer;
    FString FirstRevision;

public:
    FServerPlayerDataLiveCommand(FAutomationTestBase* InTest)
        : Test(InTest), GameInstance(NewObject<UGameInstance>()),
          Server(NewObject<USubsystem_Server>(GameInstance.Get())), Observer(NewObject<UServerLoginTestObserver>())
    {
        Server->OnLoginCompleted.AddDynamic(Observer.Get(), &UServerLoginTestObserver::LoginCompleted);
        Server->OnLogoutCompleted.AddDynamic(Observer.Get(), &UServerLoginTestObserver::LogoutCompleted);
        Server->OnPlayerDataCompleted.AddDynamic(Observer.Get(), &UServerLoginTestObserver::PlayerDataCompleted);
        Test->TestTrue(TEXT("Bad-password HTTP request starts"), Server->LoginRequest(TEXT("demo"), TEXT("wrong-test-password")));
        Test->TestEqual(TEXT("HTTP start is not completed authentication"), Observer->LoginCount, 0);
    }

    ~FServerPlayerDataLiveCommand()
    {
        static_cast<UGameInstanceSubsystem*>(Server.Get())->Deinitialize();
    }

    virtual bool Update() override
    {
        if (FPlatformTime::Seconds() - Started > 45)
        { Test->AddError(TEXT("Server flow timed out: ") + Server->GetLastError()); return true; }
        if (Server->IsRequestInFlight()) return false;
        switch (Stage)
        {
        case 0:
            if (!Test->TestEqual(TEXT("Wrong password completes once"), Observer->LoginCount, 1)) return true;
            Test->TestFalse(TEXT("Wrong password has no session"), Server->IsLoggedIn());
            Test->TestEqual(TEXT("Server error survives transport"), Observer->LastError, FString(TEXT("InvalidCredentials")));
            if (!Test->TestTrue(TEXT("Correct-password request starts"), Server->LoginRequest(TEXT("demo"), TEXT("1234")))) return true;
            Test->TestFalse(TEXT("Duplicate login is rejected"), Server->LoginRequest(TEXT("demo2"), TEXT("1234")));
            Test->TestTrue(TEXT("Original request remains in flight"), Server->IsRequestInFlight());
            Stage = 1; return false;
        case 1:
            if (!Test->TestTrue(TEXT("Authentication succeeds"), Server->IsLoggedIn() && Observer->bLastSuccess)) return true;
            Test->TestFalse(TEXT("Login does not implicitly fetch player data"), Server->HasPlayerData());
            if (!Test->TestTrue(TEXT("Authenticated data request starts"), Server->PlayerDataRequest())) return true;
            Test->TestFalse(TEXT("Duplicate data request is rejected"), Server->PlayerDataRequest());
            Test->TestEqual(TEXT("Rejected duplicate has no data event"), Observer->PlayerDataCount, 0);
            Stage = 2; return false;
        case 2:
        {
            if (!Test->TestTrue(TEXT("Player data arrives once and cache is ready"), Observer->bLastSuccess
                && Observer->PlayerDataCount == 1 && Server->HasPlayerData())) return true;
            const FServerPlayerData Data = Server->GetPlayerData();
            FirstPlayer = Data.Profile.PlayerId;
            FirstRevision = Data.Inventory.Revision;
            Test->TestTrue(TEXT("Profile and schema are valid"), Data.SchemaVersion == 1 && FirstPlayer.IsValid());
            Test->TestTrue(TEXT("Inventory has server metadata"), !FirstRevision.IsEmpty() && !Data.Inventory.DefinitionVersion.IsEmpty());
            Test->TestTrue(TEXT("Runtime describes this authenticated session"), Data.Runtime.Login.bIsLoggedIn);
            Test->TestTrue(TEXT("Completion payload matches the committed cache"), Observer->PlayerData.Profile.PlayerId == FirstPlayer);
            FPlayerData Legacy;
            Test->TestTrue(TEXT("Existing inventory UI adapter is available"), Server->GetInventoryPlayerData(Legacy));
            Test->TestEqual(TEXT("Adapter uses login ID, not nickname"), Legacy.UserID, FString(TEXT("demo")));
            Test->TestEqual(TEXT("Adapter includes profile level"), Legacy.Level, Data.Profile.Level);
            Test->TestEqual(TEXT("Adapter includes facility levels"), Legacy.BlackSiteLevels.StashLevel, Data.BlackSite.StashLevel);
            if (!Test->TestTrue(TEXT("Refresh starts without logging in again"), Server->PlayerDataRequest())) return true;
            Stage = 3; return false;
        }
        case 3:
            if (!Test->TestTrue(TEXT("Refresh preserves session and completes once"), Observer->bLastSuccess
                && Observer->PlayerDataCount == 2 && Server->IsLoggedIn())) return true;
            Test->TestEqual(TEXT("Read-only refresh preserves revision"), Server->GetPlayerData().Inventory.Revision, FirstRevision);
            if (!Test->TestTrue(TEXT("Logout starts"), Server->LogoutRequest())) return true;
            Stage = 4; return false;
        case 4:
            Test->TestTrue(TEXT("Logout clears session and cache"), Observer->bLastSuccess && Observer->LogoutCount == 1
                && !Server->IsLoggedIn() && !Server->HasPlayerData() && Server->GetPlayerData().SchemaVersion == 0);
            if (!Test->TestTrue(TEXT("Second account login starts"), Server->LoginRequest(TEXT("demo2"), TEXT("1234")))) return true;
            Stage = 5; return false;
        case 5:
            if (!Test->TestTrue(TEXT("Second account authenticates without old cache"), Server->IsLoggedIn() && !Server->HasPlayerData())) return true;
            if (!Test->TestTrue(TEXT("Second account data request starts"), Server->PlayerDataRequest())) return true;
            Stage = 6; return false;
        case 6:
            if (!Test->TestTrue(TEXT("Second account data succeeds"), Observer->bLastSuccess && Server->HasPlayerData())) return true;
            Test->TestTrue(TEXT("Data belongs to the second account"), Server->GetPlayerData().Profile.PlayerId != FirstPlayer);
            {
                FPlayerData Legacy;
                Server->GetInventoryPlayerData(Legacy);
                Test->TestEqual(TEXT("Adapter does not leak the first account ID"), Legacy.UserID, FString(TEXT("demo2")));
            }
            if (!Test->TestTrue(TEXT("Second logout starts"), Server->LogoutRequest())) return true;
            Stage = 7; return false;
        default:
            Test->TestTrue(TEXT("Both sessions are logged out and all data is cleared"), Observer->bLastSuccess
                && Observer->LogoutCount == 2 && !Server->IsLoggedIn() && !Server->HasPlayerData());
            return true;
        }
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FServerPlayerDataLiveTest, "GridInventory.Server.PlayerDataLive",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FServerPlayerDataLiveTest::RunTest(const FString&)
{
    FString BaseUrl;
    if (!FParse::Value(FCommandLine::Get(), TEXT("ServerLoginTestBaseUrl="), BaseUrl))
    {
        AddInfo(TEXT("Live flow requires -ServerLoginTestBaseUrl=http://127.0.0.1:5099/api"));
        return true;
    }
    if (!TestEqual(TEXT("Use the project's fixed API address"), BaseUrl, FString(TEXT("http://127.0.0.1:5099/api")))) return false;
    ADD_LATENT_AUTOMATION_COMMAND(FServerPlayerDataLiveCommand(this));
    return true;
}

#endif
