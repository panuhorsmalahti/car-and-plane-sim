#pragma once

#include "CoreMinimal.h"
#include "Sound/SoundWaveProcedural.h"
#include "SkylineSound.generated.h"

// A four-stroke inline six fires three times per crank revolution.
// Only the atomic target values cross from the game to the audio thread.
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

    TAtomic<float> TargetRPM{900.f};
    TAtomic<float> TargetLoad{0.f};
    TAtomic<float> TargetGain{1.f};

    // Player volume for every instance of this generator.
    static inline TAtomic<float> Volume{1.f};

    virtual int32 OnGeneratePCMAudio(TArray<uint8>& Audio, int32 Count) override
    {
        const float RPM = TargetRPM.Load();
        const float Load = TargetLoad.Load();
        const float Gain = TargetGain.Load()*Volume.Load();
        Audio.SetNumUninitialized(Count * sizeof(int16));
        int16* Samples = reinterpret_cast<int16*>(Audio.GetData());
        for (int32 I=0; I<Count; ++I)
        {
            CurrentRPM += (RPM-CurrentRPM)*0.0007f;
            CurrentLoad += (Load-CurrentLoad)*0.0005f;
            CurrentGain += (Gain-CurrentGain)*0.0005f;
            Phase += UE_TWO_PI * CurrentRPM / (60.f*48000);
            if (Phase > UE_TWO_PI) Phase -= UE_TWO_PI;
            const float Pulse = FMath::Sin(3*Phase) + 0.53f*FMath::Sin(6*Phase)
                + 0.24f*FMath::Sin(9*Phase) + 0.14f*FMath::Sin(Phase);
            Samples[I] = static_cast<int16>(CurrentGain*(1650+CurrentLoad*3150)*Pulse);
        }
        return Count;
    }

private:
    float CurrentRPM = 900;
    float CurrentLoad = 0;
    float CurrentGain = 0;
    float Phase = 0;
};
