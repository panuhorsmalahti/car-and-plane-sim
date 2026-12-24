#pragma once

#include "CoreMinimal.h"
#include "Sound/SoundWaveProcedural.h"
#include "CockpitSound.generated.h"

// Flight deck audio: warnings, chimes, switch clicks, radio hiss and station
// identifiers in Morse. The game thread only publishes atomics.
UCLASS()
class UCockpitSound : public USoundWaveProcedural
{
    GENERATED_BODY()
public:
    UCockpitSound(const FObjectInitializer& Init) : Super(Init)
    {
        SetSampleRate(48000);
        NumChannels = 1;
        Duration = INDEFINITELY_LOOPING_DURATION;
    }

    TAtomic<bool> Bell{false}, Horn{false};
    TAtomic<int32> Chimes{0}, Clicks{0};
    TAtomic<float> Hiss{0.f};
    // One bit per tenth of a second, first unit in the lowest bit.
    TAtomic<uint64> Morse{0};
    TAtomic<int32> MorseUnits{0};

    // Player volume for every instance of this generator.
    static inline TAtomic<float> Volume{1.f};

    virtual int32 OnGeneratePCMAudio(TArray<uint8>& Audio, int32 Count) override
    {
        Audio.SetNumUninitialized(Count*sizeof(int16));
        int16* Samples = reinterpret_cast<int16*>(Audio.GetData());
        const float Gain = Volume.Load();
        const bool Ringing = Bell.Load(), Sounding = Horn.Load();
        const float Static = Hiss.Load();
        const uint64 Code = Morse.Load();
        const int32 Units = MorseUnits.Load();
        if (const int32 Now = Chimes.Load(); Now!=HeardChimes) { HeardChimes = Now; ChimeAge = 0; }
        if (const int32 Now = Clicks.Load(); Now!=HeardClicks) { HeardClicks = Now; ClickAge = 0; }
        for (int32 I=0;I<Count;++I)
        {
            constexpr double Step = 1.0/48000;
            Time += Step;
            float Sample = 0;
            auto Tone = [this](double Hertz) { return float(FMath::Sin(UE_DOUBLE_TWO_PI*Hertz*Time)); };
            Noise = Noise*1664525u+1013904223u;
            const float White = float((Noise>>9)&0xFFFF)/32768.f-1.f;
            // A clanging bell: two partials struck twelve times a second.
            if (Ringing) Sample += (Tone(1180)+.6f*Tone(1777))*.28f*float(FMath::Exp(-FMath::Fmod(Time,1./12)*42));
            if (Sounding) Sample += (Tone(220)>0 ? .16f : -.16f)*(FMath::Fmod(Time,.6)<.42 ? 1.f : 0.f);
            if (ChimeAge<1.2)
            {
                Sample += .3f*float(FMath::Exp(-ChimeAge*3.2))*(Tone(660)+.5f*Tone(990));
                ChimeAge += Step;
            }
            if (ClickAge<.012)
            {
                Sample += .35f*White*float(FMath::Exp(-ClickAge*600));
                ClickAge += Step;
            }
            if (Units>0)
            {
                // Dash-dot groups, then a pause before the identifier repeats.
                const int32 Unit = int32(FMath::Fmod(Time/.1,double(Units+20)));
                if (Unit<Units && Unit<64 && (Code>>Unit)&1) Sample += .13f*Tone(1020);
            }
            Low += (White-Low)*.22f;
            Sample += Static*Low*.12f;
            Samples[I] = static_cast<int16>(FMath::Clamp(Sample*Gain*11000.f,-32000.f,32000.f));
        }
        return Count;
    }

private:
    double Time = 0, ChimeAge = 10, ClickAge = 10;
    int32 HeardChimes = 0, HeardClicks = 0;
    float Low = 0;
    uint32 Noise = 0x2468ace1u;
};
