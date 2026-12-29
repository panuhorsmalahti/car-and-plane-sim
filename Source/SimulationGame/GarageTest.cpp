#if WITH_DEV_AUTOMATION_TESTS

#include "SimGameMode.h"
#include "Walker.h"
#include "Helsinki.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Skyline.h"
#include "UseTarget.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"
#include "Misc/AutomationTest.h"

// Run in a fresh standalone game. Inputs go through the normal Enhanced Input mappings.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGarageWalkTest, "Simulation.Garage.WalkAndUse",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

class FGarageWalkSequence final : public IAutomationLatentCommand
{
public:
    explicit FGarageWalkSequence(FAutomationTestBase& InTest) : Test(InTest) {}

    virtual bool Update() override
    {
        UWorld* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        auto* Walker = PC ? Cast<AWalker>(PC->GetPawn()) : nullptr;
        if (!PC || (!Walker && (Step < -5 || Step > -2)))
        {
            Test.AddError(TEXT("Expected a possessed walker in the Entry map"));
            return true;
        }
        const double Now = World->GetTimeSeconds();
        if (Now < NextTime) return false;
        auto Key = [PC](FKey Button, bool Pressed)
        {
            PC->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0),
                Button, Pressed ? IE_Pressed : IE_Released, Pressed ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
        };
        auto CheckPrompt = [&](const TCHAR* Expected)
        {
            auto* Hit = Walker->Focus();
            Test.TestEqual(TEXT("Focused action"), Hit ? Hit->Prompt() : FString(TEXT("None")), FString(Expected));
        };
        // Coordinates below stay relative to the garage, now beside the airport.
        auto Place = [&](double X, double Y)
        {
            Walker->SetActorLocation(FVector(Helsinki::HomeX+X,Helsinki::HomeY+Y,92));
            PC->SetControlRotation(FRotator::ZeroRotator);
        };
        auto Capture = [](const TCHAR* Name)
        {
            if (FApp::CanEverRender())
                FScreenshotRequest::RequestScreenshot(FString(Name), false, false);
        };
        NextTime = Now + 0.2;
        switch (Step++)
        {
        case -9:
            OriginalWalker = Walker;
            Capture(TEXT("Driveway.png"));
            Test.TestNull(TEXT("Out of reach at spawn"), Walker->NearbyCar());
            Key(EKeys::Tab,true);
            break;
        case -8:
            Key(EKeys::Tab,false);
            Key(EKeys::LeftShift,true);
            Key(EKeys::W,true);
            NextTime = Now + 1.4;
            break;
        case -7:
            Key(EKeys::W,false);
            Key(EKeys::LeftShift,false);
            break;
        case -6:
            for (TActorIterator<ASkyline> It(World); It; ++It)
            {
                Test.TestNull(TEXT("Parked R34 has no driver"),It->GetController());
                Test.AddInfo(FString::Printf(TEXT("Walker %s, car %s, speed %.2f cm/s, %s"),
                    *Walker->GetActorLocation().ToString(),*It->GetActorLocation().ToString(),
                    It->GetVelocity().Size(),*It->ExitPrompt()));
            }
            Capture(TEXT("EnterCar.png"));
            Parked = Walker->NearbyCar();
            if (!Test.TestNotNull(TEXT("Reach parked R34 on foot"),Parked.Get())) return true;
            {
                // The relocated garage sits about one kilometre from Hangar 01.
                const double GarageToHangar = FVector::Dist2D(Parked->GetActorLocation(),
                    FVector(1080,Helsinki::Stand-2660,0));
                Test.AddInfo(FString::Printf(TEXT("Garage to Hangar 01 entrance: %.0f m"),GarageToHangar/100.));
                Test.TestTrue(TEXT("Garage about 1 km from airport"),
                    GarageToHangar>90000. && GarageToHangar<110000.);
            }
            break;
        case -5:
            Key(EKeys::Tab,true);
            break;
        case -4:
            Key(EKeys::Tab,false);
            if (!Test.TestTrue(TEXT("Possess parked car"),PC->GetPawn()==Parked.Get())) return true;
            Test.TestTrue(TEXT("Driver capsule disabled"),!OriginalWalker->GetActorEnableCollision());
            Key(EKeys::W,true);
            NextTime = Now + 8.0;
            break;
        case -3:
            Key(EKeys::W,false);
            Key(EKeys::S,true);
            Test.TestTrue(TEXT("Driveway connects to course"),Parked->GetActorLocation().Y>Helsinki::HomeY+8000);
            NextTime = Now + 4.0;
            break;
        case -2:
            Key(EKeys::S,false);
            Key(EKeys::Tab,true);
            break;
        case -1:
            Key(EKeys::Tab,false);
            Test.TestTrue(TEXT("Same walker restored"),Walker==OriginalWalker.Get());
            Test.TestTrue(TEXT("Collision restored"),Walker->GetActorEnableCollision());
            Test.TestTrue(TEXT("Still beside same car"),Walker->NearbyCar()==Parked.Get());
            Place(100,-190);
            break;
        case 0:
            Capture(TEXT("GarageEntry.png"));
            Test.AddInfo(FString::Printf(TEXT("Garage switch approach %s, aim %s"),
                *Walker->GetActorLocation().ToString(), *PC->GetControlRotation().ToString()));
            CheckPrompt(TEXT("Open garage"));
            Key(EKeys::E, true);
            break;
        case 1:
            CheckPrompt(TEXT("Close garage"));
            Key(EKeys::E, false);
            Place(100,-240);
            break;
        case 2:
            CheckPrompt(TEXT("Turn light on"));
            Key(EKeys::E, true);
            break;
        case 3:
            CheckPrompt(TEXT("Turn light off"));
            Key(EKeys::E, false);
            Place(0,-190);
            break;
        case 4:
            CheckPrompt(TEXT("None"));
            World->GetAuthGameMode<ASimGameMode>()->Clock.Set(24.4f);
            Place(150,0);
            NextTime = Now + 1.6;
            break;
        case 5:
            Key(EKeys::W, true);
            NextTime = Now + 2.0;
            break;
        case 6:
            Capture(TEXT("GarageInside.png"));
            {
                // At night the lit garage is some five hundred times brighter than the yard, and the eye closes to it.
                auto* Game = World->GetAuthGameMode<ASimGameMode>();
                Test.AddInfo(FString::Printf(TEXT("Lit garage: %.0f lux, EV %.1f, eye %+.1f stops"),Game->Sight.Lux,FEyesight::Exposure(Game->Sight.Lux),Game->Sight.Stops));
                Test.TestTrue(TEXT("Workshop light on the floor"),Game->Sight.Lux>100 && Game->Sight.Lux<400);
                Test.TestTrue(TEXT("The eye closes in a lit room"),Game->Sight.Stops<-2);
                Test.TestTrue(TEXT("Noon, dusk and night in lux"),FEyesight::OpenGround(48,0)>70000 && FMath::IsWithin(FEyesight::OpenGround(0,0),300.f,700.f) && FEyesight::OpenGround(-12,0)<1);
                Game->Clock.Set(FSunClock::PhotoHour);
            }
            Key(EKeys::W, false);
            Test.TestTrue(TEXT("Walk through open doorway"), Walker->GetActorLocation().X > Helsinki::HomeX+390);
            break;
        case 7:
            Place(450,-190);
            PC->SetControlRotation(FRotator(0,180,0));
            break;
        case 8:
            CheckPrompt(TEXT("Close garage"));
            Key(EKeys::E, true);
            break;
        case 9:
            Key(EKeys::E, false);
            CheckPrompt(TEXT("Open garage"));
            NextTime = Now + 2.1;
            break;
        case 10:
            Place(150,0);
            Key(EKeys::W, true);
            NextTime = Now + 2.0;
            break;
        case 11:
        {
            Key(EKeys::W, false);
            const double X = Walker->GetActorLocation().X;
            Test.TestTrue(TEXT("Closed panel blocks walking"), X > Helsinki::HomeX+240 && X < Helsinki::HomeX+320);
            Place(-480,-330);
            PC->SetControlRotation(FRotator(0,20,0));
            NextTime = Now + 1.0;
            break;
        }
        case 12:
            Capture(TEXT("GarageDoor.png"));
            break;
        case 13:
            Place(-840,-440);
            PC->SetControlRotation(FRotator(0,90,0));
            break;
        case 14:
            Key(EKeys::W,true);
            NextTime = Now + 0.55;
            break;
        case 15:
            Test.TestTrue(TEXT("Run by default"),Walker->GetVelocity().Size2D()>460);
            Key(EKeys::RightShift,true);
            NextTime = Now + 0.45;
            break;
        case 16:
            Test.TestTrue(TEXT("Hold Shift to walk"),FMath::IsNearlyEqual(Walker->GetVelocity().Size2D(),145.,5.));
            Key(EKeys::RightShift,false);
            Key(EKeys::LeftControl,true);
            NextTime = Now + 0.4;
            break;
        case 17:
        {
            auto* Eyes = Walker->FindComponentByClass<UCameraComponent>();
            Test.TestTrue(TEXT("Crouch while moving"),Walker->bIsCrouched && Walker->GetVelocity().Size2D()<120);
            Test.TestTrue(TEXT("Crouch lowers view"),Eyes && Eyes->GetComponentLocation().Z<120);
            Test.TestTrue(TEXT("Crouched trace matches view"),Eyes && Eyes->GetComponentLocation().Equals(Walker->GetPawnViewLocation(),1));
            Capture(TEXT("Crouch.png"));
            Key(EKeys::W,false);
            Key(EKeys::LeftControl,false);
            NextTime = Now + 0.4;
            break;
        }
        case 18:
            Test.TestTrue(TEXT("Stand on release"),!Walker->bIsCrouched && Walker->GetPawnViewLocation().Z>150);
            Key(EKeys::SpaceBar,true);
            NextTime = Now + 0.3;
            break;
        case 19:
            Test.TestTrue(TEXT("Jump above pavement"),Walker->GetCharacterMovement()->IsFalling() && Walker->GetActorLocation().Z>125);
            Key(EKeys::SpaceBar,false);
            NextTime = Now + 0.8;
            break;
        case 20:
            Test.TestTrue(TEXT("Land after jumping"),Walker->GetCharacterMovement()->IsMovingOnGround());
            return true;
        }
        return false;
    }

private:
    FAutomationTestBase& Test;
    TWeakObjectPtr<AWalker> OriginalWalker;
    TWeakObjectPtr<ASkyline> Parked;
    int32 Step = -9;
    double NextTime = 0;
};

bool FGarageWalkTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FGarageWalkSequence(*this));
    return true;
}

#endif
