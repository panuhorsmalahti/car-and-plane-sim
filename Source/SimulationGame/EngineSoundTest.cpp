#if WITH_DEV_AUTOMATION_TESTS
#include "EngineSynth.h"
#include "SkylineSound.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEngineSoundTest,"Simulation.Sound.Engine",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

namespace
{
    constexpr int32 Chunk10ms = 480;        // ten milliseconds
    struct FBench
    {
        FEngineSynth Synth;
        FEngineSynth::FInput In;
        TArray<float> Sound;
        double Vent = 0, Turbo = 0;     // loudest and mean of those layers
        void Run(float Seconds)
        {
            Sound.Reset(); Vent = Turbo = 0;
            const int32 Blocks = FMath::RoundToInt32(Seconds*100);
            for (int32 I=0; I<Blocks; ++I)
            {
                float Out[Chunk10ms];
                Synth.Render(In,Out,Chunk10ms);
                Sound.Append(Out,Chunk10ms);
                Vent = FMath::Max(Vent,double(FMath::Abs(Synth.Layer.Vent)));
                Turbo += FMath::Abs(Synth.Layer.Turbo)/Blocks;
            }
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
        double Peak(double From,double To) const
        {
            double Best = 0, At = 0;
            for (double Hz=From; Hz<=To; Hz+=.5) if (const double L = Tone(Hz); L>Best) { Best = L; At = Hz; }
            return At;
        }
    };
}

bool FEngineSoundTest::RunTest(const FString&)
{
    // Six cylinders fire three times a turn.
    for (float Rpm : {3000.f,6000.f})
    {
        FBench B;
        B.In.Rpm = Rpm; B.In.Load = 1;
        B.Run(1.5f); B.Run(1);
        const double Firing = Rpm/20;
        AddInfo(FString::Printf(TEXT("%.0f rpm: firing heard at %.1f Hz, level %.3f, turbos %.3f"),Rpm,B.Peak(Firing-20,Firing+20),B.Level(),B.Turbo));
        TestTrue(TEXT("The firing note follows the crank"),FMath::Abs(B.Peak(Firing-20,Firing+20)-Firing)<1.5);
        TestTrue(TEXT("Between the notes it is quieter"),B.Tone(Firing)>5*B.Tone(Firing*1.21));
    }
    FBench Idle, Pull;
    Idle.Run(1); Idle.Run(1);
    Pull.In.Rpm = 6000; Pull.In.Load = 1;
    Pull.Run(3); Pull.Run(1);
    AddInfo(FString::Printf(TEXT("Level %.3f at idle, %.3f pulling; turbos %.4f and %.4f"),Idle.Level(),Pull.Level(),Idle.Turbo,Pull.Turbo));
    TestTrue(TEXT("Pulling is louder than idling"),Pull.Level()>3*Idle.Level() && Idle.Level()>.01);
    TestTrue(TEXT("The turbos sing under load, not at idle"),Pull.Turbo>.05 && Idle.Turbo<.1*Pull.Turbo);
    TestTrue(TEXT("Nothing is vented under load"),Pull.Vent<.01);
    Pull.In.Load = 0;
    Pull.Run(.4f);
    AddInfo(FString::Printf(TEXT("Lifting off vents %.3f"),Pull.Vent));
    TestTrue(TEXT("Lifting off opens the recirculation valve"),Pull.Vent>.2);
    // Cabin: the same engine with its high notes kept outside.
    FBench Out, In;
    Out.In.Rpm = In.In.Rpm = 5000; Out.In.Load = In.In.Load = 1;
    In.In.Cabin = 1; In.In.Distance = 0;
    Out.Run(1.5f); In.Run(1.5f); Out.Run(1); In.Run(1);
    TestTrue(TEXT("The cabin keeps high notes out"),In.Tone(1500)/In.Level()<.7*Out.Tone(1500)/Out.Level());
    // Coming at 30 m/s the note is higher, going away it is lower.
    for (float Way : {-1.f,1.f})
    {
        FBench Pass;
        Pass.In.Rpm = 6000; Pass.In.Load = 1; Pass.In.Distance = Way<0 ? 80 : 20;
        Pass.Run(1);
        TArray<float> All;
        for (int32 I=0; I<150; ++I) { Pass.In.Distance += Way*.3f; Pass.Run(.01f); if (I>=50) All.Append(Pass.Sound); }
        Pass.Sound = All;
        const double Heard = Pass.Peak(255,345), Expected = 300*(1-Way*30/343.);
        AddInfo(FString::Printf(TEXT("300 Hz heard as %.1f Hz, expected about %.1f"),Heard,Expected));
        TestTrue(TEXT("Doppler shift"),FMath::Abs(Heard-Expected)<4);
    }
    // Switched off it runs down to silence; the starter is heard before it catches again.
    Idle.In.Running = false;
    Idle.Run(4); Idle.Run(.5f);
    TestTrue(TEXT("Silent when switched off"),Idle.Level()<1e-4);
    Idle.In.Cranking = true;
    Idle.Run(1);
    TestTrue(TEXT("The starter is heard"),Idle.Level()>.003);
    auto* Player = NewObject<USkylineSound>(GetTransientPackage());
    Player->TargetRPM.Store(8000); Player->TargetLoad.Store(1);
    TArray<uint8> Audio;
    const double Start = FPlatformTime::Seconds();
    int32 Loudest = 0, Clipped = 0;
    for (int32 I=0; I<100; ++I)
    {
        Player->OnGeneratePCMAudio(Audio,960);
        for (int32 K=0; K<960; ++K)
        {
            const int32 S = FMath::Abs(int32(reinterpret_cast<const int16*>(Audio.GetData())[K]));
            Loudest = FMath::Max(Loudest,S); Clipped += S>=32000;
        }
    }
    AddInfo(FString::Printf(TEXT("Two seconds on the limiter took %.1f ms, peak %d"),(FPlatformTime::Seconds()-Start)*1000,Loudest));
    TestTrue(TEXT("The limiter does not clip"),Clipped==0 && Loudest>5000);
    return true;
}
#endif
