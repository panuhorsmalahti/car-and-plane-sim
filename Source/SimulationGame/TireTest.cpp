#if WITH_DEV_AUTOMATION_TESTS
#include "TireModel.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTireTest, "Simulation.Drive.Tires",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTireTest::RunTest(const FString&)
{
    using namespace Tire;
    FEnvironment Dry, Wet;
    Wet.Water = 1;
    const auto Warm = [](float T)
    {
        FState S;
        Reset(S,T);
        S.Gas = 45;
        return S;
    };
    FState S = Warm(75);

    // Force curves.
    float X, Y, BrakingX, BrakingY;
    SteadyForce(1,4000,0,FMath::Tan(PeakSlipAngle(4000)),X,Y);
    TestTrue(TEXT("Peak cornering at the peak slip angle"),FMath::IsNearlyEqual(-Y,4000.f,1.f) && X==0);
    float Past;
    SteadyForce(1,4000,0,FMath::Tan(PeakSlipAngle(4000))*3,X,Past);
    TestTrue(TEXT("Grip falls past the peak"),-Past<4000*.97f && -Past>4000*.6f);
    SteadyForce(1,4000,-PeakSlipRatio,FMath::Tan(PeakSlipAngle(4000)),BrakingX,BrakingY);
    TestTrue(TEXT("Braking takes away cornering"),-BrakingY<-Y*.8f && BrakingX<0 &&
        FMath::Sqrt(BrakingX*BrakingX+BrakingY*BrakingY)<=4001);
    TestTrue(TEXT("Load sensitivity"),Friction(S,8000,20,0)<Friction(S,4000,20,0) &&
        Friction(S,8000,20,0)*8000>Friction(S,4000,20,0)*4000);

    // Temperature and pressure.
    TestTrue(TEXT("Cold and overheated tyres grip less"),ThermalGrip(20)<.92f && ThermalGrip(80)==1 && ThermalGrip(150)<.85f);
    FState Cold;
    Reset(Cold,20);
    TestTrue(TEXT("Cold pressure"),FMath::IsNearlyEqual(PressureBar(Cold),ColdPressure,.01f));
    FState Cornering = Cold;
    for (int32 I=0; I<6000; ++I) Heat(Cornering,Dry,4500,28,9000,-4500,1,-1.5f,28,150,.02f);
    AddInfo(FString::Printf(TEXT("After two minutes: tread %.0f %.0f %.0f carcass %.0f gas %.0f %.2f bar"),Cornering.Tread[0],Cornering.Tread[1],Cornering.Tread[2],Cornering.Carcass,Cornering.Gas,PressureBar(Cornering)));
    TestTrue(TEXT("Hard cornering heats the tread and carcass"),SurfaceTemp(Cornering)>70 && Cornering.Carcass>45);
    TestTrue(TEXT("Heat raises pressure"),PressureBar(Cornering)>ColdPressure+.15f && PressureBar(Cornering)<3.4f);
    TestTrue(TEXT("Cornering works the outer shoulder"),Cornering.Tread[2]>Cornering.Tread[0]);
    TestTrue(TEXT("Sliding wears the tread"),Depth(Cornering)<NewDepth-.02f);
    const float Hot = SurfaceTemp(Cornering);
    for (int32 I=0; I<3000; ++I) Heat(Cornering,Dry,3800,20,0,0,1,-1,20,20,.02f);
    TestTrue(TEXT("Gentle running cools the tread"),SurfaceTemp(Cornering)<Hot-15);

    // Water and wear.
    FState Worn = S;
    for (float& Depth : Worn.Depth) Depth = 2;
    TestTrue(TEXT("Rain costs grip"),Friction(S,4000,15,1)<Friction(S,4000,15,0)*.8f);
    TestTrue(TEXT("Worn tread is worse in the wet"),Friction(Worn,4000,15,1)<Friction(S,4000,15,1)*.95f);
    TestTrue(TEXT("Aquaplaning at speed"),Friction(S,4000,45,1)<Friction(S,4000,15,1)*.5f);

    // Damage.
    FState Locked = Warm(60);
    for (int32 I=0; I<150; ++I) Heat(Locked,Dry,5000,22,110000,0,1,-1,0,200,.02f);
    TestTrue(TEXT("Locked wheel leaves a flat spot"),Locked.FlatSpot>.2f);
    FState Leaking = Cold;
    Leaking.Leak = .5f;
    TestTrue(TEXT("Leak drops pressure"),PressureBar(Leaking)<1);

    // Transient response: force builds over the relaxation length, and a parked tyre holds.
    FState Rolling = S;
    const float First = Contact(Rolling,4000,20,1,20,0,.001f,0).Y;
    float Later = 0;
    for (int32 I=0; I<200; ++I) Later = Contact(Rolling,4000,20,1,20,0,.001f,0).Y;
    TestTrue(TEXT("Side force builds with distance"),FMath::Abs(First)<FMath::Abs(Later)*.2f && Later<0);
    FState Parked = S;
    for (int32 I=0; I<200; ++I) Contact(Parked,4000,0,.01f,0,0,.001f,0);
    TestTrue(TEXT("Parked tyre resists being pushed"),Contact(Parked,4000,0,0,0,0,.001f,0).Y<-200);
    return true;
}
#endif
