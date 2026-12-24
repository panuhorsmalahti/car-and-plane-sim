#pragma once
#include "CoreMinimal.h"
#include "Sound/SoundWaveProcedural.h"
#include "TurbofanSound.generated.h"

// Smooth fan tones and filtered exhaust noise on the audio thread.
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
    TAtomic<float> N1{0.f}, Gain{0.f}, Airspeed{0.f};

    // Player volume for every instance of this generator.
    static inline TAtomic<float> Volume{1.f};

    virtual int32 OnGeneratePCMAudio(TArray<uint8>& Audio,int32 Count) override
    {
        const float Speed = N1.Load(), DesiredGain = Gain.Load()*Volume.Load(), Wind = Airspeed.Load();
        Audio.SetNumUninitialized(Count*sizeof(int16));
        int16* Samples = reinterpret_cast<int16*>(Audio.GetData());
        for (int32 I=0; I<Count; ++I)
        {
            Current += (Speed-Current)*0.0007f;
            Level += (DesiredGain-Level)*0.0008f;
            Phase += UE_TWO_PI*(35+Current*65)/48000;
            if (Phase>UE_TWO_PI) Phase -= UE_TWO_PI;
            const float Noise = Random.FRand()*2-1;
            Rumble += (Noise-Rumble)*0.035f;
            Hiss += (Noise-Hiss)*0.28f;
            const float Fan = FMath::Sin(Phase)+0.3f*FMath::Sin(Phase*9)+0.12f*FMath::Sin(Phase*16);
            Samples[I] = static_cast<int16>(Level*(Current*(Fan*1250+Rumble*12500+Hiss*2400)+Wind*Hiss*3900));
        }
        return Count;
    }
private:
    FRandomStream Random{738};
    float Phase = 0, Current = 0, Level = 0, Hiss = 0, Rumble = 0;
};
