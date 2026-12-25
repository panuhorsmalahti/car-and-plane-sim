#if WITH_DEV_AUTOMATION_TESTS
#include "AeroModel.h"
#include "Misc/AutomationTest.h"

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
    return true;
}
#endif
