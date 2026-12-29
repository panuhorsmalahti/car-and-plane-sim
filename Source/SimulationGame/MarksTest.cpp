#if WITH_DEV_AUTOMATION_TESTS
#include "Helsinki.h"
#include "SimGameMode.h"
#include "Skyline.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMarksTest,"Simulation.Drive.Marks",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// Slides sideways on grass, across the runway and on grass again, then turns every camera with the mouse.
class FMarksSequence final : public IAutomationLatentCommand
{
public:
    explicit FMarksSequence(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        auto* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        auto* Car = PC ? Cast<ASkyline>(PC->GetPawn()) : nullptr;
        if (!Test.TestNotNull(TEXT("Start with --drive"),Car)) return true;
        const double Now = World->GetTimeSeconds();
        if (Watch) Squeal = FMath::Max(Squeal,Car->ScreechLevel());
        if (Now<Next) return false;
        Watch = false;
        if (Stage>=9) return Look(*PC,*Car,Now);
        // The last starts on the bare soil along the runway.
        const FVector2D Spots[] = {{250000,Helsinki::Runway+8000},{250000,Helsinki::Runway-1000},{250000,Helsinki::Runway+3200}};
        auto* Chassis = CastChecked<UBoxComponent>(Car->GetRootComponent());
        const int32 Spot = Stage/3;
        switch (Stage++%3)
        {
        case 0:
            Car->PlaceAt(FTransform(FRotator::ZeroRotator,FVector(Spots[Spot],62)));
            Next = Now+1;
            break;
        case 1:
            Before = Car->SkidMarkCount();
            SmokeBefore = Car->SmokePuffs();
            MudBefore = Car->MudTrackCount();
            Squeal = 0;
            Chassis->SetPhysicsLinearVelocity(FVector(300,1500,0));
            Next = Now+4;
            Watch = true;
            break;
        case 2:
        {
            const bool Hard = Spot==1;
            const int32 Laid = Car->SkidMarkCount()-Before;
            const auto& Map = World->GetAuthGameMode<ASimGameMode>()->Map;
            const FVector2D At(Car->GetActorLocation());
            const double Slid = FVector2D::Distance(At,Spots[Spot]);
            const int32 Muddy = Car->MudTrackCount()-MudBefore;
            Test.AddInfo(FString::Printf(TEXT("%s: slid %.1f m sideways, %d rubber marks, %d mud tracks, squeal %.2f"),
                Hard ? TEXT("Runway") : TEXT("Grass"),Slid/100,Laid,Muddy,Squeal));
            (Hard ? Runway : Grass) = Slid;
            Test.TestTrue(TEXT("The car slid"),Slid>400);
            Test.TestTrue(TEXT("Still on the same ground"),Map.Firm(At)==Hard && Map.Firm(Spots[Spot])==Hard);
            if (Hard)
            {
                Test.TestTrue(TEXT("Tarmac takes rubber and no mud"),Laid>12 && Muddy==0);
                Test.TestEqual(TEXT("There is no grass to press on tarmac"),World->GetAuthGameMode<ASimGameMode>()->Trod.Pressed(At),0.f);
                Test.TestTrue(TEXT("Burning tyres smoke"),Car->SmokePuffs()-SmokeBefore>12);
                Test.TestTrue(TEXT("Tyres squeal on tarmac"),Squeal>.4f);
            }
            else
            {
                Test.TestTrue(TEXT("Grass takes mud and no rubber"),Laid==0 && Muddy>12);
                // The wheels lay the grass down, and most of it stays. A footprint is gone after half a minute.
                auto* Game = World->GetAuthGameMode<ASimGameMode>();
                auto Deepest = [&] { float Down = 0; for (int32 I=-40; I<=40; ++I) Down = FMath::Max(Down,Game->Trod.Pressed(At+FVector2D(I*5,(I%2)*75))); return Down; };
                const FVector2D Foot = At+FVector2D(0,600);
                Game->Trod.Press(Foot,Foot,20,.85f,0);
                const float Wheel = Deepest(), Step = Game->Trod.Pressed(Foot), Under = Game->Trod.Brushed(At);
                Game->Trod.Follow(*Game,PC->PlayerCameraManager->GetCameraLocation(),30);
                Test.AddInfo(FString::Printf(TEXT("Grass under the wheels %.2f, later %.2f; footprint %.2f, later %.2f; under the car %.2f"),Wheel,Deepest(),Step,Game->Trod.Pressed(Foot),Under));
                Test.TestTrue(TEXT("Wheels and feet press the grass"),Wheel>.9f && Step>.75f && Under>.5f);
                Test.TestTrue(TEXT("Tracks last and footprints do not"),Deepest()>.45f && Game->Trod.Pressed(Foot)<.05f);
                Test.TestTrue(TEXT("Grass leaves mud on the car"),Car->Grime[1]>0 && Car->Grime[0]>.1f);
                Test.TestEqual(TEXT("No tyre smoke on grass"),Car->SmokePuffs()-SmokeBefore,0);
                Test.TestEqual(TEXT("Tyres are quiet on grass"),Squeal,0.f);
            }
            if (Spot==2) Test.TestTrue(TEXT("The car slides much farther on grass"),Grass>1.6*Runway);
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(Hard ? TEXT("MarksRunway.png") : TEXT("MarksGrass.png"),true,false);
            Next = Now+.5;
            break;
        }
        }
        return false;
    }
private:
    int32 SmokeBefore = 0;
    // Four views; in each the mouse turns the camera and H brings it back.
    bool Look(APlayerController& PC,ASkyline& Car,double Now)
    {
        const int32 Step = Stage-9, View = Step/3;
        if (View==4)
        {
            // Rolling along, the chase camera returns behind the car by itself.
            if (Step%3==0)
            {
                CastChecked<UBoxComponent>(Car.GetRootComponent())->SetPhysicsLinearVelocity(Car.GetActorForwardVector()*2000);
                Car.ApplyLookInput(300,0);
                ++Stage;
                Next = Now+5;
                return false;
            }
            Test.TestTrue(TEXT("The chase camera swings back"),FMath::Abs(Car.GetLookYaw())<3);
            return true;
        }
        const auto* Eye = PC.PlayerCameraManager.Get();
        const FRotator Facing = (Eye->GetCameraRotation()-Car.GetActorRotation()).GetNormalized();
        switch (Step%3)
        {
        case 0:
            From = Facing; EyeWas = Eye->GetCameraLocation();
            for (const auto& Move : {TPair<FKey,float>(EKeys::MouseX,1500.f),TPair<FKey,float>(EKeys::MouseY,-300.f)})
                PC.InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),Move.Key,Move.Value,1/60.f,1,FPlatformTime::Cycles64()));
            Next = Now+.5;
            break;
        case 1:
        {
            const double Turned = FRotator::NormalizeAxis(Facing.Yaw-From.Yaw), Moved = FVector::Dist(EyeWas,Eye->GetCameraLocation())/100;
            Test.AddInfo(FString::Printf(TEXT("View %d: mouse turned the camera %.0f degrees across, %.0f down, moving it %.1f m"),View,Turned,From.Pitch-Facing.Pitch,Moved));
            Test.TestTrue(TEXT("The mouse turns the view"),Turned>8 && Facing.Pitch<From.Pitch-1);
            // Chase and front quarter cameras circle the car, the others turn on the spot.
            Test.TestTrue(TEXT("Outside views go round the car"),(View==0 || View==3)==(Moved>1));
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Look%d.png"),View),true,false);
            Next = Now+.5;
            break;
        }
        case 2:
            Car.RecenterLook();
            Test.TestTrue(TEXT("The view centres again"),Car.GetLookYaw()==0 && Car.GetLookPitch()==0);
            Car.NextView();
            Next = Now+.5;
            break;
        }
        ++Stage;
        return false;
    }

    FAutomationTestBase& Test;
    int32 Stage = 0, Before = 0, MudBefore = 0;
    double Next = 3, Grass = 0, Runway = 0;
    float Squeal = 0;
    bool Watch = false;
    FRotator From = FRotator::ZeroRotator;
    FVector EyeWas = FVector::ZeroVector;
};

bool FMarksTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FMarksSequence(*this));
    return true;
}
#endif
