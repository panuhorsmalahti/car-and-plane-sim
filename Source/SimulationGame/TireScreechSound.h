#pragma once

#include "CoreMinimal.h"
#include "Sound/SoundWaveProcedural.h"
#include "TireScreechSound.generated.h"

// Procedural tire squeal: a slightly unstable harmonic squeal plus band-limited
// road hiss. The game thread only publishes atomic strength, pitch and gain.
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

    TAtomic<float> TargetStrength{0.f};
    TAtomic<float> TargetPitch{1.f};
    TAtomic<float> TargetGain{1.f};

    // Player volume for every instance of this generator.
    static inline TAtomic<float> Volume{1.f};

    virtual int32 OnGeneratePCMAudio(TArray<uint8>& Audio, int32 Count) override
    {
        const float ScreechStrength = TargetStrength.Load();
        const float PitchTarget = TargetPitch.Load();
        const float MasterGain = TargetGain.Load()*Volume.Load();
        const float TargetAmp = ScreechStrength * MasterGain;
        Audio.SetNumUninitialized(Count * sizeof(int16));
        int16* Samples = reinterpret_cast<int16*>(Audio.GetData());
        if (TargetAmp < 1.e-4f && CurrentAmp < 1.e-4f)
        {
            CurrentAmp = 0.f;
            FMemory::Memzero(Samples, Count * sizeof(int16));
            return Count;
        }
        constexpr float TwoPi = UE_TWO_PI;
        for (int32 I = 0; I < Count; ++I)
        {
            CurrentAmp += (TargetAmp - CurrentAmp) * 0.0016f;
            CurrentPitch += (PitchTarget - CurrentPitch) * 0.0008f;
            Time += 1.0 / 48000.0;
            // Slow pitch wobble and faster grip chatter make the squeal less synthetic.
            const float Wobble = 1.f + 0.020f * FMath::Sin(TwoPi * 5.3f * (float)Time)
                + 0.008f * FMath::Sin(TwoPi * 12.7f * (float)Time + 0.7f);
            const float Freq = CurrentPitch * 1080.f * Wobble;
            AdvancePhase(P1, Freq);
            AdvancePhase(P2, Freq * 2.01f);
            AdvancePhase(P3, Freq * 3.03f);
            AdvancePhase(P4, Freq * 4.97f);
            const float Squeal = 0.56f * FMath::Sin(P1) + 0.27f * FMath::Sin(P2 + 0.6f)
                + 0.11f * FMath::Sin(P3 + 1.3f) + 0.05f * FMath::Sin(P4);
            const float Flicker = 0.72f + 0.18f * FMath::Sin(TwoPi * 27.f * (float)Time + 1.1f * FMath::Sin(TwoPi * 6.3f * (float)Time))
                + 0.10f * FMath::Sin(TwoPi * 43.f * (float)Time);
            NoiseState = NoiseState * 1664525u + 1013904223u;
            const float White = (float)((NoiseState >> 9) & 0xFFFF) / 32768.f - 1.f;
            LowNoise += (White - LowNoise) * 0.36f;
            HissFilter += (LowNoise - HissFilter) * 0.10f;
            const float Hiss = (LowNoise - HissFilter) * 1.8f;
            const float Sample = Squeal * Flicker * 0.62f + Hiss * Flicker * 0.34f + (White - LowNoise) * 0.06f;
            Samples[I] = static_cast<int16>(FMath::Clamp(CurrentAmp * 6800.f * Sample, -32000.f, 32000.f));
        }
        return Count;
    }

private:
    static void AdvancePhase(float& Phase, float Frequency)
    {
        Phase += UE_TWO_PI * Frequency / 48000.f;
        if (Phase > UE_TWO_PI) Phase -= UE_TWO_PI;
    }

    float CurrentAmp = 0.f, CurrentPitch = 1.f;
    float P1 = 0.f, P2 = 0.4f, P3 = 1.1f, P4 = 2.0f;
    float LowNoise = 0.f, HissFilter = 0.f;
    uint32 NoiseState = 0x1234567u;
    double Time = 0.0;
};
