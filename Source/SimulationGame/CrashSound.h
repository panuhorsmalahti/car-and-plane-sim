#pragma once

#include "CoreMinimal.h"
#include "Sound/SoundWaveProcedural.h"
#include "CrashSound.generated.h"

// Synthesised body hits: a low thump, crumpling sheet metal, a ring of loose panels and falling
// glass, plus a steady scrape. The game thread only publishes atomic strengths.
UCLASS()
class UCrashSound : public USoundWaveProcedural
{
    GENERATED_BODY()
public:
    UCrashSound(const FObjectInitializer& Init) : Super(Init)
    {
        SetSampleRate(48000);
        NumChannels = 1;
        Duration = INDEFINITELY_LOOPING_DURATION;
    }
    TAtomic<float> Hit{0.f}, Glass{0.f};      // consumed by the generator
    TAtomic<float> Scrape{0.f}, Gain{1.f};
    static inline TAtomic<float> Volume{1.f};

    virtual int32 OnGeneratePCMAudio(TArray<uint8>& Audio,int32 Count) override
    {
        Audio.SetNumUninitialized(Count*sizeof(int16));
        auto* Out = reinterpret_cast<int16*>(Audio.GetData());
        const float Blow = Hit.Exchange(0.f), Shatter = Glass.Exchange(0.f);
        if (Blow>0) { Thump = FMath::Max(Thump,Blow); Crumple = FMath::Max(Crumple,Blow); Ring = FMath::Max(Ring,Blow); Beat = 0; }
        Tinkle = FMath::Max(Tinkle,Shatter);
        const float Rub = Scrape.Load(), Level = Gain.Load()*Volume.Load();
        if (Thump+Crumple+Ring+Tinkle+Rub+Drag<1e-4f) { FMemory::Memzero(Out,Count*sizeof(int16)); return Count; }
        static constexpr float Modes[] = {187.f,311.f,523.f,797.f,1213.f};
        for (int32 I=0; I<Count; ++I)
        {
            constexpr float Step = 1.f/48000;
            Beat += Step;
            const float White = Noise();
            Low += (White-Low)*.045f;
            Mid += (White-Mid)*.28f;
            // Buckling comes in cracks, not as a steady hiss.
            if (Noise()>1.f-.0022f*(1.f+3.f*Crumple)) Crackle = 1;
            Crackle *= .9965f;
            Thump *= .99988f;
            Crumple *= .99994f;
            Ring *= .999955f;
            Tinkle *= .99997f;
            Drag += (Rub-Drag)*.0009f;
            float Metal = 0;
            for (int32 M=0; M<5; ++M)
            {
                Phase[M] = FMath::Fmod(Phase[M]+UE_TWO_PI*Modes[M]*Step,UE_TWO_PI);
                Metal += FMath::Sin(Phase[M])/(1.5f+M);
            }
            if (Noise()>.9988f) { Chime = Noise()*.5f+.5f; Pitch = 3200+2600*Noise(); }
            Chime *= .9982f;
            Bell = FMath::Fmod(Bell+UE_TWO_PI*Pitch*Step,UE_TWO_PI);
            const float Sum = Thump*(FMath::Sin(UE_TWO_PI*(62.f-14.f*FMath::Min(Beat,1.f))*Beat)*.9f+Low*2.2f)
                +Crumple*(Mid*.75f*(.25f+Crackle)+Metal*.16f*Crackle)
                +Ring*Metal*.07f+Tinkle*(FMath::Sin(Bell)*Chime*.35f+(White-Mid)*.10f*Chime)
                +Drag*((Mid-Low)*.55f+Metal*.05f*(1+Low*6));
            Out[I] = int16(FMath::Clamp(Sum*Level*15000.f,-32000.f,32000.f));
        }
        return Count;
    }

private:
    float Noise() { State = State*1664525u+1013904223u; return float((State>>9)&0xFFFF)/32768.f-1.f; }
    uint32 State = 0x51F15EEDu;
    float Thump = 0, Crumple = 0, Ring = 0, Tinkle = 0, Drag = 0, Beat = 0;
    float Low = 0, Mid = 0, Crackle = 0, Chime = 0, Pitch = 4000, Bell = 0, Phase[5] = {};
};
