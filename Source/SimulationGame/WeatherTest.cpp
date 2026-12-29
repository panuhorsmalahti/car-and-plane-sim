#if WITH_DEV_AUTOMATION_TESTS
#include "Skyline.h"
#include "R34Suspension.h"
#include "Helsinki.h"
#include "LowSpots.h"
#include "SimGameMode.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeatherTest,"Simulation.Weather.Seasons",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// Full stops from 60 km/h on the street through the seasons, then puddles at speed.
class FSlippery final : public IAutomationLatentCommand
{
public:
    explicit FSlippery(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        UWorld* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        if (PC && !Car) Car = Cast<ASkyline>(PC->GetPawn());
        if (!Car) { Test.AddError(TEXT("Launch Entry?Drive to run the weather test")); return true; }
        auto* Game = World->GetAuthGameMode<ASimGameMode>();
        auto* Move = CastChecked<UR34Movement>(Car->Drive);
        auto* Body = CastChecked<UBoxComponent>(Car->GetRootComponent());
        const double Now = World->GetTimeSeconds();
        const double Speed = Body->GetPhysicsLinearVelocity().Size2D()*.01, X = Car->GetActorLocation().X*.01;
        auto Place = [&](double At,double Kmh)
        {
            Car->PlaceAt(FTransform(FRotator::ZeroRotator,FVector(At*100,Helsinki::Runway,60)));
            Body->SetPhysicsLinearVelocity(FVector(Kmh/.036,0,0));
        };
        Car->Pilot.On = true;
        Car->Pilot.Steer = FMath::Clamp((Helsinki::Runway-Car->GetActorLocation().Y)*.0004-Car->GetActorRotation().Yaw*.03,-.3,.3);
        // Dry, wet, swept winter runway, fresh snow, and wet again at speed.
        static const TCHAR* Names[] = {TEXT("dry"),TEXT("wet"),TEXT("winter, swept"),TEXT("fresh snow")};
        if (Until==0)
        {
            Game->SeasonAsked = Case==2 || Case==3 ? FSimWeather::Winter : FSimWeather::Summer;
            Game->Weather.SetSeason(FSimWeather::ESeason(Game->SeasonAsked));
            Game->Weather.Mode = Case==1 || Case>=3 ? FSimWeather::Shower : FSimWeather::Clear;
            Game->Weather.Soak(Game->Weather.Mode==FSimWeather::Shower);
            Place(300,Case==4 ? 120 : 0);
            Car->Pilot.Throttle = 0; Car->Pilot.Brake = Case==4 ? 0 : 1;
            Until = Now+(Case==4 ? 0 : 1.5);
            Moving = false;
            Least = 2; Most = 0; Pooled = 0;
            if (Case<4) return false;
        }
        if (Case==4)
        {
            Car->Pilot.Throttle = .5;
            for (int32 I=0; I<4; ++I)
            {
                const float Mu = Move->TireState(I).Friction;
                if (Now-Until>1) { Least = FMath::Min(Least,Mu); Most = FMath::Max(Most,Mu); }
                Pooled = FMath::Max(Pooled,Car->PuddleUnder(I));
            }
            if (Now-Until<9) return false;
            Test.AddInfo(FString::Printf(TEXT("Through puddles at %.0f km/h: grip %.2f to %.2f, deepest %.2f"),Speed*3.6,Least,Most,Pooled));
            Test.TestTrue(TEXT("Standing water is met on the way"),Pooled>.9f);
            Test.TestTrue(TEXT("Tyres float in the puddles and hold between them"),Least<Most*.62f);
            Test.TestTrue(TEXT("The car stays on the runway"),FMath::Abs(Car->GetActorLocation().Y-Helsinki::Runway)<2200);
            Game->SeasonAsked = -1;
            return true;
        }
        if (Now<Until) return false;
        if (!Moving) { Place(300,60); Moving = true; Began = Now; Car->Pilot.Brake = 1; From = X; return false; }
        if (Speed>.3 && Now-Began<20) return false;
        if (Now-Began<.5) return false;
        Stops[Case] = X-300;
        Test.AddInfo(FString::Printf(TEXT("60 to 0 km/h, %s: %.1f m at %.0f C"),Names[Case],Stops[Case],Game->Weather.TemperatureC()));
        if (Case==3)
        {
            Test.TestTrue(TEXT("Dry stop"),Stops[0]>11 && Stops[0]<18);
            Test.TestTrue(TEXT("Rain lengthens it"),Stops[1]>Stops[0]*1.15);
            Test.TestTrue(TEXT("A swept winter runway is no better than a dry one"),Stops[2]>Stops[0]);
            Test.TestTrue(TEXT("Winter tyres stop on snow in 35 to 55 m"),Stops[3]>35 && Stops[3]<55);
        }
        ++Case;
        Until = 0;
        return false;
    }
private:
    FAutomationTestBase& Test;
    ASkyline* Car = nullptr;
    int32 Case = 0;
    bool Moving = false;
    double Until = 0, Began = 0, From = 0, Stops[4] = {};
    float Least = 2, Most = 0, Pooled = 0;
};

bool FWeatherTest::RunTest(const FString& Parameters)
{
    // The same front reaches different places at different times.
    FSimWeather Sky;
    const FVector2D Home(0,0), Far(700000,500000);
    for (int32 I=0; I<2300; ++I) Sky.Advance(.1f,Home);
    int32 Raining = 0, Dry = 0;
    for (const auto& Cell : Sky.Region()) { Raining += Cell.Rain>.6f; Dry += Cell.Rain<.05f && Cell.Mist<.05f; }
    AddInfo(FString::Printf(TEXT("Rain on %d squares of %d, %d fine"),Raining,Sky.Region().Num(),Dry));
    TestTrue(TEXT("It rains at home"),Sky.Rain>.95f);
    TestTrue(TEXT("Rain over part of the region, fine over another"),Raining>60 && Dry>250);
    TestTrue(TEXT("The city's weather is not the airport's"),FMath::Abs(Sky.At(Far).Rain-Sky.Rain)>.5f);
    Sky.Advance(.1f,Far);
    TestTrue(TEXT("Going there brings its weather"),FMath::Abs(Sky.Rain-Sky.At(Far).Rain)<.05f);
    // Puddles outlast the wet road.
    FSimWeather Rainy;
    Rainy.Mode = FSimWeather::Shower;
    for (int32 I=0; I<1200; ++I) Rainy.Advance(.1f);
    TestTrue(TEXT("Hollows fill"),Rainy.Pools>.95f && Rainy.Wetness==1);
    Rainy.Mode = FSimWeather::Clear;
    for (int32 I=0; I<1200; ++I) Rainy.Advance(.1f);
    TestTrue(TEXT("Puddles stand on a dry road"),Rainy.Wetness==0 && Rainy.Pools>.6f);
    double Under = 0, Bare = 0;
    FRandomStream Dice(7);
    for (int32 I=0; I<20000; ++I)
    {
        const float Low = LowSpots::Low(Dice.FRandRange(-2e6f,2e6f),Dice.FRandRange(-2e6f,2e6f));
        Under += LowSpots::Water(Low,1,0)/20000; Bare += LowSpots::Snow(Low,.34f,0)/20000;
    }
    AddInfo(FString::Printf(TEXT("Puddles on %.0f%% of a street, snow on %.0f%% of a ploughed one"),Under*100,Bare*100));
    TestTrue(TEXT("Puddles cover a part of the road"),Under>.10 && Under<.35);
    // Winter.
    FSimWeather Cold;
    Cold.SetSeason(FSimWeather::Winter);
    Cold.Mode = FSimWeather::Shower;
    TestTrue(TEXT("Winter has snow"),Cold.Snow>.8f && Cold.Road>.3f && Cold.TemperatureC()<-5);
    for (int32 I=0; I<1500; ++I) Cold.Advance(.1f);
    TestTrue(TEXT("Snowfall covers the roads and wets nothing"),Cold.Road==1 && Cold.Wetness==0 && Cold.Liquid()==0 && Cold.Snowing()==1);
    Cold.Mode = FSimWeather::Clear;
    for (int32 I=0; I<3000; ++I) Cold.Advance(.1f);
    TestTrue(TEXT("Ploughs clear them again"),Cold.Road<.4f && Cold.Snow>.9f);
    Cold.SetSeason(FSimWeather::Spring);
    TestTrue(TEXT("Spring melts it"),Cold.Snow==0 && Cold.Road==0 && Cold.Ice==0 && Cold.TemperatureC()>0);
    FSunClock Clock;
    Clock.Set(12.57f);
    Clock.Season(2);
    TestTrue(TEXT("The winter sun stays low"),Clock.Height()>14 && Clock.Height()<19 && Clock.HalfDay()<5);
    ADD_LATENT_AUTOMATION_COMMAND(FSlippery(*this));
    return true;
}
#endif
