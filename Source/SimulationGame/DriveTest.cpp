#if WITH_DEV_AUTOMATION_TESTS
#include "Skyline.h"
#include "Walker.h"
#include "GameFramework/SpringArmComponent.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDriveTest, "Simulation.Drive.R34",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

class FDriveSequence final : public IAutomationLatentCommand
{
public:
    explicit FDriveSequence(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        UWorld* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        auto* Car = PC ? Cast<ASkyline>(PC->GetPawn()) : nullptr;
        if (Step==13 && PC && Cast<AWalker>(PC->GetPawn()))
        {
            PC->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0),
                EKeys::Tab, IE_Pressed, 1.f, false, FPlatformTime::Cycles64()));
            Step = 14;
            NextTime = 0;
            return false;
        }
        if (Step >= 13)
        {
            if (Step==14 && Car && World->GetTimeSeconds()>1.0)
            {
                Test.TestEqual(TEXT("Return to first gear after walking"),Car->Drive->GetCurrentGear(),1);
                return true;
            }
            if (FPlatformTime::Seconds() < Timeout) return false;
            Test.AddError(TEXT("Tab failed to switch between driving and walking"));
            return true;
        }
        if (!Car)
        {
            Test.AddError(TEXT("Launch Entry?Drive to run the R34 test"));
            return true;
        }
        const double Now = World->GetTimeSeconds();
        if (Now < NextTime) return false;

        auto Key = [PC](FKey Button, bool Pressed)
        {
            PC->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0),
                Button, Pressed ? IE_Pressed : IE_Released, Pressed ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
        };
        auto* Drive = Car->Drive.Get();
        const float Speed = Drive->GetForwardSpeed() * 0.036f;
        const int Gear = Drive->GetCurrentGear();
        int Contact = 0;
        for (int I=0; I<Drive->GetNumWheels(); ++I)
            if (Drive->GetWheelState(I).bInContact) ++Contact;
        Test.AddInfo(FString::Printf(TEXT("Stage %d: %.1f km/h, gear %d, %.0f rpm, %d planted, %s"),
            Step,Speed,Gear,Drive->GetEngineRotationSpeed(),Contact,*Car->GetActorLocation().ToString()));
        NextTime = Now + 0.45;
        switch (Step++)
        {
        case 0:
            Test.TestEqual(TEXT("All wheels supported"),Contact,4);
            Test.TestEqual(TEXT("Starts in first"),Gear,1);
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("R34.png"),false,false);
            Key(EKeys::W,true);
            NextTime = Now + 3.2;
            break;
        case 1:
            Test.TestTrue(TEXT("Accelerates in first"), Speed > 22 && Speed < 88);
            Key(EKeys::E,true);
            NextTime = Now + 2.8;
            break;
        case 2:
            Test.TestEqual(TEXT("Shift to second"),Gear,2);
            Test.TestTrue(TEXT("Road speed rises"),Speed > 55);
            Key(EKeys::E,false);
            Key(EKeys::W,false);
            Key(EKeys::S,true);
            NextTime = Now + 4.5;
            break;
        case 3:
            Test.TestTrue(TEXT("Brakes to a stop"),FMath::Abs(Speed)<2);
            Key(EKeys::Q,true);
            break;
        case 4:
        case 6:
        case 8:
            Key(EKeys::Q,false);
            break;
        case 5:
        case 7:
            Key(EKeys::Q,true);
            break;
        case 9:
            Test.TestEqual(TEXT("Reverse selected"),Gear,-1);
            Key(EKeys::S,false);
            Key(EKeys::W,true);
            Key(EKeys::D,true);
            NextTime = Now + 2.0;
            break;
        case 10:
            Test.TestTrue(TEXT("Accelerates in reverse"),Speed < -5);
            Test.TestTrue(TEXT("Steering changes heading"),FMath::Abs(Car->GetActorRotation().Yaw)>3);
            Key(EKeys::W,false);
            Key(EKeys::D,false);
            Key(EKeys::C,true);
            Key(EKeys::SpaceBar,true);
            break;
        case 11:
            Key(EKeys::C,false);
            Test.TestTrue(TEXT("Hood view"),Car->FindComponentByClass<USpringArmComponent>()->TargetArmLength==0);
            Test.TestTrue(TEXT("Handbrake applied"),Drive->GetHandbrakeInput());
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("R34Hood.png"),false,false);
            break;
        case 12:
            Key(EKeys::SpaceBar,false);
            Key(EKeys::Tab,true);
            Timeout = FPlatformTime::Seconds()+30;
            break;
        }
        return false;
    }
private:
    FAutomationTestBase& Test;
    int Step = 0;
    double NextTime = 0;
    double Timeout = 0;
};

bool FDriveTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FDriveSequence(*this));
    return true;
}
#endif
