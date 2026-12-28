#pragma once
#include "CoreMinimal.h"
#include "AirframeSynth.h"
#include "TurbofanSound.h"
#include "Sound/SoundWaveProcedural.h"
#include "AirframeSound.generated.h"

// Plays FAirframeSynth. Only the atomic target values cross from the game to the audio thread.
UCLASS()
class UAirframeSound : public USoundWaveProcedural
{
    GENERATED_BODY()
public:
    UAirframeSound(const FObjectInitializer& Init) : Super(Init)
    {
        SetSampleRate(48000);
        NumChannels = 1;
        Duration = INDEFINITELY_LOOPING_DURATION;
    }
    TAtomic<float> Flaps{0.f}, Gear{0.f}, Wind{0.f}, Bump{0.f}, Cabin{0.f}, Gain{0.f}, Roll{0.f};
    TAtomic<float> Slip[3] = {};
    TAtomic<int32> Locks{0}, Bumps{0};

    // Where the listener is, seen from an aircraft.
    void Hear(const FTransform& Aircraft,const FVector& Ear,bool OnBoard)
    {
        const float Metres = float(FVector::Dist(Ear,Aircraft.GetLocation())/100);
        Cabin.Store(OnBoard ? 1.f : 0.f);
        Gain.Store(OnBoard ? .8f : FMath::Pow(FMath::Min(1.f,45/FMath::Max(1.f,Metres)),1.1f));
    }

    virtual int32 OnGeneratePCMAudio(TArray<uint8>& Audio,int32 Count) override
    {
        FAirframeSynth::FInput In;
        In.Flaps = Flaps.Load(); In.Gear = Gear.Load(); In.Wind = Wind.Load();
        for (int32 I=0; I<3; ++I) In.Slip[I] = Slip[I].Load();
        In.Locks = Locks.Load(); In.Bump = Bump.Load(); In.Bumps = Bumps.Load();
        In.Cabin = Cabin.Load(); In.Roll = Roll.Load();
        // The same slider as the engines.
        In.Gain = Gain.Load()*UTurbofanSound::Volume.Load();
        Mix.SetNumUninitialized(Count,EAllowShrinking::No);
        Synth.Render(In,Mix.GetData(),Count);
        Audio.SetNumUninitialized(Count*sizeof(int16));
        int16* Samples = reinterpret_cast<int16*>(Audio.GetData());
        for (int32 I=0; I<Count; ++I) Samples[I] = int16(FMath::Clamp(Mix[I]*32767.f,-32000.f,32000.f));
        return Count;
    }
private:
    FAirframeSynth Synth;
    TArray<float> Mix;
};
