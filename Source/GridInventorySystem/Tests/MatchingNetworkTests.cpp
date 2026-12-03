#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Engine/GameInstance.h"
#include "InventoryTestTypes.h"
#include "Subsystem/Subsystem_Network.h"
#include "UObject/StrongObjectPtr.h"
#include "Components/ItemManagerComponent.h"
#include "Dom/JsonObject.h"
#include "JsonObjectConverter.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonWriter.h"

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
            Network->StartMatching(TEXT("beacon")); Stage = 5; return false;
        case 5:
            if (!Test->TestTrue(TEXT("The account is waiting before logout"), Network->MatchingState == EMatchingState::Matching)) return true;
            Network->LogoutAndSave(nullptr); Stage = 6; return false;
        case 6:
        {
            if (!Test->TestTrue(TEXT("Logout clears local authorization and matching"), !Network->IsBackendLoggedIn()
                && Network->MatchingState == EMatchingState::Idle)) return true;
            FNetLoginRequest Request; Request.UserID = TEXT("demo"); Request.UserPW = TEXT("1234");
            Network->TryLogin(Request); Stage = 7; return false;
        }
        case 7:
            if (!Test->TestTrue(TEXT("Relogin after logout starts Idle without a recovered active reservation"),
                Network->IsBackendLoggedIn() && Network->MatchingState == EMatchingState::Idle
                && !Network->CurrentMatching.EntryId.IsValid())) return true;
            Network->LogoutAndSave(nullptr); Stage = 8; return false;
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMatchingEntryStateTest, "GridInventory.Network.MatchingEntryState",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMatchingEntryStateTest::RunTest(const FString&)
{
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>());
    TStrongObjectPtr<USubsystem_Network> Network(NewObject<USubsystem_Network>(Instance.Get()));
    TStrongObjectPtr<UMatchingStateTestObserver> Observer(NewObject<UMatchingStateTestObserver>());
    Observer->Network = Network.Get();
    Network->OnMatchingStateChanged.AddDynamic(Observer.Get(), &UMatchingStateTestObserver::Changed);
    Network->OnMatchingReady.AddDynamic(Observer.Get(), &UMatchingStateTestObserver::Ready);
    const FGuid Self = FGuid::NewGuid(), Peer = FGuid::NewGuid(), Third = FGuid::NewGuid(), Match = FGuid::NewGuid();
    Network->BackendLoginInfo.PlayerId = Self;
    auto Body = [&](const FString& Status, const FGuid& MatchId, const FGuid& Host, const TArray<FGuid>& Players)
    {
        auto Json = MakeShared<FJsonObject>(); auto Reservation = MakeShared<FJsonObject>();
        Reservation->SetStringField(TEXT("raidId"), Self.ToString(EGuidFormats::DigitsWithHyphens));
        Reservation->SetStringField(TEXT("entryId"), Peer.ToString(EGuidFormats::DigitsWithHyphens));
        Reservation->SetStringField(TEXT("mapId"), TEXT("beacon")); Reservation->SetStringField(TEXT("status"), TEXT("Reserved"));
        Reservation->SetStringField(TEXT("createdAt"), TEXT("2026-12-02T00:00:00Z"));
        Json->SetStringField(TEXT("status"), Status); Json->SetObjectField(TEXT("reservation"), Reservation);
        if (Status == TEXT("Waiting")) Json->SetField(TEXT("match"), MakeShared<FJsonValueNull>());
        else
        {
            auto Assignment = MakeShared<FJsonObject>();
            Assignment->SetStringField(TEXT("matchId"), MatchId.ToString(EGuidFormats::DigitsWithHyphens));
            Assignment->SetStringField(TEXT("hostPlayerId"), Host.ToString(EGuidFormats::DigitsWithHyphens));
            Assignment->SetStringField(TEXT("createdAt"), TEXT("2026-12-02T00:00:01Z"));
            TArray<TSharedPtr<FJsonValue>> Ids;
            for (const FGuid& Id : Players) Ids.Add(MakeShared<FJsonValueString>(Id.ToString(EGuidFormats::DigitsWithHyphens)));
            Assignment->SetArrayField(TEXT("playerIds"), Ids); Json->SetObjectField(TEXT("match"), Assignment);
        }
        FString Result; FJsonSerializer::Serialize(Json, TJsonWriterFactory<>::Create(&Result)); return Result;
    };
    FMatchingGameEntry Entry;
    TestTrue(TEXT("Waiting response is accepted"), Network->ApplyListenMatchingStatus(Body(TEXT("Waiting"), Match, Self, {})));
    TestFalse(TEXT("Waiting cannot expose an entry"), Network->GetMatchingGameEntry(Entry));
    TestEqual(TEXT("Waiting never announces travel"), Observer->ReadyCount, 0);
    TestFalse(TEXT("Duplicate player ids are rejected"), Network->ApplyListenMatchingStatus(Body(TEXT("Ready"), Match, Self, {Self, Peer, Peer})));
    TestFalse(TEXT("A trio excluding this account is rejected"), Network->ApplyListenMatchingStatus(Body(TEXT("Ready"), Match, Peer, {Peer, Third, FGuid::NewGuid()})));
    TestFalse(TEXT("Host outside the trio is rejected"), Network->ApplyListenMatchingStatus(Body(TEXT("Ready"), Match, FGuid::NewGuid(), {Self, Peer, Third})));
    TestFalse(TEXT("Unknown server status is rejected"), Network->ApplyListenMatchingStatus(Body(TEXT("Matched"), Match, Self, {Self, Peer, Third})));
    TestEqual(TEXT("Malformed assignments never announce travel"), Observer->ReadyCount, 0);
    const FString Ready = Body(TEXT("Ready"), Match, Self, {Self, Peer, Third});
    TestTrue(TEXT("Login can recover a previous assignment"), Network->ApplyListenMatchingStatus(Ready));
    TestTrue(TEXT("Recovered assignment stays available for inspection"), Network->GetMatchingGameEntry(Entry));
    TestEqual(TEXT("A bound listener cannot enter a recovered assignment without a new Ready click"), Observer->ReadyCount, 0);
    Network->MatchingStartRequestId = FGuid::NewGuid();
    TestTrue(TEXT("A complete server trio is accepted"), Network->ApplyListenMatchingStatus(Ready));
    TestTrue(TEXT("Entry is readable synchronously from the delegate"), Observer->bReadyCacheVisible);
    TestTrue(TEXT("Host role comes from the logged-in player id"), Observer->GameEntry.bIsHost);
    TestEqual(TEXT("Payload includes all three players"), Observer->GameEntry.PlayerIds.Num(), 3);
    TestTrue(TEXT("Payload includes match id and map id"), Observer->GameEntry.MatchId == Match && Observer->GameEntry.MapId == TEXT("beacon"));
    const int32 StateEvents = Observer->Count;
    Network->ApplyListenMatchingStatus(Ready); Network->ApplyListenMatchingStatus(Ready);
    TestEqual(TEXT("Repeated Ready emits only once"), Observer->ReadyCount, 1);
    TestEqual(TEXT("Repeated Ready does not repeat state events"), Observer->Count, StateEvents);
    Network->bCancelMatchingPending = true;
    Network->ApplyMatchingState(EMatchingState::Canceling, Network->CurrentMatching, true);
    Network->ApplyListenMatchingStatus(Ready);
    TestFalse(TEXT("Cancellation immediately hides cached entry"), Network->GetMatchingGameEntry(Entry));
    TestEqual(TEXT("Ready arriving during cancellation cannot announce travel"), Observer->ReadyCount, 1);
    // Missing credentials force a synchronous local reset, without issuing any HTTP request.
    Network->ResetMatchingClient(false); Network->BackendLoginInfo.PlayerId = Self; Observer->bLoginOnMatched = true;
    Network->MatchingStartRequestId = FGuid::NewGuid();
    Network->ApplyListenMatchingStatus(Body(TEXT("Ready"), FGuid::NewGuid(), Peer, {Self, Peer, Third}));
    TestEqual(TEXT("A reset from the state delegate suppresses the stale ready event"), Observer->ReadyCount, 1);
    TestFalse(TEXT("Reset removes the assignment cache"), Network->GetMatchingGameEntry(Entry));
    Observer->bLoginOnMatched = false; Network->BackendLoginInfo.PlayerId = Self;
    Network->MatchingStartRequestId = FGuid::NewGuid();
    Network->ApplyListenMatchingStatus(Body(TEXT("Ready"), FGuid::NewGuid(), Peer, {Self, Peer, Third}));
    TestEqual(TEXT("A different match can announce a new entry"), Observer->ReadyCount, 2);
    TestFalse(TEXT("Non-host role is reported correctly"), Observer->GameEntry.bIsHost);
    Network->ResetMatchingClient(false); Network->BackendLoginInfo.PlayerId = Self;
    Network->OnMatchingReady.RemoveDynamic(Observer.Get(), &UMatchingStateTestObserver::Ready);
    const FString RecoveredReady = Body(TEXT("Ready"), FGuid::NewGuid(), Peer, {Self, Peer, Third});
    Network->ApplyListenMatchingStatus(RecoveredReady);
    TestTrue(TEXT("Ready recovered before BP binds remains readable"), Network->GetMatchingGameEntry(Entry));
    TestEqual(TEXT("An unbound event does not consume the one-time notification"), Observer->ReadyCount, 2);
    Network->OnMatchingReady.AddDynamic(Observer.Get(), &UMatchingStateTestObserver::Ready);
    Network->ApplyListenMatchingStatus(RecoveredReady); Network->ApplyListenMatchingStatus(RecoveredReady);
    TestEqual(TEXT("Binding and refreshing a recovered Ready does not enter it"), Observer->ReadyCount, 2);
    Network->MatchingStartRequestId = FGuid::NewGuid();
    Network->ApplyListenMatchingStatus(RecoveredReady); Network->ApplyListenMatchingStatus(RecoveredReady);
    TestEqual(TEXT("The active attempt still delivers its notification once if BP binds late"), Observer->ReadyCount, 3);
    Network->Deinitialize();
    return true;
}

namespace
{
class FMatchingReadyLiveCommand : public IAutomationLatentCommand
{
    FAutomationTestBase* Test;
    TArray<TStrongObjectPtr<UGameInstance>> Instances;
    TArray<TStrongObjectPtr<USubsystem_Network>> Networks;
    TArray<TStrongObjectPtr<UMatchingStateTestObserver>> Observers;
    TArray<FString> Inventories;
    FGuid FirstMatch;
    FString BaseUrl, SetupToken, SetupBody;
    FHttpRequestPtr SetupRequest;
    int32 SetupCode = 0, SetupStage = 0;
    bool bLegacy = false, bSetup = false;
    void LoginClients()
    {
        for (int32 I = 0; I < 3; ++I)
        {
            FNetLoginRequest Request; Request.UserID = I == 0 ? TEXT("demo") : FString::Printf(TEXT("demo%d"), I + 1);
            Request.UserPW = TEXT("1234"); Networks[I]->TryLogin(Request);
        }
    }
    void Setup(const FString& Route, const FString& Body)
    {
        SetupRequest = FHttpModule::Get().CreateRequest(); SetupRequest->SetURL(BaseUrl + Route);
        SetupRequest->SetVerb(TEXT("POST")); SetupRequest->SetTimeout(10.0f);
        SetupRequest->SetHeader(TEXT("Content-Type"), TEXT("application/json")); SetupRequest->SetContentAsString(Body);
        if (!SetupToken.IsEmpty()) SetupRequest->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + SetupToken);
        SetupRequest->OnProcessRequestComplete().BindLambda([this](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
        {
            SetupCode = bConnected && Response.IsValid() ? Response->GetResponseCode() : 0;
            SetupBody = Response.IsValid() ? Response->GetContentAsString() : FString(); SetupRequest.Reset();
        });
        if (!SetupRequest->ProcessRequest()) { SetupCode = 0; SetupRequest.Reset(); }
    }
    double Started = FPlatformTime::Seconds();
    int32 Stage = 0;
    bool Check(bool Condition, const TCHAR* Message) { return Test->TestTrue(Message, Condition); }
public:
    FMatchingReadyLiveCommand(FAutomationTestBase* InTest, const FString& Url, bool bWithLegacy = false)
        : Test(InTest), BaseUrl(Url), bLegacy(bWithLegacy), bSetup(bWithLegacy)
    {
        for (int32 I = 0; I < 3; ++I)
        {
            Instances.Emplace(NewObject<UGameInstance>());
            Networks.Emplace(NewObject<USubsystem_Network>(Instances.Last().Get()));
            Observers.Emplace(NewObject<UMatchingStateTestObserver>());
            auto* Net = Networks.Last().Get(); auto* Observer = Observers.Last().Get();
            Observer->Network = Net; Net->BaseUrl = Url;
            Net->OnMatchingStateChanged.AddDynamic(Observer, &UMatchingStateTestObserver::Changed);
            Net->OnMatchingReady.AddDynamic(Observer, &UMatchingStateTestObserver::Ready);
        }
        if (bSetup) Setup(TEXT("/auth/login"), TEXT("{\"userId\":\"demo\",\"password\":\"1234\"}"));
        else LoginClients();
    }
    ~FMatchingReadyLiveCommand()
    {
        if (SetupRequest.IsValid()) { SetupRequest->OnProcessRequestComplete().Unbind(); SetupRequest->CancelRequest(); }
        for (auto& Net : Networks) Net->Deinitialize();
    }
    virtual bool Update() override
    {
        if (FPlatformTime::Seconds() - Started > 90) { Test->AddError(TEXT("Three-client matching timed out")); return true; }
        if (SetupRequest.IsValid()) return false;
        if (bSetup)
        {
            if (SetupStage == 0)
            {
                TSharedPtr<FJsonObject> Login;
                if (!Check(SetupCode == 200 && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(SetupBody), Login)
                    && Login.IsValid() && Login->TryGetStringField(TEXT("token"), SetupToken), TEXT("Legacy setup logs into the isolated service"))) return true;
                Setup(TEXT("/raids/reservations"), FString::Printf(TEXT("{\"requestId\":\"%s\",\"mapId\":\"beacon\"}"), *FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphens)));
                SetupStage = 1; return false;
            }
            if (SetupStage == 1)
            {
                if (!Check(SetupCode == 201, TEXT("A real legacy personal reservation exists before native login"))) return true;
                // Preserve the legacy fixture for reconnecting clients. Explicit logout now cancels it.
                SetupToken.Reset(); bSetup = false; LoginClients(); return false;
            }
        }
        for (const auto& Net : Networks)
        {
            if (Net->bIsRequestInFlight || Net->IsMatchingRequestInFlight()) return false;
            if (!Net->LastError.IsEmpty() || !Net->LastMatchingError.IsEmpty())
            { Test->AddError(TEXT("Matching live error: ") + Net->LastError + TEXT(" / ") + Net->LastMatchingError); return true; }
        }
        switch (Stage)
        {
        case 0:
            for (int32 I = 0; I < Networks.Num(); ++I)
            {
                const auto& Net = Networks[I];
                const EMatchingState Expected = bLegacy && I == 0 ? EMatchingState::Matching : EMatchingState::Idle;
                if (!Check(Net->IsBackendLoggedIn() && Net->bHasMatchingStatus && Net->MatchingState == Expected,
                    TEXT("Login recovers legacy reservations without replacing them"))) return true;
                if (!Check(Observers[I]->ReadyCount == 0, TEXT("A personal reservation never emits an entry event"))) return true;
                FString Json; FJsonObjectConverter::UStructToJsonObjectString(Net->GetBackendItemManager()->Func_GetBackendSnapshot(), Json); Inventories.Add(Json);
            }
            Networks[0]->StartMatching(TEXT("beacon")); Stage = 1; return false;
        case 1:
            Networks[1]->StartMatching(TEXT("beacon")); Stage = 2; return false;
        case 2:
            if (!Check(Networks[0]->MatchingState == EMatchingState::Matching && Networks[1]->MatchingState == EMatchingState::Matching
                && Observers[0]->ReadyCount == 0 && Observers[1]->ReadyCount == 0, TEXT("Two real clients wait without an entry event"))) return true;
            Networks[2]->StartMatching(TEXT("beacon")); Stage = 3; return false;
        case 3:
            if (!Check(Networks[2]->MatchingState == EMatchingState::Matched, TEXT("Third reservation receives server Ready immediately"))) return true;
            Networks[0]->RefreshMatchingStatus(); Networks[1]->RefreshMatchingStatus(); Stage = 4; return false;
        case 4:
            FirstMatch = Observers[0]->GameEntry.MatchId;
            for (int32 I = 0; I < 3; ++I)
            {
                FMatchingGameEntry Entry;
                if (!Check(Networks[I]->GetMatchingGameEntry(Entry) && Entry.MatchId == FirstMatch && Entry.PlayerIds.Num() == 3
                    && Entry.HostPlayerId == Networks[0]->BackendLoginInfo.PlayerId && Entry.bIsHost == (I == 0)
                    && Entry.MapId == TEXT("beacon") && Observers[I]->ReadyCount == 1 && Observers[I]->bReadyCacheVisible,
                    TEXT("All three native delegates share one match and the correct host role"))) return true;
                Networks[I]->RefreshMatchingStatus();
            }
            Stage = 5; return false;
        case 5:
            for (const auto& Observer : Observers) if (!Check(Observer->ReadyCount == 1, TEXT("Repeated live Ready does not duplicate entry events"))) return true;
            // Model leaving the prior PIE/game and logging in again with its reservations still present.
            LoginClients(); Stage = 50; return false;
        case 50:
            for (int32 I = 0; I < 3; ++I)
            {
                FMatchingGameEntry OldEntry;
                if (!Check(Networks[I]->GetMatchingGameEntry(OldEntry) && OldEntry.MatchId == FirstMatch
                    && Observers[I]->ReadyCount == 1, TEXT("Login sees the old match without announcing travel"))) return true;
            }
            Networks[0]->StartMatching(TEXT("beacon")); Stage = 51; return false;
        case 51:
            if (!Check(Networks[0]->MatchingState == EMatchingState::Matching && Observers[0]->ReadyCount == 1,
                TEXT("Only one new Ready click leaves the former host waiting"))) return true;
            Networks[1]->StartMatching(TEXT("beacon")); Stage = 52; return false;
        case 52:
            if (!Check(Networks[0]->MatchingState == EMatchingState::Matching && Networks[1]->MatchingState == EMatchingState::Matching
                && Observers[0]->ReadyCount == 1 && Observers[1]->ReadyCount == 1,
                TEXT("Two fresh Ready clicks cannot reuse the old trio"))) return true;
            Networks[2]->StartMatching(TEXT("beacon")); Stage = 53; return false;
        case 53:
            Networks[0]->RefreshMatchingStatus(); Networks[1]->RefreshMatchingStatus(); Stage = 54; return false;
        case 54:
        {
            const FGuid SecondMatch = Observers[2]->GameEntry.MatchId;
            if (!Check(SecondMatch.IsValid() && SecondMatch != FirstMatch, TEXT("The third Ready creates a different match"))) return true;
            for (const auto& Observer : Observers)
                if (!Check(Observer->ReadyCount == 2 && Observer->GameEntry.MatchId == SecondMatch,
                    TEXT("Each client receives exactly one event for the fresh match"))) return true;
            FirstMatch = SecondMatch;
            Networks[0]->RefreshMatchingStatus(); Networks[0]->CancelMatching();
            Networks[1]->CancelMatching(); Networks[2]->CancelMatching(); Stage = 6; return false;
        }
        case 6:
            for (const auto& Net : Networks)
            {
                FMatchingGameEntry Entry;
                if (!Check(Net->MatchingState == EMatchingState::Idle && !Net->GetMatchingGameEntry(Entry), TEXT("Cancellation, including an in-flight Ready, clears entry state"))) return true;
            }
            Networks[0]->StartMatching(TEXT("beacon")); Stage = 7; return false;
        case 7: Networks[1]->StartMatching(TEXT("beacon")); Stage = 8; return false;
        case 8:
            Observers[2]->bCancelOnMatched = true;
            Networks[2]->StartMatching(TEXT("beacon")); Stage = 9; return false;
        case 9:
            if (!Check(Networks[2]->MatchingState == EMatchingState::Idle && Observers[2]->ReadyCount == 2,
                TEXT("Synchronous BP-style cancellation suppresses a new entry event"))) return true;
            Networks[0]->RefreshMatchingStatus(); Networks[1]->RefreshMatchingStatus(); Stage = 10; return false;
        case 10:
            for (int32 I = 0; I < 2; ++I)
            {
                if (!Check(Observers[I]->ReadyCount == 3 && Observers[I]->GameEntry.MatchId != FirstMatch,
                    TEXT("A newly assigned match emits one new event"))) return true;
                Networks[I]->CancelMatching();
            }
            Stage = 11; return false;
        case 11:
            for (int32 I = 0; I < 3; ++I)
            {
                FString Json; FJsonObjectConverter::UStructToJsonObjectString(Networks[I]->GetBackendItemManager()->Func_GetBackendSnapshot(), Json);
                Check(Json == Inventories[I], TEXT("Matching does not modify inventory or revision"));
                Check(Networks[I]->MatchingState == EMatchingState::Idle, TEXT("All isolated reservations are released"));
                Networks[I]->LogoutAndSave(nullptr);
            }
            Stage = 12; return false;
        default:
            for (const auto& Net : Networks) Check(!Net->IsBackendLoggedIn(), TEXT("Isolated clients log out cleanly"));
            return true;
        }
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMatchingReadyLiveTest, "GridInventory.Network.MatchingReadyLive",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMatchingReadyLiveTest::RunTest(const FString&)
{
    FString Url;
    if (!FParse::Value(FCommandLine::Get(), TEXT("MatchingTestBaseUrl="), Url))
    { AddInfo(TEXT("Three-client live test skipped; pass -MatchingTestBaseUrl pointing at an isolated seeded server.")); return true; }
    ADD_LATENT_AUTOMATION_COMMAND(FMatchingReadyLiveCommand(this, Url));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMatchingLegacyLiveTest, "GridInventory.Network.MatchingLegacyLive",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMatchingLegacyLiveTest::RunTest(const FString&)
{
    FString Url;
    if (!FParse::Value(FCommandLine::Get(), TEXT("MatchingTestBaseUrl="), Url))
    { AddInfo(TEXT("Legacy matching live test skipped; requires an isolated seeded server.")); return true; }
    ADD_LATENT_AUTOMATION_COMMAND(FMatchingReadyLiveCommand(this, Url, true));
    return true;
}

namespace
{
class FMatchingSimulationCommand : public IAutomationLatentCommand
{
    FAutomationTestBase* Test;
    TStrongObjectPtr<UGameInstance> Instance;
    TStrongObjectPtr<USubsystem_Network> Network;
    TStrongObjectPtr<UMatchingStateTestObserver> Observer;
    double Started = FPlatformTime::Seconds();
    int32 Stage = 0;
    FGuid EntryId;
    bool Check(bool Value, const TCHAR* Message) { return Test->TestTrue(Message, Value); }
public:
    FMatchingSimulationCommand(FAutomationTestBase* InTest, const FString& Url) : Test(InTest),
        Instance(NewObject<UGameInstance>()), Network(NewObject<USubsystem_Network>(Instance.Get())),
        Observer(NewObject<UMatchingStateTestObserver>())
    {
        Observer->Network = Network.Get(); Network->BaseUrl = Url;
        Network->OnMatchingReady.AddDynamic(Observer.Get(), &UMatchingStateTestObserver::Ready);
        FNetLoginRequest Request; Request.UserID = TEXT("demo"); Request.UserPW = TEXT("1234"); Network->TryLogin(Request);
    }
    ~FMatchingSimulationCommand() { Network->Deinitialize(); }
    virtual bool Update() override
    {
        if (FPlatformTime::Seconds() - Started > 60) { Test->AddError(TEXT("Matching simulation timed out")); return true; }
        if (Network->bIsRequestInFlight || Network->IsMatchingRequestInFlight()) return false;
        if (!Network->LastError.IsEmpty()) { Test->AddError(Network->LastError); return true; }
        FMatchingGameEntry Entry;
        switch (Stage)
        {
        case 0:
            if (!Check(Network->IsBackendLoggedIn() && Network->bHasMatchingStatus && Network->MatchingState == EMatchingState::Idle,
                TEXT("Real native client logs into the HTTP stand-in"))) return true;
            Network->StartMatching(TEXT("beacon")); Stage = 1; return false;
        case 1:
            if (!Check(Network->LastMatchingError == TEXT("DependencyUnavailable") && Network->MatchingState == EMatchingState::Requesting,
                TEXT("Uncertain reserve retains the requesting state"))) return true;
            Network->StartMatching(TEXT("beacon")); Stage = 2; return false;
        case 2:
            if (!Check(Network->LastMatchingError == TEXT("InvalidMatchingResponse") && Network->CurrentMatching.EntryId.IsValid()
                && !Network->GetMatchingGameEntry(Entry) && Observer->ReadyCount == 0,
                TEXT("Same-key retry resolves the write; malformed Ready cannot trigger entry"))) return true;
            EntryId = Network->CurrentMatching.EntryId; Network->RefreshMatchingStatus(); Stage = 3; return false;
        case 3:
            if (!Check(Network->LastMatchingError == TEXT("DependencyUnavailable") && Network->CurrentMatching.EntryId == EntryId
                && !Network->GetMatchingGameEntry(Entry) && Observer->ReadyCount == 0,
                TEXT("Status 503 preserves reservation without inventing an entry"))) return true;
            Network->RefreshMatchingStatus(); Stage = 4; return false;
        case 4:
            if (!Check(Network->GetMatchingGameEntry(Entry) && Entry.bIsHost && Entry.PlayerIds.Num() == 3
                && Observer->ReadyCount == 1 && Observer->bReadyCacheVisible && Network->LastMatchingError.IsEmpty(),
                TEXT("A later valid Ready recovers and emits one complete native delegate"))) return true;
            Network->RefreshMatchingStatus(); Stage = 5; return false;
        case 5:
            if (!Check(Observer->ReadyCount == 1, TEXT("Repeated HTTP Ready does not repeat entry"))) return true;
            Network->CancelMatching(); Stage = 6; return false;
        case 6:
            if (!Check(Network->MatchingState == EMatchingState::Idle && !Network->GetMatchingGameEntry(Entry), TEXT("HTTP cancel clears entry cache"))) return true;
            Network->LogoutAndSave(nullptr); Stage = 7; return false;
        default: Check(!Network->IsBackendLoggedIn(), TEXT("Simulation client logs out")); return true;
        }
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMatchingSimulationTest, "GridInventory.Network.MatchingSimulation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMatchingSimulationTest::RunTest(const FString&)
{
    FString Url;
    if (!FParse::Value(FCommandLine::Get(), TEXT("MatchingSimulationBaseUrl="), Url))
    { AddInfo(TEXT("Simulation skipped; pass -MatchingSimulationBaseUrl pointing at postman/simulations/matching-entry.sim.yaml.")); return true; }
    ADD_LATENT_AUTOMATION_COMMAND(FMatchingSimulationCommand(this, Url)); return true;
}
#endif
