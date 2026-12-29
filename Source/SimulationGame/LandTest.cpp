#if WITH_DEV_AUTOMATION_TESTS
#include "Land.h"
#include "SimGameMode.h"
#include "Skyline.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLandTest,"Simulation.World.Land",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// The surveyed land around the airport: heights, floors, solid roads, and what streaming it costs.
bool FLandTest::RunTest(const FString& Parameters)
{
    auto* World = GEngine->GetCurrentPlayWorld();
    auto* Game = World ? World->GetAuthGameMode<ASimGameMode>() : nullptr;
    if (!TestNotNull(TEXT("Game"),Game)) return false;
    auto& Land = Game->Land;
    if (!TestTrue(TEXT("Land loaded"),Land.Ready())) return false;
    TestTrue(TEXT("Airport is the game's own ground"),Land.Own({150000,640000}) && Land.Height({150000,640000})==0);
    int32 Lakes = 0, Woods = 0, Streets = 0, Houses = 0, Dry = 0;
    double High = -1e9, Low = 1e9;
    FRandomStream Dice(5);
    for (int32 I=0; I<600; ++I)
    {
        const FVector2D P(Dice.FRandRange(-2590000,1480000),Dice.FRandRange(-1390000,2690000));
        const double Z = Land.Height(P);
        High = FMath::Max(High,Z); Low = FMath::Min(Low,Z);
        const auto Floor = Land.Floor(P);
        Lakes += Floor==FLand::Lake; Woods += Floor==FLand::Wood; Streets += Floor==FLand::Street; Houses += Floor==FLand::House;
        if (Floor==FLand::Lake && Land.Top(P)<Z-1) ++Dry;
    }
    AddInfo(FString::Printf(TEXT("600 places: %.0f to %.0f m, %d water, %d wood, %d road, %d building"),Low/100,High/100,Lakes,Woods,Streets,Houses));
    TestTrue(TEXT("Hills and sea"),High>2500 && Low<Land.Sea());
    TestTrue(TEXT("Water, woods and roads"),Lakes>90 && Woods>90 && Streets>2 && !Dry);
    // The edge of the level ground meets the land without a step.
    double Step = 0;
    FVector2D Where = FVector2D::ZeroVector;
    int32 Edges = 0, Uneven = 0;
    for (const FBox2D& Box : Land.OwnGround())
        for (double T=0; T<=1; T+=.05)
            for (const FVector2D& P : {FVector2D(FMath::Lerp(Box.Min.X,Box.Max.X,T),Box.Min.Y-50),FVector2D(FMath::Lerp(Box.Min.X,Box.Max.X,T),Box.Max.Y+50),
                FVector2D(Box.Min.X-50,FMath::Lerp(Box.Min.Y,Box.Max.Y,T)),FVector2D(Box.Max.X+50,FMath::Lerp(Box.Min.Y,Box.Max.Y,T))})
                if (Land.Beyond(P))
                {
                    const double Off = FMath::Abs(Land.Height(P));
                    ++Edges; Uneven += Off>12;
                    if (Off>Step) { Step = Off; Where = P; }
                }
    AddInfo(FString::Printf(TEXT("Largest step at the edge %.0f cm at %.0f %.0f, %d of %d over 12 cm"),Step,Where.X/100,Where.Y/100,Uneven,Edges));
    TestTrue(TEXT("Level at the edge"),Step<130);
    // Roads carry whoever drives on them.
    int32 Tried = 0, Held = 0;
    double Worst = 0;
    const auto& Ways = Land.Ways();
    while (Tried<25)
    {
        const auto& Way = Ways[Dice.RandRange(0,Ways.Num()-1)];
        const int32 K = Dice.RandRange(0,Way.Points.Num()-2);
        const FVector P = (Way.Points[K]+Way.Points[K+1])/2;
        if (!Land.Beyond(FVector2D(P)) || Way.Bridge) continue;
        ++Tried;
        Land.Stream(P,{P});
        FHitResult Hit;
        if (!World->LineTraceSingleByChannel(Hit,P+FVector(0,0,300),P-FVector(0,0,900),ECC_Visibility)) continue;
        const double Off = Hit.ImpactPoint.Z-P.Z;
        Worst = FMath::Max(Worst,FMath::Abs(Off));
        Held += FMath::Abs(Off)<40;
        TestTrue(TEXT("Road known"),Land.Floor(FVector2D(P))==FLand::Street);
    }
    AddInfo(FString::Printf(TEXT("%d of %d road pieces hold, worst %.0f cm off"),Held,Tried,Worst));
    TestTrue(TEXT("Roads hold"),Held>=Tried-3);
    // Along the coast in an aircraft.
    double Longest = 0, Total = 0;
    int32 Steps = 0;
    Land.Stream({-1200000,-600000,30000},{});
    for (double X=-1200000; X<800000; X+=1500)
    {
        const FVector Eye(X,-600000,30000);
        const double Start = FPlatformTime::Seconds();
        Land.Stream(Eye,{Eye});
        const double Took = (FPlatformTime::Seconds()-Start)*1000;
        Longest = FMath::Max(Longest,Took); Total += Took; ++Steps;
    }
    AddInfo(FString::Printf(TEXT("Streaming: %.2f ms a frame, longest %.1f ms, %d solid tiles left"),Total/Steps,Longest,Land.SolidTiles()));
    TestTrue(TEXT("Streaming is light"),Total/Steps<1.5);
    TestTrue(TEXT("Solid ground comes and goes"),Land.SolidTiles()<12);
    return true;
}
#endif
