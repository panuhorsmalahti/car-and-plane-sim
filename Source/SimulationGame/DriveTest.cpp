#if WITH_DEV_AUTOMATION_TESTS
#include "Skyline.h"
#include "R34Suspension.h"
#include "Walker.h"
#include "SimGameMode.h"
#include "TireScreechSound.h"
#include "Components/BoxComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "ProceduralMeshComponent.h"
#include "GameFramework/HUD.h"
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
        if (!PC || (!Car && Step!=17 && Step!=18))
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
        auto Mouse = [PC](FKey Axis, float Delta)
        {
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(Axis,IE_Axis,Delta,1));
        };
        if (Step==17 || Step==18)
        {
            auto* Walker = Cast<AWalker>(PC->GetPawn());
            if (!Test.TestNotNull(TEXT("Exit on unobstructed side"),Walker)) return true;
            Test.TestTrue(TEXT("Left side used when right side blocked"),
                ParkedTransform.InverseTransformPosition(Walker->GetActorLocation()).Y < -100);
            Test.TestTrue(TEXT("Same R34 waiting beside walker"),Walker->NearbyCar()==Parked.Get());
            Key(EKeys::Tab,Step==18);
            NextTime = Now + 0.5;
            ++Step;
            return false;
        }
        // Capture the exterior reference angles before restoring the driving camera.
        if (Step==0 && FApp::CanEverRender() && PhotoStage<19)
        {
            auto PlaceCamera = [&](FVector Position,FVector Target=FVector(133.25,74,-22))
            {
                Car->Posed = true;
                Car->Boom->TargetArmLength = 0;
                Car->Boom->SetRelativeLocation(Position);
                Car->Boom->SetRelativeRotation((Target-Position).Rotation());
                Car->Camera->SetFieldOfView(52);
            };
            switch (PhotoStage++)
            {
            case 0:
                SavedArmLength=Car->Boom->TargetArmLength;
                SavedArmLocation=Car->Boom->GetRelativeLocation();
                SavedArmRotation=Car->Boom->GetRelativeRotation();
                SavedFov=Car->Camera->FieldOfView;
                if (auto* Hud=PC->GetHUD()) { SavedHud=Hud->bShowHUD; Hud->bShowHUD=false; }
                PlaceCamera({145,210,4});
                break;
            case 1:
                FScreenshotRequest::RequestScreenshot(TEXT("R34Wheel.png"),false,false);
                break;
            case 2:
                PlaceCamera({223,178,4});
                break;
            case 3:
                FScreenshotRequest::RequestScreenshot(TEXT("R34Tread.png"),false,false);
                break;
            case 4:
                Car->Boom->SetRelativeLocation({-143,-210,4});
                Car->Boom->SetRelativeRotation((FVector(-133.25,-74,-22)-FVector(-143,-210,4)).Rotation());
                break;
            case 5:
                FScreenshotRequest::RequestScreenshot(TEXT("R34RearWheel.png"),false,false);
                break;
            case 6:
                PlaceCamera({8,155,57},{57.5,91.5,40.34});
                Car->Camera->SetFieldOfView(35);
                break;
            case 7:
                FScreenshotRequest::RequestScreenshot(TEXT("R34MirrorExterior.png"),false,false);
                break;
            case 8:
                PlaceCamera({128,150,62},{62,90,40});
                Car->Camera->SetFieldOfView(35);
                break;
            case 9:
                FScreenshotRequest::RequestScreenshot(TEXT("R34MirrorHousing.png"),false,false);
                break;
            case 10:
                PlaceCamera({500,-330,130},{40,0,9});
                break;
            case 11:
                FScreenshotRequest::RequestScreenshot(TEXT("R34BodyFront.png"),false,false);
                break;
            case 12:
                PlaceCamera({-510,320,115},{-60,0,8});
                break;
            case 13:
                FScreenshotRequest::RequestScreenshot(TEXT("R34BodyRear.png"),false,false);
                break;
            case 14:
                PlaceCamera({0,840,15},{-8,0,15});
                Car->Camera->SetFieldOfView(37);
                break;
            case 15:
                FScreenshotRequest::RequestScreenshot(TEXT("R34BodyProfile.png"),false,false);
                break;
            case 16:
                PlaceCamera({515,0,38},{215,0,-5});
                Car->Camera->SetFieldOfView(40);
                break;
            case 17:
                FScreenshotRequest::RequestScreenshot(TEXT("R34BodyNose.png"),false,false);
                break;
            case 18:
                Car->Posed = false;
                Car->Boom->TargetArmLength=SavedArmLength;
                Car->Boom->SetRelativeLocation(SavedArmLocation);
                Car->Boom->SetRelativeRotation(SavedArmRotation);
                Car->Camera->SetFieldOfView(SavedFov);
                if (auto* Hud=PC->GetHUD()) Hud->bShowHUD=SavedHud;
                break;
            }
            NextTime=Now+.8;
            return false;
        }
        PeakScreech = FMath::Max(PeakScreech,Car->PeakScreechLevel());
        PeakMarks = FMath::Max(PeakMarks,Car->SkidMarkCount());
        auto* Drive = Car->Drive.Get();
        const float Speed = Drive->GetForwardSpeed() * 0.036f;
        const int Gear = Drive->GetCurrentGear();
        int Contact = 0;
        for (int I=0; I<Drive->GetNumWheels(); ++I)
            if (Drive->GetWheelState(I).bInContact) ++Contact;
        {
            float SlipLong=0,SkidLat=0,SlipAngle=0;
            for (int I=0; I<Drive->GetNumWheels(); ++I)
            {
                const auto& WS=Drive->GetWheelState(I);
                SlipLong=FMath::Max(SlipLong,FMath::Abs(WS.SlipMagnitude));
                SkidLat=FMath::Max(SkidLat,FMath::Abs(WS.SkidMagnitude));
                SlipAngle=FMath::Max(SlipAngle,FMath::Abs(WS.SlipAngle));
            }
            Test.AddInfo(FString::Printf(TEXT("Stage %d: %.1f km/h, gear %d, %.0f rpm, %d planted, longSlip %.0f, latSkid %.0f, slipAngle %.1f, screech %.2f, marks %d"),
                Step,Speed,Gear,Drive->GetEngineRotationSpeed(),Contact,SlipLong,SkidLat,SlipAngle,Car->ScreechLevel(),Car->SkidMarkCount()));
        }
        NextTime = Now + 0.45;
        const int Stage = Step++;
        switch (Stage)
        {
        case 0:
        {
            Test.TestEqual(TEXT("All wheels supported"),Contact,4);
            const auto& Hubs = Drive->WheelSetups;
            Test.TestEqual(TEXT("R34 wheelbase (cm)"), Hubs[0].AdditionalOffset.X-Hubs[2].AdditionalOffset.X,266.5);
            Test.TestEqual(TEXT("R34 front track (cm)"), Hubs[1].AdditionalOffset.Y-Hubs[0].AdditionalOffset.Y,148.);
            Test.TestEqual(TEXT("R34 rear track (cm)"), Hubs[3].AdditionalOffset.Y-Hubs[2].AdditionalOffset.Y,149.);
            Test.TestEqual(TEXT("Four separate brake uprights"),Car->WheelUprights.Num(),4);
            Test.TestEqual(TEXT("Four separate spinning hubs"),Car->Wheels.Num(),4);
            Test.TestEqual(TEXT("Starts in first"),Gear,1);
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("R34.png"),false,false);
            Key(EKeys::W,true);
            NextTime = Now + 3.2;
            break;
        }
        case 1:
            for (int32 I=0;I<4;++I)
            {
                Test.TestTrue(TEXT("Caliper follows steering without wheel spin"),
                    FMath::IsNearlyZero(Car->WheelUprights[I]->GetRelativeRotation().Pitch,.1));
                Test.TestTrue(TEXT("Rotor spins only around the local axle"),
                    Car->Wheels[I]->GetRelativeRotation().RotateVector(FVector(0,1,0)).Equals(FVector(0,1,0),.01));
            }
            Test.TestTrue(TEXT("Accelerates in first"), Speed > 22 && Speed < 88);
            Key(EKeys::E,true);
            NextTime = Now + 2.8;
            break;
        case 2:
            Test.TestEqual(TEXT("Shift to second"),Gear,2);
            Test.TestTrue(TEXT("Road speed rises"),Speed > 55);
            {
                const Aero::FForces Air = CastChecked<UR34Movement>(Drive)->AeroState();
                Test.TestTrue(TEXT("Air drags and presses on the moving car"),
                    Air.X<0 && Air.FrontDown>0 && Air.RearDown>0);
            }
            Key(EKeys::E,false);
            Key(EKeys::W,false);
            Key(EKeys::S,true);
            NextTime = Now + 4.5;
            break;
        case 3:
            Test.AddInfo(FString::Printf(TEXT("Hard braking peaks: screech %.2f, skid marks %d"),PeakScreech,PeakMarks));
            Test.TestTrue(TEXT("Hard braking screeches tyres"),PeakScreech>0.15f);
            Test.TestTrue(TEXT("Hard braking leaves skid marks"),PeakMarks>12);
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("SkidMarks.png"),false,false);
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
            Key(EKeys::Tab,true); // Must stay in the seat while moving.
            break;
        case 11:
            Key(EKeys::Tab,false);
            Key(EKeys::C,false);
            Test.TestTrue(TEXT("Hood view"),Car->FindComponentByClass<USpringArmComponent>()->TargetArmLength==0);
            Test.TestTrue(TEXT("Handbrake applied"),Drive->GetHandbrakeInput());
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("R34Hood.png"),false,false);
            break;
        case 12:
            Key(EKeys::S,true);
            Key(EKeys::SpaceBar,false);
            NextTime = Now + 2.5;
            break;
        case 13:
        {
            Parked = Car;
            ParkedTransform = Car->GetActorTransform();
            auto BlockDoor = [&](float Side)
            {
                auto* Wall = World->SpawnActor<AActor>();
                auto* Box = NewObject<UBoxComponent>(Wall);
                Box->InitBoxExtent({20,20,90});
                Box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
                Wall->SetRootComponent(Box);
                Box->SetWorldLocation(ParkedTransform.TransformPosition({0,Side*170.,35}));
                Box->RegisterComponent();
                return Wall;
            };
            Left = BlockDoor(-1);
            Right = BlockDoor(1);
            break;
        }
        case 14:
            Key(EKeys::Tab,true);
            break;
        case 15:
            Test.TestTrue(TEXT("Both doors blocked"),Car->ExitPrompt()==TEXT("Exit blocked"));
            Key(EKeys::Tab,false);
            Left->Destroy();
            break;
        case 16:
            Key(EKeys::S,false);
            Key(EKeys::Tab,true);
            break;
        case 19:
            Right->Destroy();
            Key(EKeys::Tab,false);
            Test.TestTrue(TEXT("Same vehicle after re-entry"),Car==Parked.Get());
            Test.AddInfo(FString::Printf(TEXT("Moved %s cm while parked"),*ParkedTransform.InverseTransformPosition(Car->GetActorLocation()).ToString()));
            // It rolls a few centimetres between the foot brake and the handbrake.
            Test.TestTrue(TEXT("Parked position preserved"),
                Car->GetActorLocation().Equals(ParkedTransform.GetLocation(),5));
            Test.TestTrue(TEXT("Heading preserved"),
                Car->GetActorRotation().Equals(ParkedTransform.Rotator(),1));
            Test.TestEqual(TEXT("Still in reverse"),Gear,-1);
            Test.TestTrue(TEXT("Hood view retained"),Car->FindComponentByClass<USpringArmComponent>()->TargetArmLength==0);
            Key(EKeys::C,true);
            break;
        case 20:
            Key(EKeys::C,false);
            Test.TestTrue(TEXT("Driver eye inside cabin"),Car->FindComponentByClass<USpringArmComponent>()->GetRelativeLocation().X<0);
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("Driver.png"),false,false);
            break;
        case 21:
            Key(EKeys::C,true);
            break;
        case 22:
            Key(EKeys::C,false);
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("SkylineFront.png"),false,false);
            break;
        case 23:
            Key(EKeys::F6,true);
            NextTime = Now + 4.5;
            break;
        case 24:
        {
            Key(EKeys::F6,false);
            const auto& Sky = World->GetAuthGameMode<ASimGameMode>()->Weather;
            Test.TestTrue(TEXT("Shower reaches the road"),Sky.Rain>.95f && Sky.Wetness>.1f && Sky.Grip()<.96f);
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("Shower.png"),false,false);
            break;
        }
        case 25:
            Key(EKeys::F6,true);
            NextTime = Now + 4;
            break;
        case 26:
        {
            Key(EKeys::F6,false);
            const auto& Sky = World->GetAuthGameMode<ASimGameMode>()->Weather;
            Test.TestTrue(TEXT("Fog follows rain on wet pavement"),Sky.Mist>.95f && Sky.Rain==0 && Sky.Wetness>.1f);
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("Mist.png"),false,false);
            break;
        }
        case 27:
        case 30:
        {
            // Use identical pavement, pose and initial velocity for both braking runs.
            auto& Sky = World->GetAuthGameMode<ASimGameMode>()->Weather;
            Sky.Mode = Stage==27 ? FSimWeather::Clear : FSimWeather::Shower;
            Sky.Mist = 0;
            Sky.Wetness = Sky.Rain = Stage==27 ? 0.f : 1.f;
            Car->SetActorLocationAndRotation(ParkedTransform.GetLocation(),ParkedTransform.Rotator(),
                false,nullptr,ETeleportType::TeleportPhysics);
            Key(EKeys::S,true);
            NextTime = Now + 1.;
            break;
        }
        case 28:
        case 31:
        {
            BrakeStart = Car->GetActorLocation();
            auto* Body = CastChecked<UBoxComponent>(Car->GetRootComponent());
            Body->SetPhysicsLinearVelocity(Car->GetActorForwardVector()*(60./.036));
            NextTime = Now + 5.;
            break;
        }
        case 29:
        case 32:
        {
            const double Metres = FVector::Dist2D(Car->GetActorLocation(),BrakeStart)*.01;
            Test.AddInfo(FString::Printf(TEXT("60 km/h braking distance %.2f m"),Metres));
            Test.TestTrue(TEXT("Car stopped"),FMath::Abs(Speed)<2 && Metres>3);
            if (Stage==29) DryDistance = Metres;
            else
            {
                Key(EKeys::S,false);
                Test.TestTrue(TEXT("Wet stop takes longer"),Metres>DryDistance*1.05);
                Test.TestTrue(TEXT("Drive consumes fuel"),Car->Systems.Fuel<65);
                Key(EKeys::M,true);
                Key(EKeys::Seven,true);
                Key(EKeys::Eight,true);
                NextTime = Now+2;
            }
            break;
        }
        case 33:
            Key(EKeys::Seven,false);
            Key(EKeys::Eight,false);
            Key(EKeys::M,false);
            Test.TestTrue(TEXT("Pressure drops and coolant leaks"),Car->Systems.Pressure<2.1 && Car->Systems.Leak);
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("R34Systems.png"),false,false);
            Key(EKeys::P,true);
            break;
        case 34:
            Key(EKeys::P,false);
            Test.TestTrue(TEXT("Running engine blocks repair"),Car->Systems.Leak);
            Key(EKeys::I,true);
            break;
        case 35:
            Key(EKeys::I,false);
            Key(EKeys::P,true);
            break;
        case 36:
            Key(EKeys::P,false);
            Test.TestTrue(TEXT("Service restores tires and fuel"),!Car->Systems.Running && !Car->Systems.Puncture &&
                !Car->Systems.Leak && Car->Systems.Fuel==65);
            Key(EKeys::W,true);
            NextTime = Now+1;
            break;
        case 37:
            Test.TestTrue(TEXT("No power with ignition off"),FMath::Abs(Speed)<2);
            Key(EKeys::W,false);
            Key(EKeys::I,true);
            NextTime = Now+2;
            break;
        case 38:
            Key(EKeys::I,false);
            Test.TestTrue(TEXT("Engine starts after repair"),Car->Systems.Running);
            Key(EKeys::W,true);
            NextTime = Now+2;
            break;
        case 39:
            Key(EKeys::W,false);
            Test.TestTrue(TEXT("Torque restored"),FMath::Abs(Speed)>4);
            Key(EKeys::S,true);
            Key(EKeys::SpaceBar,true);
            NextTime = Now+3.0;
            break;
        case 40:
            Key(EKeys::S,false);
            Key(EKeys::SpaceBar,false);
            Test.TestTrue(TEXT("Stopped for clutch check"),FMath::Abs(Speed)<2);
            ClutchStartGear = Drive->GetTargetGear();
            Key(EKeys::LeftShift,true);
            NextTime = Now+0.5;
            break;
        case 41:
            Test.TestTrue(TEXT("Clutch pedal opens the driveline"),Car->IsClutchHeld() && Drive->GetTargetGear()==0);
            Key(EKeys::W,true);
            NextTime = Now+2.2;
            break;
        case 42:
            Test.AddInfo(FString::Printf(TEXT("Clutch neutral: %.0f rpm at %.1f km/h"),Drive->GetEngineRotationSpeed(),Speed));
            Test.TestTrue(TEXT("Clutch lets engine rev without driving wheels"),
                Car->IsClutchHeld() && FMath::Abs(Speed)<2 && Drive->GetEngineRotationSpeed()>1150.f);
            Key(EKeys::E,true);
            break;
        case 43:
            Key(EKeys::E,false);
            Key(EKeys::E,true);
            break;
        case 44:
            Key(EKeys::E,false);
            Test.TestTrue(TEXT("Gear can be preselected with clutch held"),
                Car->IsClutchHeld() && Drive->GetTargetGear()==0);
            Key(EKeys::LeftShift,false);
            NextTime = Now+2.2;
            break;
        case 45:
            Key(EKeys::W,false);
            Test.AddInfo(FString::Printf(TEXT("After clutch release: target gear %d, %.1f km/h"),Drive->GetTargetGear(),Speed));
            Test.TestTrue(TEXT("Releasing clutch engages the selected gear and drives"),
                !Car->IsClutchHeld() && Drive->GetTargetGear()>ClutchStartGear && FMath::Abs(Speed)>4);
            PeakScreech = FMath::Max(PeakScreech,Car->PeakScreechLevel());
            PeakMarks = FMath::Max(PeakMarks,Car->SkidMarkCount());
            Test.TestTrue(TEXT("Skid marks were laid down"),PeakMarks>12);
            Test.AddInfo(FString::Printf(TEXT("Tire effects: peak screech %.2f, skid mark instances %d"),PeakScreech,PeakMarks));
            Key(EKeys::S,true);
            Key(EKeys::SpaceBar,true);
            NextTime = Now+3.0;
            break;
        case 46:
            Key(EKeys::S,false);
            Key(EKeys::SpaceBar,false);
            Test.TestTrue(TEXT("Stopped for cabin look check"),FMath::Abs(Speed)<2);
            Key(EKeys::C,true);
            break;
        case 47:
            Key(EKeys::C,false);
            Key(EKeys::C,true);
            break;
        case 48:
            Key(EKeys::C,false);
            Key(EKeys::C,true);
            break;
        case 49:
            Key(EKeys::C,false);
            Test.TestTrue(TEXT("Driver view for mouse look"),Car->Inside());
            Test.TestNotNull(TEXT("Fuel needle"),Car->FuelNeedle.Get());
            Test.TestNotNull(TEXT("Coolant needle"),Car->CoolantNeedle.Get());
            Test.TestNotNull(TEXT("Oil-pressure needle"),Car->OilNeedle.Get());
            Test.TestTrue(TEXT("Fuel gauge follows tank level"), FMath::IsNearlyEqual(
                Car->FuelNeedle->GetRelativeRotation().Roll, -135+100*FMath::Clamp(Car->Systems.Fuel/65.f,0.f,1.f),.1));
            Test.TestTrue(TEXT("Coolant gauge follows engine temperature"), FMath::IsNearlyEqual(
                Car->CoolantNeedle->GetRelativeRotation().Roll, 145-110*FMath::Clamp((Car->Systems.Coolant-40)/90.f,0.f,1.f),.1));
            Test.TestTrue(TEXT("Odometer accumulated distance"),Car->DistanceKm>0);
            Test.TestTrue(TEXT("Oil pressure follows engine state"),FMath::IsNearlyEqual(
                Car->OilNeedle->GetRelativeRotation().Roll, FRotator::NormalizeAxis(-128-104*FMath::Clamp(
                    Car->Systems.OilPressure(Car->Drive->GetEngineRotationSpeed())/8.f,0.f,1.f)),.1));
            if (FApp::CanEverRender())
            {
                Test.TestEqual(TEXT("Two side mirror captures"),Car->SideMirrors.Num(),2);
                if (Test.TestEqual(TEXT("Three physical mirror surfaces"),Car->MirrorSurfaces.Num(),3)
                    && Car->RearView && Car->SideMirrors.Num()==2)
                {
                    const FVector Eye = Car->Camera->GetComponentLocation();
                    for (int32 Index=0;Index<3;++Index)
                    {
                        const auto* Surface = Car->MirrorSurfaces[Index].Get();
                        const auto* Capture = Index==0 ? Car->RearView.Get() : Car->SideMirrors[Index-1].Get();
                        if (!Test.TestTrue(TEXT("Driver eye sees mirror face"),Car->CaptureMirror(Index,Eye))) continue;
                        const FVector Origin = Surface->GetComponentLocation();
                        const FVector Normal = -Surface->GetForwardVector();
                        Test.TestTrue(TEXT("Mirror camera reflects eye across glass"),
                            (Capture->GetComponentLocation()-(Eye-2*FVector::DotProduct(Eye-Origin,Normal)*Normal)).Size()<.1);
                        Test.TestTrue(TEXT("Mirror camera uses off-axis projection"),Capture->bUseCustomProjectionMatrix);
                    }
                }
            }


            Mouse(EKeys::MouseX,120.f);
            Mouse(EKeys::MouseY,60.f);
            NextTime = Now+0.25;
            break;
        case 50:
            Test.AddInfo(FString::Printf(TEXT("Car mouse look yaw %.2f, pitch %.2f"),Car->GetLookYaw(),Car->GetLookPitch()));
            Test.TestTrue(TEXT("Mouse looks around the car cabin"),Car->GetLookYaw()>1.f && Car->GetLookPitch()>0.5f);
            Key(EKeys::H,true);
            break;
        case 51:
            Key(EKeys::H,false);
            Test.TestTrue(TEXT("H recenters car view"),FMath::Abs(Car->GetLookYaw())<.01f && FMath::Abs(Car->GetLookPitch())<.01f);
            if (FApp::CanEverRender())
            {
                Car->PanelOpen = false;
                Car->ToggleCabinHud();
                auto& Weather = World->GetAuthGameMode<ASimGameMode>()->Weather;
                Weather.Mode = FSimWeather::Clear;
                NextTime=Now+4;
                break;
            }
            return true;
        case 52:
            FScreenshotRequest::RequestScreenshot(TEXT("R34Cabin.png"),false,false);
            NextTime=Now+.5;
            break;
        case 53:
            Car->ApplyLookInput(-105.f,-112.f);
            NextTime=Now+1;
            break;
        case 54:
            FScreenshotRequest::RequestScreenshot(TEXT("R34CabinConsole.png"),false,false);
            NextTime=Now+.5;
            break;
        case 55:
            Car->RecenterLook();
            Car->ApplyLookInput(150.f,0.f);
            NextTime=Now+1;
            break;
        case 56:
            FScreenshotRequest::RequestScreenshot(TEXT("R34MirrorInterior.png"),false,false);
            NextTime=Now+.5;
            break;
        case 57:
            Car->RecenterLook();
            Car->ApplyLookInput(-95.f,95.f);
            NextTime=Now+1;
            break;
        case 58:
            FScreenshotRequest::RequestScreenshot(TEXT("R34MirrorCenter.png"),false,false);
            NextTime=Now+.5;
            break;
        case 59:
            Car->ToggleCabinHud();
            Car->RecenterLook();
            return true;
        }
        return false;
    }
private:
    FAutomationTestBase& Test;
    int Step = 0;
    int PhotoStage = 0;
    float SavedArmLength=0,SavedFov=0;
    FVector SavedArmLocation;
    FRotator SavedArmRotation;
    bool SavedHud=true;
    double NextTime = 0;
    TWeakObjectPtr<ASkyline> Parked;
    TWeakObjectPtr<AActor> Left, Right;
    FTransform ParkedTransform;
    FVector BrakeStart;
    double DryDistance = 0;
    float PeakScreech = 0;
    int32 PeakMarks = 0, ClutchStartGear = 0;
};

bool FDriveTest::RunTest(const FString& Parameters)
{
    // Exercise the procedural tire-squeal generator even when audio is disabled.
    if (auto* Screech = NewObject<UTireScreechSound>(GetTransientPackage()))
    {
        for (int32 I=0; I<4; ++I) { Screech->Slide[I].Store(2.f); Screech->Load[I].Store(1.f); }
        Screech->Speed.Store(20.f);
        Screech->TargetGain.Store(1.f);
        TArray<uint8> Audio;
        Screech->OnGeneratePCMAudio(Audio,4096);
        const int16* Samples = reinterpret_cast<const int16*>(Audio.GetData());
        int32 Peak = 0;
        bool bNonZero = false;
        for (int32 I=0; I<Audio.Num()/2; ++I)
        {
            Peak = FMath::Max(Peak,FMath::Abs((int32)Samples[I]));
            bNonZero |= Samples[I]!=0;
        }
        TestTrue(TEXT("Tire screech synthesizer produces bounded audio"),Audio.Num()==8192 && bNonZero && Peak>500 && Peak<32767);
        for (auto& Slide : Screech->Slide) Slide.Store(0.f);
        Screech->OnGeneratePCMAudio(Audio,30000);
        Samples = reinterpret_cast<const int16*>(Audio.GetData());
        TestTrue(TEXT("Tire screech fades to silence"),FMath::Abs((int32)Samples[Audio.Num()/2-1])<40);
    }
    FRoadSystems Motor;
    Motor.Leak = true;
    for (int I=0; I<170; ++I) Motor.Advance(.1f,1,25,20);
    TestTrue(TEXT("Leak derates torque"),Motor.Power()<.5f && Motor.Power()>0);
    for (int I=0; I<40; ++I) Motor.Advance(.1f,1,25,20);
    Motor.Ignition();
    TestTrue(TEXT("Seized engine blocks restart"),Motor.Seized && Motor.Starter==0 && !Motor.Running);
    Motor = {};
    Motor.Fuel = .00001f;
    Motor.Advance(.1f,1,0,21);
    TestTrue(TEXT("Empty tank stops engine"),!Motor.Running);
    FSimWeather Sky;
    for (int I=0; I<2200; ++I) Sky.Advance(.1f);
    TestTrue(TEXT("Automatic front saturates pavement"),Sky.Grip()<.61f && Sky.Wind(200).Size()>Sky.Wind(0).Size());
    for (int I=0; I<1400; ++I) Sky.Advance(.1f);
    TestTrue(TEXT("Mist persists while pavement drains"),Sky.Mist==1 && Sky.Wetness>.5f);
    for (int I=0; I<1800; ++I) Sky.Advance(.1f);
    TestTrue(TEXT("Dry traction returns"),Sky.Grip()==1 && Sky.Wind(200).IsZero());
    ADD_LATENT_AUTOMATION_COMMAND(FDriveSequence(*this));
    return true;
}
#endif
