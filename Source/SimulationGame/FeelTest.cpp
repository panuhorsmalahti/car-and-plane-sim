#if WITH_DEV_AUTOMATION_TESTS
#include "CameraFeel.h"
#include "SimSettings.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFeelTest,"Simulation.Drive.Feel",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// The camera and the controller, given motion by hand.
bool FFeelTest::RunTest(const FString&)
{
    auto& Wanted = FSimSettings::Get();
    const FSimSettings Kept = Wanted;
    Wanted.ViewSpeed = Wanted.ViewTurn = Wanted.ViewShake = Wanted.Rumble = 1;
    constexpr float Dt = 1.f/60;
    FCameraFeel Feel;
    FCameraFeel::FMotion M;
    M.Behind = true;
    auto Run = [&](double Seconds) { for (double T=0; T<Seconds; T+=Dt) Feel.Advance(M,Dt); };
    Run(2);
    TestTrue(TEXT("Nothing moves at rest"),Feel.Offset.Size()<.01 && FMath::Abs(Feel.Widen)<.01 && Feel.Low+Feel.High<.01f);
    M.Velocity.X = 14; Run(3);
    const float Town = Feel.Widen;
    M.Velocity.X = 65; Run(4);
    TestTrue(TEXT("The view widens on the motorway, not in town"),Town<1 && Feel.Widen>12);
    // Pulling away pushes the view back, and it comes to rest again.
    Feel.Reset(); M.Velocity.X = 5; Run(.2);
    double Back = 0;
    for (int32 I=0; I<90; ++I) { M.Velocity.X += 8*Dt; Feel.Advance(M,Dt); Back = FMath::Min(Back,Feel.Offset.X); }
    TestTrue(TEXT("Acceleration pulls the camera back"),Back<-2);
    Run(2);
    TestTrue(TEXT("It settles at a steady speed"),FMath::Abs(Feel.Offset.X)<.3);
    M.TurnRate = 25; Run(2);
    TestTrue(TEXT("The view turns into a right-hand bend"),Feel.Turn.Yaw>4 && Feel.Turn.Yaw<10);
    M.TurnRate = 0; Run(2);
    Feel.Knock(.8f);
    float Low = 0; double Shaken = 0;
    for (int32 I=0; I<20; ++I) { Feel.Advance(M,Dt); Low = FMath::Max(Low,Feel.Low); Shaken = FMath::Max(Shaken,Feel.Offset.Size()); }
    TestTrue(TEXT("A crash shakes the picture and the hands"),Low>.7f && Shaken>1.5);
    Run(2);
    TestTrue(TEXT("The shaking dies away"),Feel.Low<.05f && Feel.Offset.Size()<.5);
    M.Slide = 1; Run(.2);
    TestTrue(TEXT("Sliding tyres buzz in the light motor"),Feel.High>.5f && Feel.Low<.2f);
    M.Slide = 0; Run(.5); Feel.Click(.55f); Feel.Advance(M,Dt);
    TestTrue(TEXT("A gear going in is a click"),Feel.High>.4f && Feel.Low<.1f);
    // A jump to another place is not a crash.
    Feel.Reset(); Run(1); M.Velocity = FVector(-70,0,0); Feel.Advance(M,Dt);
    TestTrue(TEXT("Being put elsewhere does not throw the camera"),Feel.Offset.Size()<3);
    Wanted.ViewSpeed = Wanted.ViewTurn = Wanted.ViewShake = 0;
    M.Velocity = FVector(65,0,0); M.TurnRate = 25; M.Rough = 1; Feel.Reset(); Feel.Knock(1); Run(1);
    TestTrue(TEXT("Everything can be switched off"),Feel.Offset.IsNearlyZero() && Feel.Turn.IsNearlyZero() && FMath::IsNearlyZero(Feel.Widen));
    Wanted = Kept;
    return true;
}
#endif
