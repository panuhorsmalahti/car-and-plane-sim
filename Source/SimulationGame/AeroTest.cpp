#if WITH_DEV_AUTOMATION_TESTS
#include "AeroModel.h"
#include "Helsinki.h"
#include "Misc/AutomationTest.h"
#include "Skyline.h"
#include "R34Suspension.h"
#include "Helsinki.h"
#include "SimGameMode.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAeroTest, "Simulation.Drive.Aero",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FAeroTest::RunTest(const FString&)
{
    using namespace Aero;
    const float Rho = Density(15,1013.25f,0);
    TestTrue(TEXT("Sea level standard air"),FMath::IsNearlyEqual(Rho,1.225f,.002f));
    TestTrue(TEXT("Warm, humid, low pressure air is thinner"),Density(30,990,90)<Rho*.95f);

    const auto Slow = Forces(-25,0,Rho,1,0,0), Fast = Forces(-50,0,Rho,1,0,0);
    TestTrue(TEXT("Drag opposes travel and grows with the square of speed"),
        Slow.X<0 && FMath::IsNearlyEqual(Fast.X/Slow.X,4.f,.01f));
    TestTrue(TEXT("Downforce grows with the square of speed"),
        FMath::IsNearlyEqual(Fast.RearDown/Slow.RearDown,4.f,.01f) && Fast.FrontDown>0);
    TestTrue(TEXT("Road car loads at 180 km/h"),-Fast.X>900 && -Fast.X<1300
        && Fast.FrontDown+Fast.RearDown>400 && Fast.FrontDown+Fast.RearDown<900);

    const auto Flat = Forces(-50,0,Rho,0,0,0), Steep = Forces(-50,0,Rho,3,0,0);
    TestTrue(TEXT("Wing angle trades drag for rear downforce"),
        Steep.RearDown>Flat.RearDown*2 && -Steep.X>-Flat.X && Steep.FrontDown==Flat.FrontDown);

    const auto Cross = Forces(-50,10,Rho,1,0,0);
    TestTrue(TEXT("Crosswind pushes the car sideways and adds drag"),Cross.Y>300 && -Cross.X>-Fast.X);
    const auto Headwind = Forces(-60,0,Rho,1,0,0), Tailwind = Forces(-40,0,Rho,1,0,0);
    TestTrue(TEXT("Headwind and tailwind"),-Headwind.X>-Fast.X && -Tailwind.X<-Fast.X);

    const auto Draft = Forces(-50,0,Rho,1,0,1);
    TestTrue(TEXT("Slipstream cuts drag and downforce"),
        -Draft.X<-Fast.X*.7f && Draft.FrontDown<Fast.FrontDown && Draft.RearDown<Fast.RearDown);
    const auto Backwards = Forces(10,0,Rho,1,0,0);
    TestTrue(TEXT("No downforce in reverse"),Backwards.X>0 && Backwards.FrontDown==0 && Backwards.RearDown==0);
    TestTrue(TEXT("Lower nose, more front downforce"),Forces(-50,0,Rho,1,.04f,0).FrontDown>Fast.FrontDown);

    // 206 kW at the crank less drivetrain losses, against drag and rolling resistance.
    // The unrestricted V-spec is quoted at about 250 km/h.
    float Top = 0;
    for (float V=40; V<100; V+=.25f)
        if ((-Forces(-V,0,1.2f,1,0,0).X+.011f*1560*9.81f)*V<206000*.83f) Top = V*3.6f;
    AddInfo(FString::Printf(TEXT("Power-limited top speed %.0f km/h"),Top));
    TestTrue(TEXT("Top speed matches the real car"),Top>240 && Top<270);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoastTest, "Simulation.Drive.Coast",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// Coasts the real car down the runway and checks that it slows and
// settles on its tyres as the aerodynamic model says.
class FCoastDown final : public IAutomationLatentCommand
{
public:
    explicit FCoastDown(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        UWorld* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        if (PC && !Car) Car = Cast<ASkyline>(PC->GetPawn());
        if (!Car)
        {
            Test.AddError(TEXT("Launch Entry?Drive to run the coast test"));
            return true;
        }
        auto* Move = CastChecked<UR34Movement>(Car->Drive);
        auto* Chassis = CastChecked<UBoxComponent>(Car->GetRootComponent());
        const double Now = World->GetTimeSeconds();
        World->GetAuthGameMode<ASimGameMode>()->Weather.Mode = FSummerWeather::Clear;
        if (Start<0) Start = Now;
        const double T = Now-Start;
        if (Step==0)
        {
            if (T<3) return false;
            Move->SetTargetGear(0,true);
            Car->SetActorLocationAndRotation({10000,Helsinki::Runway,Car->GetActorLocation().Z},FRotator::ZeroRotator,
                false,nullptr,ETeleportType::TeleportPhysics);
            Chassis->SetPhysicsLinearVelocity({5500,0,0});
            Step = 1;
            return false;
        }
        // Let the wheels spin up and the springs settle before measuring.
        if (T<5) return false;
        const float Speed = Chassis->GetPhysicsLinearVelocity().Size2D()*.01f;
        const Aero::FForces Air = Move->AeroState();
        float Load = 0;
        for (int32 I=0; I<4; ++I) Load += Move->Corner(I).TireLoad;
        if (Samples==0) { First = Speed; FirstTime = Now; }
        Last = Speed; LastTime = Now;
        Drag -= Air.X;
        Down += Air.FrontDown+Air.RearDown;
        Carried += Load;
        ++Samples;
        if (T<8) return false;
        const float Mass = Chassis->GetMass();
        Drag /= Samples; Down /= Samples; Carried /= Samples;
        const float Slowing = (First-Last)/(LastTime-FirstTime);
        const float Expected = (Drag+.011f*Mass*9.81f)/Mass;
        const float Pressed = Carried-Mass*9.81f;
        Test.AddInfo(FString::Printf(TEXT("Coasting %.0f to %.0f km/h: slowing %.3f m/s2 (model %.3f), tyres carry %+.0f N over weight (downforce %.0f N)"),
            First*3.6f,Last*3.6f,Slowing,Expected,Pressed,Down));
        Test.TestTrue(TEXT("Still fast and on asphalt"),Last>45 && Car->OnGrass()<.01f);
        Test.TestTrue(TEXT("Air and rolling resistance slow the car"),FMath::Abs(Slowing-Expected)<Expected*.2f);
        Test.TestTrue(TEXT("Downforce reaches the tyres"),Down>500 && FMath::Abs(Pressed-Down)<Down*.35f);
        return true;
    }
private:
    FAutomationTestBase& Test;
    ASkyline* Car = nullptr;
    double Start = -1, FirstTime = 0, LastTime = 0;
    float First = 0, Last = 0, Drag = 0, Down = 0, Carried = 0;
    int32 Samples = 0, Step = 0;
};

bool FCoastTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FCoastDown(*this));
    return true;
}
#endif
