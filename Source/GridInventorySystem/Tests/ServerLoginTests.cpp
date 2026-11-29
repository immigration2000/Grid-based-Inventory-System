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
    TestFalse(TEXT("Empty ID does not start a request"), Server->LoginRequest(TEXT("  "), TEXT("1234")));
    TestEqual(TEXT("Missing ID is reported"), Server->LastError, FString(TEXT("MissingCredentials")));
    TestFalse(TEXT("Empty password does not start a request"), Server->LoginRequest(TEXT("demo"), TEXT("")));
    TestFalse(TEXT("Rejected input leaves no request in flight"), Server->bIsRequestInFlight);
    TestEqual(TEXT("Rejected input has no asynchronous completion"), Observer->LoginCount, 0);
    TestFalse(TEXT("No session exists"), Server->IsLoggedIn());
    const FHttpRequestRef Request = FHttpModule::Get().CreateRequest();
    TestFalse(TEXT("Logged-out requests are not authorized"), Server->AuthorizeRequest(Request));
    TestTrue(TEXT("No Authorization header is attached"), Request->GetHeader(TEXT("Authorization")).IsEmpty());
    TestFalse(TEXT("Logged-out logout is rejected"), Server->RequestLogout());
    Server->Deinitialize();
    return true;
}

namespace
{
class FServerLoginLiveCommand : public IAutomationLatentCommand
{
    FAutomationTestBase* Test;
    TStrongObjectPtr<UGameInstance> GameInstance;
    TStrongObjectPtr<USubsystem_Server> Server;
    TStrongObjectPtr<UServerLoginTestObserver> Observer;
    FHttpRequestPtr ProtectedRequest;
    double Started = FPlatformTime::Seconds();
    int32 Stage = 0;
    int32 ProtectedStatus = 0;
    bool bProtectedDone = false;

public:
    FServerLoginLiveCommand(FAutomationTestBase* InTest, const FString& BaseUrl)
        : Test(InTest), GameInstance(NewObject<UGameInstance>()),
          Server(NewObject<USubsystem_Server>(GameInstance.Get())), Observer(NewObject<UServerLoginTestObserver>())
    {
        Server->BaseUrl = BaseUrl;
        Server->OnLoginCompleted.AddDynamic(Observer.Get(), &UServerLoginTestObserver::LoginCompleted);
        Server->OnLogoutCompleted.AddDynamic(Observer.Get(), &UServerLoginTestObserver::LogoutCompleted);
        Test->TestTrue(TEXT("Bad-password HTTP request starts"), Server->LoginRequest(TEXT("demo"), TEXT("wrong-test-password")));
        Test->TestEqual(TEXT("Starting HTTP does not mean completed authentication"), Observer->LoginCount, 0);
    }

    ~FServerLoginLiveCommand()
    {
        if (ProtectedRequest.IsValid())
        {
            ProtectedRequest->OnProcessRequestComplete().Unbind();
            ProtectedRequest->CancelRequest();
        }
        Server->Deinitialize();
    }

    virtual bool Update() override
    {
        if (FPlatformTime::Seconds() - Started > 45)
        { Test->AddError(TEXT("Server login flow timed out: ") + Server->LastError); return true; }
        if (Server->bIsRequestInFlight) return false;
        switch (Stage)
        {
        case 0:
            if (!Test->TestEqual(TEXT("Wrong password completes once"), Observer->LoginCount, 1)) return true;
            Test->TestFalse(TEXT("Wrong password has no session"), Server->IsLoggedIn());
            Test->TestFalse(TEXT("Failure is delivered through the delegate"), Observer->bLastSuccess);
            Test->TestEqual(TEXT("Server error code is preserved"), Observer->LastError, FString(TEXT("InvalidCredentials")));
            if (!Test->TestTrue(TEXT("Correct-password HTTP request starts"), Server->LoginRequest(TEXT("demo"), TEXT("1234")))) return true;
            Test->TestFalse(TEXT("Duplicate request is rejected"), Server->LoginRequest(TEXT("demo2"), TEXT("1234")));
            Test->TestEqual(TEXT("Rejected duplicate does not complete the pending request"), Observer->LoginCount, 1);
            Test->TestTrue(TEXT("Original request remains in flight"), Server->bIsRequestInFlight);
            Stage = 1;
            return false;
        case 1:
            if (!Test->TestTrue(TEXT("Token response alone establishes the session"), Server->IsLoggedIn())) return true;
            Test->TestEqual(TEXT("Successful login completes once"), Observer->LoginCount, 2);
            Test->TestTrue(TEXT("Success delegate sees the authenticated state"), Observer->bLastSuccess);
            Test->TestTrue(TEXT("Successful response clears previous errors"), Server->LastError.IsEmpty());
            Test->TestEqual(TEXT("User ID comes from the response"), Server->LoggedInUserID, FString(TEXT("demo")));
            Test->TestTrue(TEXT("Player ID and expiry are valid"), Server->PlayerId.IsValid() && Server->SessionExpiresAt > FDateTime::UtcNow());
            Test->TestFalse(TEXT("A second login cannot silently replace the session"), Server->LoginRequest(TEXT("demo2"), TEXT("1234")));
            ProtectedRequest = FHttpModule::Get().CreateRequest();
            {
                FString Root = Server->BaseUrl;
                Root.RemoveFromEnd(TEXT("/"));
                ProtectedRequest->SetURL(Root + TEXT("/inventory"));
            }
            ProtectedRequest->SetVerb(TEXT("GET"));
            ProtectedRequest->SetTimeout(10.0f);
            if (!Test->TestTrue(TEXT("Session authorizes a separate data request"), Server->AuthorizeRequest(ProtectedRequest.ToSharedRef()))) return true;
            ProtectedRequest->OnProcessRequestComplete().BindLambda([this](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
            {
                ProtectedStatus = bConnected && Response.IsValid() ? Response->GetResponseCode() : 0;
                bProtectedDone = true;
            });
            if (!Test->TestTrue(TEXT("Separate inventory request starts"), ProtectedRequest->ProcessRequest())) return true;
            Stage = 2;
            return false;
        case 2:
            if (!bProtectedDone) return false;
            if (!Test->TestEqual(TEXT("The issued token works on a protected endpoint"), ProtectedStatus, 200)) return true;
            if (!Test->TestTrue(TEXT("Logout starts"), Server->RequestLogout())) return true;
            Stage = 3;
            return false;
        default:
            Test->TestEqual(TEXT("Logout completes once"), Observer->LogoutCount, 1);
            Test->TestTrue(TEXT("Logout succeeds"), Observer->bLastSuccess);
            Test->TestFalse(TEXT("Logout removes the session"), Server->IsLoggedIn());
            Test->TestTrue(TEXT("Logout clears public session metadata"), Server->LoggedInUserID.IsEmpty() && !Server->PlayerId.IsValid());
            Test->TestFalse(TEXT("Cleared token cannot authorize another request"), Server->AuthorizeRequest(FHttpModule::Get().CreateRequest()));
            return true;
        }
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FServerLoginLiveTest, "GridInventory.Server.LoginLive",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FServerLoginLiveTest::RunTest(const FString&)
{
    FString BaseUrl;
    if (!FParse::Value(FCommandLine::Get(), TEXT("ServerLoginTestBaseUrl="), BaseUrl))
    {
        AddInfo(TEXT("Live login test requires -ServerLoginTestBaseUrl=http://127.0.0.1:5099/api"));
        return true;
    }
    ADD_LATENT_AUTOMATION_COMMAND(FServerLoginLiveCommand(this, BaseUrl));
    return true;
}

#endif
