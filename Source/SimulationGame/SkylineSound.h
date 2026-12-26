#pragma once

#include "CoreMinimal.h"
#include "EngineSynth.h"
#include "Sound/SoundWaveProcedural.h"
#include "SkylineSound.generated.h"

// Plays FEngineSynth. Only the atomic target values cross from the game to the audio thread.
UCLASS()
class USkylineSound : public USoundWaveProcedural
{
    GENERATED_BODY()
public:
    USkylineSound(const FObjectInitializer& Init) : Super(Init)
    {
        SetSampleRate(48000);
        NumChannels = 1;
        Duration = INDEFINITELY_LOOPING_DURATION;
    }

    TAtomic<float> TargetRPM{900.f}, TargetLoad{0.f}, TargetGain{1.f}, Broken{0.f};
    TAtomic<bool> Running{true}, Cranking{false};
    // Where the listener is: in this cabin, in another car, ahead or behind, and metres away.
    TAtomic<float> Cabin{0.f}, Shut{0.f}, Behind{1.f}, Distance{7.f};

    // Player volume for every instance of this generator.
    static inline TAtomic<float> Volume{1.f};

    virtual int32 OnGeneratePCMAudio(TArray<uint8>& Audio, int32 Count) override
    {
        FEngineSynth::FInput In;
        In.Rpm = TargetRPM.Load();
        In.Load = TargetLoad.Load();
        In.Gain = TargetGain.Load()*Volume.Load();
        In.Broken = Broken.Load();
        In.Running = Running.Load();
        In.Cranking = Cranking.Load();
        In.Cabin = Cabin.Load();
        In.Shut = Shut.Load();
        In.Behind = Behind.Load();
        In.Distance = Distance.Load();
        Mix.SetNumUninitialized(Count,EAllowShrinking::No);
        Synth.Render(In,Mix.GetData(),Count);
        Audio.SetNumUninitialized(Count*sizeof(int16));
        int16* Samples = reinterpret_cast<int16*>(Audio.GetData());
        for (int32 I=0; I<Count; ++I) Samples[I] = int16(FMath::Clamp(Mix[I]*32767.f,-32000.f,32000.f));
        return Count;
    }

private:
    FEngineSynth Synth;
    TArray<float> Mix;
};
