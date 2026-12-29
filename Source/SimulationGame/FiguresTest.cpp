#if WITH_DEV_AUTOMATION_TESTS
#include "Skyline.h"
#include "R34Suspension.h"
#include "Helsinki.h"
#include "SimGameMode.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFiguresTest,"Simulation.Drive.Figures",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// The R34 on the runway against Autocar's 1999 road test, then braking and cornering.
class FFigures final : public IAutomationLatentCommand
{
public:
    explicit FFigures(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        UWorld* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        if (PC && !Car) Car = Cast<ASkyline>(PC->GetPawn());
        if (!Car) { Test.AddError(TEXT("Launch Entry?Drive to run the figures test")); return true; }
        auto* Move = CastChecked<UR34Movement>(Car->Drive);
        auto* Body = CastChecked<UBoxComponent>(Car->GetRootComponent());
        const double Now = World->GetTimeSeconds(), Dt = World->GetDeltaSeconds();
        World->GetAuthGameMode<ASimGameMode>()->Weather.Mode = FSummerWeather::Clear;
        const double Speed = Body->GetPhysicsLinearVelocity().Size2D()*.01;
        const double X = Car->GetActorLocation().X*.01;
        auto Place = [&](double At,double Kmh)
        {
            Car->PlaceAt(FTransform(FRotator::ZeroRotator,FVector(At*100,Helsinki::Runway,60)));
            Body->SetPhysicsLinearVelocity(FVector(Kmh/.036,0,0));
        };
        auto Check = [&](const TCHAR* What,double Value,double Real,double Slack,const TCHAR* Unit)
        {
            Test.AddInfo(FString::Printf(TEXT("%s: %.2f %s, published %.2f"),What,Value,Unit,Real));
            Test.TestTrue(What,FMath::Abs(Value-Real)<=Slack);
        };
        Car->Pilot.On = true;
        if (Start<0) { Start = Now; Place(-150,0); Car->Pilot.Brake = 1; Car->Pilot.Throttle = 0; return false; }
        const double T = Now-Start;
        switch (Step)
        {
        case 0:
            if (T<3) return false;
            for (int32 I=0; I<4; ++I) Rest += Move->Corner(I).Travel*.25;
            Car->Pilot.Brake = 0;
            Car->Pilot.Throttle = 1;
            Green = Now; From = X; Before = 0;
            ++Step;
            return false;
        case 1:
        {
            const int32 Gear = Move->GetCurrentGear();
            if (Move->GetEngineRotationSpeed()>7500 && Gear==Move->GetTargetGear() && Gear<6) Move->SetTargetGear(Gear+1,false);
            // Keep it straight.
            Car->Pilot.Steer = FMath::Clamp((Helsinki::Runway-Car->GetActorLocation().Y)*.0004-Car->GetActorRotation().Yaw*.03,-.3,.3);
            const double Miles = Speed*2.236936, Gone = X-From;
            for (int32 I=1; I<16; ++I)
                if (!At[I] && Miles>=I*10) At[I] = Now-Green-Dt*(Miles-I*10)/FMath::Max(.01,Miles-Before);
            if (!Quarter && Gone>=402.3) { Quarter = Now-Green-(Gone-402.3)/Speed; Trap = Miles; }
            if (!Kilo && Gone>=1000) { Kilo = Now-Green-(Gone-1000)/Speed; KiloTrap = Miles; }
            Before = Miles;
            if (Gone<2600 && T<70) return false;
            Test.AddInfo(FString::Printf(TEXT("0-30 %.1f, 0-40 %.1f, 0-50 %.1f, 0-70 %.1f, 0-80 %.1f, 0-90 %.1f, 0-120 %.1f mph (1.8, 2.5, 3.5, 5.7, 7.4, 8.9); %.0f km/h after 2.6 km in gear %d"),
                At[3],At[4],At[5],At[7],At[8],At[9],At[12],Speed*3.6,Gear));
            Check(TEXT("0-60 mph"),At[6],4.6,.35,TEXT("s"));
            Check(TEXT("0-100 mph"),At[10],10.8,.7,TEXT("s"));
            Check(TEXT("30-70 mph"),At[7]-At[3],3.9,.4,TEXT("s"));
            Check(TEXT("Quarter mile"),Quarter,13.2,.4,TEXT("s"));
            Check(TEXT("Quarter mile speed"),Trap,111,4,TEXT("mph"));
            Check(TEXT("Standing kilometre"),Kilo,23.1,.7,TEXT("s"));
            Check(TEXT("Kilometre speed"),KiloTrap,137,5,TEXT("mph"));
            Car->Pilot.Throttle = Car->Pilot.Steer = 0;
            Place(600,50);
            Car->SetActorLocation(Car->GetActorLocation()-FVector(0,2500,0),false,nullptr,ETeleportType::TeleportPhysics);
            Move->SetTargetGear(2,true);
            Start = Now; ++Step;
            return false;
        }
        case 2:
        {
            // A tightening circle at a steady speed; the mean over a second counts.
            // Held where the front tyres grip best, for long enough to warm them.
            Car->Pilot.Steer = FMath::Clamp(Car->Pilot.Steer+(7-FMath::Abs(Move->TireState(0).SlipAngle))*Dt*.08,0.,1.);
            Car->Pilot.Throttle = FMath::Clamp((14.2-Speed)*.5+.15,0.,.7);
            const double G = FMath::DegreesToRadians(FMath::Abs(Body->GetPhysicsAngularVelocityInDegrees().Z))*Speed/9.81;
            Side += (G-Side)*FMath::Min(1.,Dt/.6);
            if (Side>Best)
            {
                Best = Side; Turned = Car->Pilot.Steer; Lean = Car->GetActorRotation().Roll;
                Front = Move->TireState(0).SlipAngle; Rear = Move->TireState(2).SlipAngle; Yield = Move->Corner(0).Give;
            }
            if (T<16) return false;
            Test.AddInfo(FString::Printf(TEXT("Cornering %.2f g at %.0f%% lock, body roll %.1f deg, slip %.1f front %.1f rear, bushes %.2f deg, grass %.1f"),
                Best,Turned*100,Lean,FMath::Abs(Front),FMath::Abs(Rear),Yield,Car->OnGrass()));
            Test.TestTrue(TEXT("Corners like a car of its class"),Best>.90 && Best<1.03);
            Test.TestTrue(TEXT("Leans a little"),FMath::Abs(Lean)>1 && FMath::Abs(Lean)<4);
            Test.TestTrue(TEXT("Safe understeer"),FMath::Abs(Front)>FMath::Abs(Rear));
            Test.TestTrue(TEXT("Bushes give"),FMath::Abs(Yield)>.1 && FMath::Abs(Yield)<1);
            Car->Pilot.Steer = Car->Pilot.Throttle = 0;
            Place(400,125);
            Start = Now; ++Step;
            return false;
        }
        case 3:
            // Roll a moment for the wheels to turn, then stand on the brakes.
            if (T<.6) { Move->SetTargetGear(0,true); return false; }
            Car->Pilot.Brake = 1;
            if (Speed>100/3.6) { From = X; return false; }
            for (int32 I=0; I<4; ++I) Dive = FMath::Max(Dive,double((Move->Corner(0).Travel+Move->Corner(1).Travel)*.5));
            if (Speed>.3) return false;
            Test.AddInfo(FString::Printf(TEXT("100-0 km/h in %.1f m, nose down %.1f cm"),X-From,Dive));
            Test.TestTrue(TEXT("Stops like a car of its class"),X-From>35 && X-From<41);
            Car->Pilot.Brake = 0;
            Place(200,90);
            Move->SetTargetGear(0,true);
            Start = Now; Yaw = 0; ++Step;
            return false;
        default:
        {
            // Rolling over the runway's own unevenness.
            if (T<1.5) return false;
            const double Z = Move->Corner(0).Travel;
            Sum += Z; Square += Z*Z; ++Count;
            if (T<4.5) return false;
            const double Shake = FMath::Sqrt(FMath::Max(0.,Square/Count-FMath::Square(Sum/Count)))*10;
            Test.AddInfo(FString::Printf(TEXT("Wheel travel on the runway at 90 km/h: %.2f mm rms; at rest the car sits %.2f cm from design height"),Shake,Rest));
            Test.TestTrue(TEXT("Road unevenness reaches the springs"),Shake>.15 && Shake<4);
            Car->Pilot.On = false;
            return true;
        }
        }
    }
private:
    FAutomationTestBase& Test;
    ASkyline* Car = nullptr;
    double Start = -1, Green = 0, From = 0, Before = 0, At[16]{}, Quarter = 0, Trap = 0, Kilo = 0, KiloTrap = 0;
    double Yaw = 0, Side = 0, Best = 0, Turned = 0, Lean = 0, Front = 0, Rear = 0, Yield = 0, Dive = 0, Rest = 0, Sum = 0, Square = 0;
    int32 Step = 0, Count = 0;
};

bool FFiguresTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FFigures(*this));
    return true;
}
#endif
