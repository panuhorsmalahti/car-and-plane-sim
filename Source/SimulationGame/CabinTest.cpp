#if WITH_DEV_AUTOMATION_TESTS
#include "Skyline.h"
#include "SimGameMode.h"
#include "SimSettings.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "Framework/Application/SlateApplication.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/SViewport.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCabinTest, "Simulation.Drive.Cabin",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// A real left click through Slate at a viewport pixel, as the mouse would send it.
static void ClickViewport(FVector2D Pixel)
{
    auto& Slate = FSlateApplication::Get();
    const auto Viewport = GEngine->GameViewport->GetGameViewportWidget();
    const auto Window = GEngine->GameViewport->GetWindow();
    if (!Viewport || !Window) return;
    const FVector2D At = FVector2D(Viewport->GetTickSpaceGeometry().GetAbsolutePosition())+Pixel;
    Slate.SetCursorPos(At);
    const TSet<FKey> None, Left{EKeys::LeftMouseButton};
    Slate.ProcessMouseMoveEvent(FPointerEvent(0,At,At,None,FKey(),0,FModifierKeysState()));
    Slate.ProcessMouseButtonDownEvent(Window->GetNativeWindow(),
        FPointerEvent(0,At,At,Left,EKeys::LeftMouseButton,0,FModifierKeysState()));
    Slate.ProcessMouseButtonUpEvent(
        FPointerEvent(0,At,At,None,EKeys::LeftMouseButton,0,FModifierKeysState()));
}

class FCabinSequence final : public IAutomationLatentCommand
{
public:
    explicit FCabinSequence(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        UWorld* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        if (PC && !Car) Car = Cast<ASkyline>(PC->GetPawn());
        if (!PC || !Car)
        {
            Test.AddError(TEXT("Launch Entry?Drive to run the cabin test"));
            return true;
        }
        auto Key = [PC](FKey Button, bool Pressed)
        {
            PC->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0),
                Button, Pressed ? IE_Pressed : IE_Released, Pressed ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
        };
        const double Now = World->GetTimeSeconds();
        if (Start<0) Start = Now;
        const double T = Now-Start;
        const FRotator Lever = Car->GearLever->GetRelativeRotation();
        auto Shot = [&](const TCHAR* Name, FVector Eye, FVector Look, float Fov)
        {
            if (!FApp::CanEverRender()) return;
            // Cabin art coordinates sit on the road plane below the chassis origin.
            const FVector Road(0,0,-53.2);
            const FTransform Frame = Car->GetActorTransform();
            const FVector From = Frame.TransformPosition(Road+Eye);
            const FRotator Aim = (Frame.TransformPosition(Road+Look)-From).Rotation();
            if (!Camera)
            {
                Camera = World->SpawnActor<ACameraActor>(From,Aim);
                auto* Lens = Camera->GetCameraComponent();
                Lens->bConstrainAspectRatio = false;
                auto& Exposure = Lens->PostProcessSettings;
                Exposure.bOverride_AutoExposureMethod = true;
                Exposure.AutoExposureMethod = AEM_Manual;
                Exposure.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
                Exposure.AutoExposureApplyPhysicalCameraExposure = false;
                Exposure.bOverride_AutoExposureBias = true;
                Exposure.AutoExposureBias = .6f;
                Exposure.bOverride_MotionBlurAmount = true;
                Exposure.MotionBlurAmount = 0;
            }
            Camera->SetActorLocationAndRotation(From,Aim);
            Camera->GetCameraComponent()->SetFieldOfView(Fov);
            PC->SetViewTarget(Camera);
            Pending = Name;
        };
        // Screenshots are taken a moment after the camera has moved.
        if (!Pending.IsEmpty())
        {
            if (++Settle<20) return false;
            FScreenshotRequest::RequestScreenshot(Pending,false,false);
            Pending.Empty();
            Settle = -20;
            return false;
        }
        if (Settle<0) { ++Settle; return false; }

        switch (Step)
        {
        case 0:
            if (T<2) return false;
            Test.TestTrue(TEXT("First gear sits forward and left"),Lever.Pitch<-8 && Lever.Roll<-6);
            Test.TestEqual(TEXT("Wheel centred"),Car->SteeringWheelAngle,0.f,.1f);
            Key(EKeys::D,true);
            break;
        case 1:
            if (T<3.5) return false;
            Test.AddInfo(FString::Printf(TEXT("Full lock: wheel %.0f deg, road %.1f deg"),Car->SteeringWheelAngle,
                Car->Drive->Wheels[1]->GetSteerAngle()));
            Test.TestTrue(TEXT("Wheel winds past a full turn to the right"),Car->SteeringWheelAngle>360);
            Key(EKeys::D,false);
            Key(EKeys::A,true);
            break;
        case 2:
            if (T<6) return false;
            Test.TestTrue(TEXT("Wheel winds back the other way"),Car->SteeringWheelAngle<-360);
            Key(EKeys::A,false);
            break;
        case 3:
            if (T<7.5) return false;
            Test.TestTrue(TEXT("Wheel returns to centre"),FMath::Abs(Car->SteeringWheelAngle)<5);
            Key(EKeys::LeftShift,true);
            Key(EKeys::E,true);
            break;
        case 4:
            MaxClutch = FMath::Max(MaxClutch,Car->ClutchTravel);
            MinFore = FMath::Min(MinFore,FMath::Abs(Car->LeverFore));
            if (T<8.5) return false;
            Key(EKeys::E,false);
            Test.TestTrue(TEXT("Clutch pedal goes down"),MaxClutch>.99f);
            Test.TestTrue(TEXT("Lever passes through neutral"),MinFore<.5f);
            Test.TestTrue(TEXT("Second gear sits back"),Lever.Pitch>8);
            Key(EKeys::LeftShift,false);
            break;
        case 5:
            if (T<9.5) return false;
            Test.TestTrue(TEXT("Clutch pedal comes back up"),Car->ClutchTravel<.01f);
            Key(EKeys::C,true);
            break;
        case 6:
            if (T<9.7) return false;
            Key(EKeys::C,false);
            break;
        case 7:
            if (T<9.9) return false;
            Key(EKeys::C,true);
            break;
        case 8:
            if (T<10.2) return false;
            Key(EKeys::C,false);
            break;
        case 9:
            if (T<13) return false;
            Shot(TEXT("CabinDriver.png"),{-34,44,116},{34,10,66},86);
            break;
        case 10: Shot(TEXT("CabinPassenger.png"),{-36,-34,114},{34,8,66},86); break;
        case 11: Shot(TEXT("CabinCluster.png"),{-4,34,97},{37,34,85},56); break;
        case 12: Shot(TEXT("CabinStack.png"),{-8,6,90},{40,0,70},50); break;
        case 13: Shot(TEXT("CabinShifter.png"),{-14,20,100},{14,3,62},48); break;
        case 14: Shot(TEXT("CabinPedals.png"),{14,40,58},{56,34,42},80); break;
        case 15: Shot(TEXT("CabinSeats.png"),{22,-16,116},{-36,34,72},84); break;
        case 16: Shot(TEXT("CabinDoor.png"),{-8,22,108},{6,-78,56},92); break;
        case 17: Shot(TEXT("CabinDoorDriver.png"),{-8,-20,108},{6,78,56},92); break;
        case 18: Shot(TEXT("CabinRear.png"),{-38,-20,116},{-122,6,58},94); break;
        case 19: Shot(TEXT("CabinConsole.png"),{-48,-4,104},{-4,6,54},62); break;
        // What the driver sees from the seat: ahead, across the cabin and up.
        case 20: Shot(TEXT("CabinEye.png"),{-35,34,116},{65,30,100},90); break;
        case 21: Shot(TEXT("CabinEyeLeft.png"),{-35,34,116},{30,-40,80},90); break;
        case 22: Shot(TEXT("CabinRoof.png"),{-52,20,108},{30,0,126},94); break;
        case 23:
            PC->SetViewTarget(Car);
            // Sustained load: oil climbs well after the water has settled.
            {
                FRoadSystems Engine;
                Engine.Coolant = Engine.Oil = 21;
                for (int32 I=0; I<600; ++I) Engine.Advance(.1f,.2f,15,21,2500);
                const float Warm = Engine.Oil, Water = Engine.Coolant;
                Test.TestTrue(TEXT("Cold oil lags the water"),Warm<Water-10);
                for (int32 I=0; I<9000; ++I) Engine.Advance(.1f,1,30,21,6500);
                Test.AddInfo(FString::Printf(TEXT("Oil: %.0f C after 1 min, %.0f C after 15 min flat out (water %.0f C)"),
                    Warm,Engine.Oil,Engine.Coolant));
                Test.TestTrue(TEXT("Hard running heats the oil"),Engine.Oil>110 && Engine.Oil<140);
                FRoadSystems Cold = Engine;
                Cold.Oil = 30;
                Test.TestTrue(TEXT("Hot oil lowers pressure"),Engine.OilPressure(3000)<Cold.OilPressure(3000));
                Engine.Oil = 155;
                Test.TestTrue(TEXT("Overheated oil limits power"),Engine.Power()<1);
            }
            break;
        case 24:
            PC->SetViewTarget(Car);
            Key(EKeys::Escape,true);
            break;
        case 25:
            Game = World->GetAuthGameMode<ASimGameMode>();
            Test.TestTrue(TEXT("Esc opens the menu and frees the mouse"),Game->Front.Active() && PC->bShowMouseCursor);
            Test.TestTrue(TEXT("The menu pauses the game"),World->IsPaused());
            Key(EKeys::Escape,false);
            Game->OpenOptions();
            break;
        case 26: if (!Capture(TEXT("Menu_Display.png"))) return false; Key(EKeys::E,true); break;
        case 27: Key(EKeys::E,false); break;
        case 28:
            if (!Capture(TEXT("Menu_Graphics.png"))) return false;
            // Click the Controls tab with the mouse.
            if (FApp::CanEverRender() && Game->Menu.Tabs().IsValidIndex(3)) ClickViewport(Game->Menu.Tabs()[3].GetCenter());
            else Game->Menu.Page = 3;
            break;
        case 29:
            Test.TestEqual(TEXT("Clicking a tab changes page"),Game->Menu.Page,3);
            Game->Menu.Page = 3;
            Game->Menu.Row = 1;
            Key(EKeys::Right,true);
            break;
        case 30:
            Test.TestTrue(TEXT("Right arrow changes the selected setting"),FSimSettings::Get().InvertY);
            Key(EKeys::Right,false);
            FSimSettings::Get().InvertY = false;
            // Then switch it back on by clicking its row.
            if (FApp::CanEverRender() && Game->Menu.Rows().IsValidIndex(1)) ClickViewport(Game->Menu.Rows()[1].GetCenter());
            break;
        case 31:
            if (!Capture(TEXT("Menu_Controls.png"))) return false;
            if (FApp::CanEverRender())
                Test.TestTrue(TEXT("Clicking a row changes its setting"),FSimSettings::Get().InvertY);
            FSimSettings::Get().InvertY = false;
            Game->Menu.Page = 5; Game->Menu.Row = 0; break;
        case 32: if (!Capture(TEXT("Menu_Keys.png"))) return false; Game->Menu.Page = 6; break;
        case 33: Game->Menu.Row = 0; Key(EKeys::Enter,true); break;
        case 34:
            Test.TestTrue(TEXT("Back returns to the main menu"),!Game->Menu.Open && Game->Front.Active() && World->IsPaused());
            Key(EKeys::Enter,false);
            Game->ToggleMenu();
            Test.TestTrue(TEXT("Leaving the menu resumes the game"),!Game->Front.Open() && !World->IsPaused() && !PC->bShowMouseCursor);
            break;
        default:
            return T>14;
        }
        ++Step;
        return false;
    }
private:
    // Waits a few frames for the menu to draw, then captures it.
    bool Capture(const TCHAR* Name)
    {
        if (++Settle<12) return false;
        if (Settle==12 && FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(Name,false,false);
        if (Settle<24) return false;
        Settle = 0;
        return true;
    }
    ASimGameMode* Game = nullptr;
    FAutomationTestBase& Test;
    ASkyline* Car = nullptr;
    ACameraActor* Camera = nullptr;
    FString Pending;
    int32 Step = 0, Settle = 0;
    double Start = -1;
    float MaxClutch = 0, MinFore = 1;
};

bool FCabinTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FCabinSequence(*this));
    return true;
}
#endif
