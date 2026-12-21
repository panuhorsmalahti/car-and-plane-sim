#if WITH_DEV_AUTOMATION_TESTS
#include "Airliner.h"
#include "Walker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FB738Test, "Simulation.Flight.B738",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

class FB738Sequence final : public IAutomationLatentCommand
{
public:
    explicit FB738Sequence(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        UWorld* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        if (!PC) return false;
        double Now = World->GetTimeSeconds();
        if (Now<Next) return false;
        auto Key = [PC](FKey Button,bool Pressed)
        {
            PC->InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),
                Button,Pressed ? IE_Pressed : IE_Released,Pressed ? 1.f : 0.f,false,FPlatformTime::Cycles64()));
        };
        Next = Now+0.5;
        if (Stage==2 || Stage==3)
        {
            auto* Walker = Cast<AWalker>(PC->GetPawn());
            if (!Test.TestNotNull(TEXT("Walk beside forward door"),Walker)) return true;
            Test.TestTrue(TEXT("Reboard same plane"),Walker->NearbyJet()==Original.Get());
            Key(EKeys::Tab,Stage==3);
            ++Stage;
            return false;
        }
        auto* Jet = Cast<AAirliner>(PC->GetPawn());
        if (!Test.TestNotNull(TEXT("Launch Entry?Fly"),Jet)) return true;
        const FlightState& State = Jet->Readings();
        Test.AddInfo(FString::Printf(TEXT("Flight stage %d, %.1f kt, %.1f m, %.1f bank, gear %.2f"),
            Stage,State.knots,State.height,State.bank,State.gear));
        if (Stage==4 && !CapturedDeck)
        {
            CapturedDeck = true;
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("FlightDeck.png"),false,false);
            return false;
        }
        switch (Stage++)
        {
        case 0:
            Original = Jet;
            Test.TestTrue(TEXT("Parked with running engines"),State.onGround && State.n1Left>10 && State.n1Right>10);
            Key(EKeys::C,true);
            break;
        case 1:
            Key(EKeys::C,false);
            Key(EKeys::Tab,true);
            break;
        case 4:
            Test.TestTrue(TEXT("Aircraft persisted"),Jet==Original.Get());
            Key(EKeys::Tab,false);
            Key(EKeys::C,true);
            break;
        case 5:
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("United.png"),false,false);
            Key(EKeys::C,false);
            Key(EKeys::W,true);
            Next = Now+3;
            break;
        case 6:
            Key(EKeys::W,false);
            Key(EKeys::C,true);
            Next = Now+23;
            break;
        case 7:
            Key(EKeys::C,false);
            Test.TestTrue(TEXT("Takeoff roll"),State.knots>130 && State.onGround);
            Key(EKeys::Down,true);
            Next = Now+2;
            break;
        case 8:
            Key(EKeys::Down,false);
            Next = Now+9;
            break;
        case 9:
            Test.TestTrue(TEXT("Positive climb"),!State.onGround && State.height>20 && State.climbFpm>0);
            Key(EKeys::Tab,true);
            Key(EKeys::G,true);
            Key(EKeys::D,true);
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("Flight.png"),false,false);
            Next = Now+1;
            break;
        case 10:
            Key(EKeys::Tab,false);
            Key(EKeys::G,false);
            Key(EKeys::D,false);
            Key(EKeys::C,true);
            Next = Now+5;
            break;
        case 11:
            Test.TestTrue(TEXT("Right turn, gear retracting"),State.bank>4 && State.gear<1);
            Key(EKeys::C,false);
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("FlightDeckClimb.png"),false,false);
            break;
        case 12:
            Key(EKeys::R,true);
            break;
        default:
            Key(EKeys::R,false);
            Test.TestTrue(TEXT("Reset to runway"),State.onGround && State.knots<1 && State.gear==1);
            return true;
        }
        return false;
    }
private:
    FAutomationTestBase& Test;
    TWeakObjectPtr<AAirliner> Original;
    bool CapturedDeck = false;
    int Stage = 0;
    double Next = 0;
};

bool FB738Test::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FB738Sequence(*this));
    return true;
}
#endif
