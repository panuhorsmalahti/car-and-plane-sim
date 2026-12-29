#if WITH_DEV_AUTOMATION_TESTS
#include "Skyline.h"
#include "R34Suspension.h"
#include "Walker.h"
#include "SimGameMode.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSuspensionTest, "Simulation.Drive.Suspension",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

class FSuspensionSequence final : public IAutomationLatentCommand
{
public:
    explicit FSuspensionSequence(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        UWorld* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        if (PC && !Car) Car = Cast<ASkyline>(PC->GetPawn());
        if (!PC || !Car)
        {
            Test.AddError(TEXT("Launch Entry?Drive to run the suspension test"));
            return true;
        }
        auto Key = [PC](FKey Button, bool Pressed)
        {
            PC->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0),
                Button, Pressed ? IE_Pressed : IE_Released, Pressed ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
        };
        auto* Move = CastChecked<UR34Movement>(Car->Drive);
        auto* Chassis = CastChecked<UBoxComponent>(Car->GetRootComponent());
        const double Now = World->GetTimeSeconds();
        if (Start<0) Start = Now;
        const double T = Now-Start;
        FR34Corner C[4];
        float Total = 0;
        for (int32 I=0; I<4; ++I) { C[I] = Move->Corner(I); Total += C[I].TireLoad; }
        const float Front = (C[0].Travel+C[1].Travel)*.5f, Rear = (C[2].Travel+C[3].Travel)*.5f;
        auto Report = [&](const TCHAR* What)
        {
            Test.AddInfo(FString::Printf(TEXT("%s: travel %.2f %.2f %.2f %.2f cm, load %.0f %.0f %.0f %.0f N, camber %.2f %.2f %.2f %.2f, %.1f km/h, height %.1f"),
                What,C[0].Travel,C[1].Travel,C[2].Travel,C[3].Travel,C[0].TireLoad,C[1].TireLoad,C[2].TireLoad,C[3].TireLoad,
                C[0].Camber,C[1].Camber,C[2].Camber,C[3].Camber,Move->GetForwardSpeed()*.036f,Car->GetActorLocation().Z));
        };

        switch (Step)
        {
        case 0: // Settle at rest.
            if (T<4) return false;
            Report(TEXT("At rest"));
            for (int32 I=0; I<4; ++I)
            {
                Test.TestTrue(TEXT("Corner near design height"),FMath::Abs(C[I].Travel)<1.5f);
                Test.TestTrue(TEXT("Tire on road"),C[I].Contact);
            }
            Test.TestTrue(TEXT("Tires carry the car"),FMath::Abs(Total-Chassis->GetMass()*9.81f)<600);
            Test.TestTrue(TEXT("Nose heavy"),C[0].TireLoad+C[1].TireLoad>C[2].TireLoad+C[3].TireLoad);
            RestPitch = Car->GetActorRotation().Pitch;
            Key(EKeys::W,true);
            break;
        case 1: // Squat under power.
            MaxSquat = FMath::Max(MaxSquat,Rear-Front);
            if (T<6.5) return false;
            Report(TEXT("Accelerating"));
            Test.TestTrue(TEXT("Rear squats under power"),MaxSquat>.4f);
            Key(EKeys::W,false);
            Key(EKeys::S,true);
            break;
        case 2: // Dive under braking.
            MaxDive = FMath::Max(MaxDive,Front-Rear);
            if (T<8) return false;
            Report(TEXT("Braking"));
            Test.TestTrue(TEXT("Nose dives under braking"),MaxDive>.8f);
            Key(EKeys::S,false);
            Key(EKeys::W,true);
            break;
        case 3:
            if (T<11) return false;
            Key(EKeys::D,true);
            break;
        case 4: // A right-hand bend loads the left side.
        {
            const float Roll = ((C[0].Travel-C[1].Travel)+(C[2].Travel-C[3].Travel))*.5f;
            MaxRoll = FMath::Max(MaxRoll,Roll);
            if (T<13) return false;
            Report(TEXT("Cornering right"));
            Test.TestTrue(TEXT("Body rolls outward"),MaxRoll>1.f);
            Key(EKeys::D,false);
            Key(EKeys::W,false);
            // Lift the car clear of the road to check full droop.
            Chassis->SetEnableGravity(false);
            Car->SetActorLocationAndRotation(Car->GetActorLocation()+FVector(0,0,120),
                FRotator(0,Car->GetActorRotation().Yaw,0),false,nullptr,ETeleportType::TeleportPhysics);
            Chassis->SetPhysicsLinearVelocity(FVector::ZeroVector);
            Chassis->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
            break;
        }
        case 5:
            Chassis->WakeAllRigidBodies();
            if (T<15) return false;
            Report(TEXT("Airborne"));
            for (int32 I=0; I<4; ++I)
            {
                Test.TestTrue(TEXT("Wheel hangs at droop"),C[I].Travel<-6.f);
                Test.TestTrue(TEXT("No load in the air"),!C[I].Contact && C[I].TireLoad==0);
            }
            if (FApp::CanEverRender())
            {
                const FTransform Frame = Car->GetActorTransform();
                const FVector Eye = Frame.TransformPosition({245,205,-48});
                const FVector Look = Frame.TransformPosition({128,62,-22});
                Camera = World->SpawnActor<ACameraActor>(Eye,(Look-Eye).Rotation());
                Camera->GetCameraComponent()->SetFieldOfView(48);
                Camera->GetCameraComponent()->bConstrainAspectRatio = false;
                auto& Exposure = Camera->GetCameraComponent()->PostProcessSettings;
                Exposure.bOverride_AutoExposureMethod = true;
                Exposure.AutoExposureMethod = AEM_Manual;
                Exposure.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
                Exposure.AutoExposureApplyPhysicalCameraExposure = false;
                Exposure.bOverride_AutoExposureBias = true;
                Exposure.AutoExposureBias = .4f;
                auto* Lamp = NewObject<UPointLightComponent>(Camera);
                Lamp->SetupAttachment(Camera->GetRootComponent());
                Lamp->SetIntensity(1500);
                Lamp->SetAttenuationRadius(600);
                Lamp->RegisterComponent();
                PC->SetViewTarget(Camera);
            }
            break;
        case 6:
            if (T<16.5) return false;
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("SuspensionArch.png"),false,false);
            break;
        case 7: // Hide the front-right wheel to inspect the upright and links.
            if (T<17) return false;
            Car->Wheels[1]->SetVisibility(false,true);
            break;
        case 8:
            if (T<18) return false;
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("SuspensionFront.png"),false,false);
            break;
        case 9:
            if (T<18.5) return false;
            Car->Wheels[1]->SetVisibility(true,true);
            Car->Wheels[3]->SetVisibility(false,true);
            if (Camera)
            {
                const FTransform Frame = Car->GetActorTransform();
                const FVector Eye = Frame.TransformPosition({-245,205,-48});
                Camera->SetActorLocationAndRotation(Eye,(Frame.TransformPosition({-138,62,-22})-Eye).Rotation());
            }
            break;
        case 10:
            if (T<20) return false;
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("SuspensionRear.png"),false,false);
            break;
        case 11: // Drop it: the bump stops and dampers must catch the car.
            if (T<20.5) return false;
            Car->Wheels[3]->SetVisibility(true,true);
            PC->SetViewTarget(Car);
            Chassis->SetEnableGravity(true);
            Chassis->WakeAllRigidBodies();
            break;
        case 12:
            for (int32 I=0; I<4; ++I) MaxLanding = FMath::Max(MaxLanding,C[I].Travel);
            if (T<26) return false;
            Report(TEXT("Landed"));
            Test.AddInfo(FString::Printf(TEXT("Peak jounce on landing %.1f cm"),MaxLanding));
            Test.TestTrue(TEXT("Landing uses the travel"),MaxLanding>5.f && MaxLanding<=R34Suspension::Jounce+.01f);
            Test.TestTrue(TEXT("Settles upright"),Car->GetActorUpVector().Z>.98f && FMath::Abs(Front)<1.5f && FMath::Abs(Rear)<1.5f);
            Key(EKeys::F8,true);
            break;
        case 13:
        {
            if (T<27) return false;
            Key(EKeys::F8,false);
            auto* Walker = Cast<AWalker>(PC->GetPawn());
            Test.TestTrue(TEXT("F8 leaves the car on foot"),Walker!=nullptr);
            Test.TestTrue(TEXT("F8 arrives at the 737 door"),Walker && Walker->NearbyJet()!=nullptr);
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("TeleportToJet.png"),false,false);
            break;
        }
        default:
            return T>28;
        }
        ++Step;
        return false;
    }
private:
    FAutomationTestBase& Test;
    ASkyline* Car = nullptr;
    ACameraActor* Camera = nullptr;
    int32 Step = 0;
    double Start = -1;
    float RestPitch = 0, MaxSquat = 0, MaxDive = 0, MaxRoll = 0, MaxLanding = 0;
};

bool FSuspensionTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FSuspensionSequence(*this));
    return true;
}
#endif
