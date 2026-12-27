#pragma once
#include "CoreMinimal.h"
#include "TurbofanSynth.h"
#include "Sound/SoundWaveProcedural.h"
#include "TurbofanSound.generated.h"

// Plays FTurbofanSynth. Only the atomic target values cross from the game to the audio thread.
UCLASS()
class UTurbofanSound : public USoundWaveProcedural
{
    GENERATED_BODY()
public:
    UTurbofanSound(const FObjectInitializer& Init) : Super(Init)
    {
        SetSampleRate(48000);
        NumChannels = 1;
        Duration = INDEFINITELY_LOOPING_DURATION;
    }
    TAtomic<float> N1[2] = {}, N2[2] = {};
    TAtomic<float> Gain{0.f}, Airspeed{0.f}, Cabin{0.f}, Behind{.5f}, Distance{50.f}, Height{5.f}, Reverse{0.f};

    // Player volume for every instance of this generator.
    static inline TAtomic<float> Volume{1.f};

    // Where the listener is, seen from an aircraft.
    void Hear(const FTransform& Aircraft,const FVector& Ear,bool OnBoard)
    {
        const FVector To = Ear-Aircraft.GetLocation();
        const float Metres = float(To.Size()/100);
        Cabin.Store(OnBoard ? 1.f : 0.f);
        Distance.Store(OnBoard ? 1.f : Metres);
        Height.Store(float(FMath::Max(1.,Aircraft.GetLocation().Z/100-2)));
        Behind.Store(float(.5-.5*FVector::DotProduct(To.GetSafeNormal(),Aircraft.GetUnitAxis(EAxis::X))));
        Gain.Store(OnBoard ? 1.f : FMath::Pow(FMath::Min(1.f,55/FMath::Max(1.f,Metres)),1.15f));
    }

    virtual int32 OnGeneratePCMAudio(TArray<uint8>& Audio,int32 Count) override
    {
        FTurbofanSynth::FInput In;
        for (int32 I=0; I<2; ++I) { In.N1[I] = N1[I].Load(); In.N2[I] = N2[I].Load(); }
        In.Airspeed = Airspeed.Load();
        In.Gain = Gain.Load()*Volume.Load();
        In.Cabin = Cabin.Load();
        In.Behind = Behind.Load();
        In.Distance = Distance.Load();
        In.Height = Height.Load();
        In.Reverse = Reverse.Load();
        Mix.SetNumUninitialized(Count,EAllowShrinking::No);
        Synth.Render(In,Mix.GetData(),Count);
        Audio.SetNumUninitialized(Count*sizeof(int16));
        int16* Samples = reinterpret_cast<int16*>(Audio.GetData());
        for (int32 I=0; I<Count; ++I) Samples[I] = int16(FMath::Clamp(Mix[I]*32767.f,-32000.f,32000.f));
        return Count;
    }
private:
    FTurbofanSynth Synth;
    TArray<float> Mix;
};
