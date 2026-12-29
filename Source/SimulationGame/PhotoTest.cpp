#if WITH_DEV_AUTOMATION_TESTS
#include "PhotoMode.h"
#include "SimGameMode.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPhotoTest,"Simulation.Menu.Photo",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

class FPhotoSequence final : public IAutomationLatentCommand
{
public:
    explicit FPhotoSequence(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        const double Now = FPlatformTime::Seconds();
        if (Now<Next) return false;
        auto* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        auto* Game = World ? World->GetAuthGameMode<ASimGameMode>() : nullptr;
        if (!PC || !Game || !PC->GetPawn()) return false;
        auto Hold = [PC](FKey Key,bool Down)
        {
            PC->InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),Key,
                Down ? IE_Pressed : IE_Released,Down ? 1.f : 0.f,false,FPlatformTime::Cycles64()));
        };
        auto Tap = [&](FKey Key) { Hold(Key,true); Hold(Key,false); };
        auto* Photo = Game->Photo.Get();
        Next = Now+.6;
        switch (Stage++)
        {
        case 0: Next = Now+2.5; break;
        case 1: Clock = World->GetTimeSeconds(); Tap(EKeys::F10); break;
        case 2:
            if (!Test.TestNotNull(TEXT("F10 opens photo mode"),Photo)) return true;
            Test.TestTrue(TEXT("Time stands still"),World->IsPaused());
            Test.TestTrue(TEXT("Looks through its own camera"),PC->GetViewTarget()==Photo);
            From = Photo->GetActorLocation();
            Hold(EKeys::E,true);
            Hold(EKeys::S,true);
            Next = Now+1.5;
            break;
        case 3:
            Hold(EKeys::E,false);
            Hold(EKeys::S,false);
            Test.TestTrue(TEXT("Moves while the game stands still"),FVector::Dist(From,Photo->GetActorLocation())>150);
            Test.TestTrue(TEXT("The view follows"),PC->PlayerCameraManager->GetCameraLocation().Equals(Photo->GetActorLocation(),60));
            Photo->Turn(APhotoMode::Focal,100);
            Test.TestEqual(TEXT("Longest lens"),Photo->Values[APhotoMode::Focal],300.f);
            Photo->Values[APhotoMode::Focal] = 50;
            Photo->Turn(APhotoMode::Aperture,-100);
            Tap(EKeys::Down);
            break;
        case 4:
            Test.TestTrue(TEXT("50 mm on full frame sees 39.6 degrees"),FMath::IsNearlyEqual(Photo->GetCameraComponent()->FieldOfView,39.6f,.1f));
            Test.TestTrue(TEXT("Widest aperture"),FMath::IsNearlyEqual(Photo->GetCameraComponent()->PostProcessSettings.DepthOfFieldFstop,1.2f,.01f));
            Test.TestEqual(TEXT("Arrows choose a dial"),Photo->Row,1);
            if (FApp::CanEverRender()) Test.TestTrue(TEXT("Auto focus finds something"),Photo->Distance>20 && Photo->Distance<=200000);
            // A portrait of the car.
            Photo->SetActorLocation(PC->GetPawn()->GetActorTransform().TransformPosition({560,-330,50}));
            Photo->Point(PC->GetPawn()->GetActorTransform().TransformPosition({200,-40,10}));
            Next = Now+3;
            break;
        case 5:
            Test.AddInfo(FString::Printf(TEXT("Focus at %.2f m"),Photo->Distance/100));
            if (FApp::CanEverRender())
            {
                Test.TestTrue(TEXT("Focused on the nose of the car"),Photo->Distance>300 && Photo->Distance<560);
                FScreenshotRequest::RequestScreenshot(TEXT("Photo_Panel.png"),false,false);
            }
            break;
        case 6:
            Tap(EKeys::Enter);
            Next = Now+3;
            break;
        case 7:
            if (FApp::CanEverRender()) Test.TestTrue(TEXT("The photo is saved"),IFileManager::Get().FileSize(*Photo->Saved)>50000);
            Tap(EKeys::Escape);
            break;
        case 8:
            Test.TestTrue(TEXT("Esc goes back to the game"),!Photo && !World->IsPaused() && !Game->Front.Open() && PC->GetViewTarget()==PC->GetPawn());
            Test.TestTrue(TEXT("No time was lost"),World->GetTimeSeconds()-Clock<3);
            return true;
        }
        return false;
    }
private:
    FAutomationTestBase& Test;
    int32 Stage = 0;
    double Next = 0, Clock = 0;
    FVector From = FVector::ZeroVector;
};

bool FPhotoTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FPhotoSequence(*this));
    return true;
}
#endif
