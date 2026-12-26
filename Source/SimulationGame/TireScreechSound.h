#pragma once

#include "CoreMinimal.h"
#include "TireSynth.h"
#include "Sound/SoundWaveProcedural.h"
#include "TireScreechSound.generated.h"

// Plays FTireSynth. Only the atomic target values cross from the game to the audio thread.
UCLASS()
class UTireScreechSound : public USoundWaveProcedural
{
    GENERATED_BODY()
public:
    UTireScreechSound(const FObjectInitializer& Init) : Super(Init)
    {
        SetSampleRate(48000);
        NumChannels = 1;
        Duration = INDEFINITELY_LOOPING_DURATION;
    }

    TAtomic<float> Slide[4] = {}, Load[4] = {};
    TAtomic<float> Speed{0.f}, Wet{0.f}, Grass{0.f}, Tear{0.f}, Cabin{0.f};
    TAtomic<float> TargetGain{1.f};

    // Player volume for every instance of this generator.
    static inline TAtomic<float> Volume{1.f};

    virtual int32 OnGeneratePCMAudio(TArray<uint8>& Audio, int32 Count) override
    {
        FTireSynth::FInput In;
        for (int32 I=0; I<4; ++I) { In.Slide[I] = Slide[I].Load(); In.Load[I] = Load[I].Load(); }
        In.Speed = Speed.Load();
        In.Wet = Wet.Load();
        In.Grass = Grass.Load();
        In.Tear = Tear.Load();
        In.Cabin = Cabin.Load();
        In.Gain = TargetGain.Load()*Volume.Load();
        Mix.SetNumUninitialized(Count,EAllowShrinking::No);
        Synth.Render(In,Mix.GetData(),Count);
        Audio.SetNumUninitialized(Count*sizeof(int16));
        int16* Samples = reinterpret_cast<int16*>(Audio.GetData());
        for (int32 I=0; I<Count; ++I) Samples[I] = int16(FMath::Clamp(Mix[I]*32767.f,-32000.f,32000.f));
        return Count;
    }

private:
    FTireSynth Synth;
    TArray<float> Mix;
};
