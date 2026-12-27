#if WITH_DEV_AUTOMATION_TESTS
#include "AirframeSynth.h"
#include "GearRig.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAirframeSoundTest,"Simulation.Sound.Airframe",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FAirframeSoundTest::RunTest(const FString&)
{
    FAirframeSynth Synth;
    FAirframeSynth::FInput In;
    TArray<float> Sound;
    float Peak = 0;
    auto Run = [&](double Seconds)
    {
        Sound.SetNumUninitialized(FMath::RoundToInt32(Seconds*100)*480);
        for (int32 I=0; I<Sound.Num(); I+=480) Synth.Render(In,Sound.GetData()+I,480);
        double Sum = 0;
        for (float S : Sound) { Sum += double(S)*S; Peak = FMath::Max(Peak,FMath::Abs(S)); }
        return FMath::Sqrt(Sum/Sound.Num());
    };
    const double Quiet = Run(1);
    TestTrue(TEXT("Silent at rest"),Quiet<.001);
    In.Flaps = 1; Run(1); const double Flaps = Run(1);
    In.Flaps = 0; Run(2); const double After = Run(.5);
    TestTrue(TEXT("The flap drive is heard while it runs, and stops"),Flaps>.03 && After<Flaps*.05);
    In.Gear = 1; In.Wind = .6f; Run(1); const double Gear = Run(1);
    In.Gear = 0; In.Wind = 0; Run(2);
    TestTrue(TEXT("The gear is heard"),Gear>.02);
    ++In.Locks; const double Lock = Run(.15); Run(1);
    TestTrue(TEXT("Locks knock"),Lock>.05 && Run(.5)<.002);
    // A quarter of a second of slip, as the wheels spin up.
    In.Slip[0] = In.Slip[1] = 1; In.Bump = .8f; ++In.Bumps;
    const double Bark = Run(.2);
    In.Slip[0] = In.Slip[1] = 0; Run(1);
    TestTrue(TEXT("The tyres bark at touchdown, briefly"),Bark>.06 && Run(.5)<.002);
    In.Cabin = 1; In.Flaps = 1; Run(1); const double Deck = Run(1);
    TestTrue(TEXT("Flaps are fainter on the flight deck but audible"),Deck<Flaps && Deck>.015);
    AddInfo(FString::Printf(TEXT("Level: flaps %.3f outside, %.3f on the deck, gear %.3f, lock %.3f, tyres %.3f, peak %.2f"),Flaps,Deck,Gear,Lock,Bark,Peak));
    TestTrue(TEXT("Nothing clips"),Peak<.95f);
    TestTrue(TEXT("The nose doors open before the legs move and shut after them"),
        FGearRig::Doors(.16)>.9 && FGearRig::Leg(.16)==0 && FGearRig::Doors(0)==0 && FGearRig::Leg(1)==1 && FGearRig::Doors(1)==1);
    return true;
}
#endif
