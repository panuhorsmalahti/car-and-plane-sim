#if WITH_DEV_AUTOMATION_TESTS
#include "TurbofanSynth.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJetSoundTest,"Simulation.Sound.Jet",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

namespace
{
    struct FJetBench
    {
        FTurbofanSynth Synth;
        FTurbofanSynth::FInput In;
        TArray<float> Sound, All;
        void Power(float N1,float N2) { for (int32 I=0; I<2; ++I) { In.N1[I] = N1; In.N2[I] = N2; } }
        void Run(float Seconds)
        {
            Sound.SetNumUninitialized(FMath::RoundToInt32(Seconds*100)*480);
            for (int32 I=0; I<Sound.Num(); I+=480) Synth.Render(In,Sound.GetData()+I,480);
            All.Append(Sound);
        }
        double Level() const
        {
            double Sum = 0;
            for (float S : Sound) Sum += double(S)*S;
            return FMath::Sqrt(Sum/FMath::Max(1,Sound.Num()));
        }
        double Tone(double Hz) const
        {
            double A = 0, B = 0;
            for (int32 I=0; I<Sound.Num(); ++I)
            {
                const double Window = 1-FMath::Cos(2*UE_DOUBLE_PI*I/Sound.Num()), T = 2*UE_DOUBLE_PI*Hz*I/48000;
                A += Sound[I]*Window*FMath::Cos(T); B += Sound[I]*Window*FMath::Sin(T);
            }
            return 2*FMath::Sqrt(A*A+B*B)/Sound.Num();
        }
        // Mean loudness of a few notes across a band.
        double Around(double From,double To) const
        {
            double Sum = 0;
            for (int32 I=0; I<12; ++I) Sum += FMath::Square(Tone(From+(To-From)*(I+.37)/12));
            return FMath::Sqrt(Sum/12);
        }
    };
}

bool FJetSoundTest::RunTest(const FString&)
{
    FJetBench Idle, Approach, Full;
    Idle.Power(.21f,.60f); Approach.Power(.55f,.80f); Full.Power(.98f,.99f);
    Idle.In.Behind = Approach.In.Behind = .3f;
    for (auto* B : {&Idle,&Approach,&Full}) { B->Run(2.5f); B->Run(1); }
    const double Note = .55*FTurbofanSynth::FanHz*FTurbofanSynth::Blades;
    AddInfo(FString::Printf(TEXT("Level %.3f idling, %.3f on approach, %.3f at take-off; fan note %.4f at %.0f Hz against %.4f beside it"),
        Idle.Level(),Approach.Level(),Full.Level(),Approach.Tone(Note),Note,Approach.Tone(Note*1.06)));
    TestTrue(TEXT("Take-off power is far louder than idle"),Full.Level()>5*Idle.Level() && Idle.Level()>.004);
    TestTrue(TEXT("The blade passing note stands out on approach"),Approach.Tone(Note)>4*Approach.Tone(Note*1.06));
    // Shaft-order buzz appears only with supersonic blade tips.
    auto Buzz = [](const FJetBench& B,double N1) { const double F = N1*FTurbofanSynth::FanHz; return (B.Tone(7*F)+B.Tone(9*F)+B.Tone(11*F))/(B.Tone(7.5*F)+B.Tone(9.5*F)+B.Tone(11.5*F)); };
    Full.In.Behind = .1f; Full.Run(.5f); Full.Run(1);
    AddInfo(FString::Printf(TEXT("Buzz-saw ratio %.1f at take-off, %.1f on approach"),Buzz(Full,.98),Buzz(Approach,.55)));
    TestTrue(TEXT("Buzz-saw at take-off"),Buzz(Full,.98)>2.5 && Buzz(Approach,.55)<2);
    // Heard from behind it is a low roar, from ahead a whine.
    FJetBench Back = Full;
    Back.In.Behind = 1; Back.Run(.5f); Back.Run(1);
    AddInfo(FString::Printf(TEXT("Ahead %.5f low, %.5f high; behind %.5f low, %.5f high; level %.3f and %.3f"),
        Full.Around(80,300),Full.Around(1800,4000),Back.Around(80,300),Back.Around(1800,4000),Full.Level(),Back.Level()));
    TestTrue(TEXT("The roar is behind, the whine ahead"),Back.Around(80,300)/Back.Around(1800,4000)>1.5*Full.Around(80,300)/Full.Around(1800,4000));
    // Far away the high notes are gone.
    FJetBench Far = Full;
    Far.In.Distance = 1500; Far.Run(2.5f); Far.Run(1);
    TestTrue(TEXT("Air takes the high notes"),Far.Around(3000,6000)/Far.Around(80,300)<.5*Full.Around(3000,6000)/Full.Around(80,300));
    FJetBench Deck = Full;
    Deck.In.Cabin = 1; Deck.In.Airspeed = .4f; Deck.Run(1); Deck.Run(1);
    TestTrue(TEXT("The flight deck is quieter and duller"),Deck.Level()<.7*Full.Level() && Deck.Around(3000,6000)<.4*Full.Around(3000,6000));
    float Loudest = 0;
    for (float S : Full.All) Loudest = FMath::Max(Loudest,FMath::Abs(S));
    TestTrue(TEXT("It does not clip"),Loudest<.98f);
    const double Start = FPlatformTime::Seconds();
    Full.Run(1);
    const double Cost = (FPlatformTime::Seconds()-Start)*1000;
    AddInfo(FString::Printf(TEXT("Deck level %.3f, peak %.2f, one second took %.1f ms"),Deck.Level(),Loudest,Cost));
    TestTrue(TEXT("Cheap enough"),Cost<250);
    Full.Power(0,0); Full.In.Airspeed = 0; Full.Run(4); Full.Run(1);
    TestTrue(TEXT("Silent when stopped"),Full.Level()<.004);
    return true;
}
#endif
