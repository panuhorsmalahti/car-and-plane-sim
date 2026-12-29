#if WITH_DEV_AUTOMATION_TESTS
#include "GrovePatterns.h"
#include "Helsinki.h"
#include "SimGameMode.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWoodsTest,"Simulation.World.Streaming",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// Flies an eye over the land and checks that the trees around it are always loaded and the rest are not.
bool FWoodsTest::RunTest(const FString& Parameters)
{
    auto* World = GEngine->GetCurrentPlayWorld();
    auto* Game = World ? World->GetAuthGameMode<ASimGameMode>() : nullptr;
    if (!TestNotNull(TEXT("Game"),Game)) return false;
    auto& Woods = Game->Woods;
    const int32 All = Woods.Groves()*GroveTrees;
    AddInfo(FString::Printf(TEXT("%d trees in %d regions"),All,Woods.Regions()));
    TestTrue(TEXT("Forests stand"),All>20000 && Woods.Regions()>50);
    // The way the 737 leaves the airport and comes back, low and fast.
    const FVector From(-300000,Helsinki::Runway-150000,30000), To(800000,Helsinki::Runway-150000,30000);
    constexpr double Tick = 1/60., Speed = 14000;
    Woods.Stream(From,Tick);
    double Gap = UE_BIG_NUMBER, Longest = 0, Total = 0;
    int32 Most = 0, Steps = 0, Changes = 0, Before = Woods.Loaded();
    for (double Way=0; Way<(To-From).Size(); Way+=Speed*Tick)
    {
        const FVector Eye = From+(To-From).GetSafeNormal()*Way;
        const double Start = FPlatformTime::Seconds();
        Woods.Stream(Eye,Tick);
        const double Took = (FPlatformTime::Seconds()-Start)*1000;
        Longest = FMath::Max(Longest,Took);
        Total += Took;
        Gap = FMath::Min(Gap,Woods.Clear(Eye));
        Most = FMath::Max(Most,Woods.Trees());
        Changes += Woods.Loaded()!=Before;
        Before = Woods.Loaded();
        ++Steps;
    }
    AddInfo(FString::Printf(TEXT("Nearest region not loaded %.0f m, at most %d single trees, %d changes, longest step %.2f ms, middle %.4f ms"),Gap/100,Most,Changes,Longest,Total/Steps));
    TestTrue(TEXT("Everything within 650 m is loaded"),Gap>65000);
    TestTrue(TEXT("Most of the trees are not"),Most>0 && Most<All/4);
    TestTrue(TEXT("Regions come and go"),Changes>10);
    // Beyond the map nothing is left; back home it all returns at once.
    Woods.Stream({0,-9000000,1000},Tick);
    TestEqual(TEXT("Unloaded behind"),Woods.Loaded(),0);
    Woods.Stream(From,Tick);
    TestTrue(TEXT("Loaded after a jump"),Woods.Clear(From)>=FWoods::Load);
    return true;
}
#endif
