#if WITH_DEV_AUTOMATION_TESTS
#include "Helsinki.h"
#include "HelsinkiTraffic.h"
#include "SimGameMode.h"
#include "Walker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneBenchmark,"Simulation.Helsinki.Benchmark",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

class FSceneSampler final : public IAutomationLatentCommand
{
public:
    explicit FSceneSampler(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        using namespace Helsinki;
        const FVector Eyes[] = {{HomeX-730,HomeY-85,105},{-4100,Parking-670,97},{-32000,Runway-41000,30500},
            {FLakeRoad::JunctionX-2600,FLakeRoad::Y,200},{-27000,Runway,4200},{-2000,-4200,1500}};
        const FRotator Views[] = {{0,36,0},{-6,29,0},{-19,28,0},{-4,180,0},{-18,0,0},{-7,-102,0}};
        const TCHAR* Names[] = {TEXT("Home"),TEXT("Crossing"),TEXT("Approach"),TEXT("Lake"),TEXT("Final"),TEXT("Town")};
        // -BenchScene=Town measures one view.
        FString Only;
        if (FParse::Value(FCommandLine::Get(),TEXT("BenchScene="),Only))
            while (Scene<UE_ARRAY_COUNT(Eyes) && Only!=Names[Scene]) ++Scene;
        if (Scene>=UE_ARRAY_COUNT(Eyes)) return true;
        auto* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        auto* Walker = PC ? Cast<AWalker>(PC->GetPawn()) : nullptr;
        if (!Test.TestNotNull(TEXT("Start on foot"),Walker)) return true;
        const double Now = FPlatformTime::Seconds();
        if (Start==0)
        {
            Walker->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
            Walker->SetActorLocation(Eyes[Scene]);
            PC->SetControlRotation(Views[Scene]);
            Start = Now;
            Frames.Reset();
        }
        const uint64 Work = World->GetAuthGameMode<ASimGameMode>()->Traffic->UpdateCount();
        if (Last-Start<3) InitialWork = Work;
        if (Now-Start>=3 && Last-Start>=3) Frames.Add((Now-Last)*1000);
        Last = Now;
        if (Now-Start<9 || Frames.IsEmpty()) return false;
        if (!Shot)
        {
            // A still of each view for checking the look, taken after the timing window.
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Scene%s.png"),Names[Scene]),false,false);
            Shot = true;
            return false;
        }
        Shot = false;
        double Total = 0;
        for (double Ms : Frames) Total += Ms;
        // Where the long frames fall, for telling a stall while loading from a steady stutter.
        FString Slow;
        double At = 0;
        for (double Ms : Frames) { At += Ms; if (Ms>60) Slow += FString::Printf(TEXT(" %.1fs:%.0f"),At/1000,Ms); }
        if (!Slow.IsEmpty()) Test.AddInfo(FString::Printf(TEXT("Slow frames in %s (time:ms)%s"),Names[Scene],*Slow));
        Frames.Sort();
        Test.AddInfo(FString::Printf(TEXT("Scene benchmark %s  %d frames  %.1f FPS  %.2f ms p95  %.1f car updates/frame"),
            Names[Scene],Frames.Num(),Frames.Num()*1000./Total,Frames[FMath::CeilToInt(.95*Frames.Num())-1],double(Work-InitialWork)/Frames.Num()));
        Start = 0;
        return ++Scene==UE_ARRAY_COUNT(Eyes);
    }
private:
    FAutomationTestBase& Test;
    TArray<double> Frames;
    uint64 InitialWork = 0;
    int32 Scene = 0;
    bool Shot = false;
    double Start = 0, Last = 0;
};

bool FSceneBenchmark::RunTest(const FString& Parameters)
{
    if (!FApp::CanEverRender()) { AddError(TEXT("Run --benchmark with graphics enabled")); return false; }
    ADD_LATENT_AUTOMATION_COMMAND(FSceneSampler(*this));
    return true;
}
#endif
