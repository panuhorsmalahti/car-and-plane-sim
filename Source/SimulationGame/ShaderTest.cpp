#if WITH_DEV_AUTOMATION_TESTS
#include "SimGameMode.h"
#include "CarDamage.h"
#include "Skyline.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "PipelineStateCache.h"
#include "ShaderCompiler.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShaderTest,"Simulation.Menu.Shaders",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// Sets off one effect after another and counts what the graphics card had to compile for it on the spot.
class FShaderSequence final : public IAutomationLatentCommand
{
public:
    explicit FShaderSequence(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        auto* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        auto* Game = World ? World->GetAuthGameMode<ASimGameMode>() : nullptr;
        auto* Car = PC ? Cast<ASkyline>(PC->GetPawn()) : nullptr;
        if (!Game || (!Car && Stage<13) || Game->Rehearsal.Busy()) return false;
        const double Now = FPlatformTime::Seconds();
        if (Last>0) Longest = FMath::Max(Longest,Now-Last);
        Last = Now;
        Queue = FMath::Max(Queue,PipelineStateCache::NumActivePrecacheRequests()+uint32(GShaderCompilingManager->GetNumRemainingJobs()));
        if (Now<Next) return false;
        const auto Made = PipelineStateCache::GetPSORuntimeCreationStats();
        const uint32 Slow = Made.GraphicsPSOHitches+Made.ComputePSOHitches;
        // From the smoke to the driver's seat nothing may be left to compile.
        if (Stage>2 && Stage<10 && FParse::Param(FCommandLine::Get(),TEXT("Rehearse")))
            Test.TestTrue(FString(Label)+TEXT(" finds its shaders ready"),Made.TotalPSOCreations-Total<=3 && Queue<=3);
        if (Stage>0)
            Test.AddInfo(FString::Printf(TEXT("%-10s %4u made on the spot, %u of them slow, %4u queued, longest frame %.0f ms"),
                Label,Made.TotalPSOCreations-Total,Slow-Slows,Queue,Longest*1000));
        Total = Made.TotalPSOCreations;
        Slows = Slow;
        Longest = 0;
        Queue = 0;
        Next = Now+2.5;
        if (!Car) return true;
        const FTransform Body = Car->GetActorTransform();
        const FVector Ahead = Body.TransformPosition({520,0,-20});
        auto* Trace = Car->FindComponentByClass<UTyreTrace>();
        switch (Stage++)
        {
        case 0: Label = TEXT("Loading"); Next = Now+12; break;
        case 1: Label = TEXT("Standing"); break;
        case 2: Label = TEXT("Smoke"); for (int32 I=0; I<12; ++I) Trace->Smoke(Ahead+FMath::VRand()*60,FVector(0,0,50),200,2,.8f); break;
        case 3: Label = TEXT("Fire"); for (int32 I=0; I<12; ++I) Trace->Smoke(Ahead+FMath::VRand()*60,FVector(0,0,50),200,2,.8f,3); break;
        case 4: Label = TEXT("Crash"); Car->Damage->Strike(13,2,Body.TransformPosition({224,-20,-12}),-Body.GetUnitAxis(EAxis::X),false,13); break;
        case 5: Label = TEXT("Side"); Car->Damage->Strike(14,9,Body.TransformPosition({30,-88,10}),Body.GetUnitAxis(EAxis::Y),false,14); break;
        case 6: Label = TEXT("Rain"); Game->Weather.Mode = FSummerWeather::Shower; Next = Now+6; break;
        case 7: Label = TEXT("Night"); Game->Clock.Set(0); Next = Now+4; break;
        case 8: Label = TEXT("Cabin"); Car->NextView(); break;
        case 9: Label = TEXT("Bonnet"); Car->NextView(); break;
        case 10: Label = TEXT("Map"); Game->ToggleMap(); break;
        case 11: Label = TEXT("Photo"); Game->ToggleMap(); Game->TogglePhoto(); break;
        case 12: Label = TEXT("Aircraft"); Game->TogglePhoto(); Game->TeleportToAircraft(); Next = Now+4; break;
        default: return true;
        }
        return false;
    }
private:
    FAutomationTestBase& Test;
    const TCHAR* Label = TEXT("");
    int32 Stage = 0;
    uint32 Total = 0, Slows = 0, Queue = 0;
    double Next = 0, Last = 0, Longest = 0;
};

bool FShaderTest::RunTest(const FString& Parameters)
{
    AddInfo(FString::Printf(TEXT("Precaching is %s"),PipelineStateCache::IsPSOPrecachingEnabled() ? TEXT("on") : TEXT("off")));
    if (!FApp::CanEverRender()) return true;
    ADD_LATENT_AUTOMATION_COMMAND(FShaderSequence(*this));
    return true;
}
#endif
