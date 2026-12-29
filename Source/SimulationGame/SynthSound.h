#pragma once
#include "CoreMinimal.h"
#include "CrashSynth.h"
#include "DeckSynth.h"
#include "OutdoorSynth.h"
#include "PasserSynth.h"
#include "PlaceSynth.h"
#include "RideSynth.h"
#include "SoundStage.h"
#include "Sound/SoundWaveProcedural.h"
#include "SynthSound.generated.h"

class UAudioComponent;

// Plays one of the sound models. Only atomic values cross from the game to the audio thread.
UCLASS(Abstract)
class USynthSound : public USoundWaveProcedural
{
    GENERATED_BODY()
public:
    USynthSound(const FObjectInitializer& Init) : Super(Init)
    {
        SetSampleRate(48000);
        NumChannels = 1;
        Duration = INDEFINITELY_LOOPING_DURATION;
    }
    // Starts a sound that belongs to a place. The models work out their own loudness, so only the direction is left to
    // the engine: nothing is panned closer than Near cm.
    static UAudioComponent* Place(USoundWaveProcedural* Sound,USceneComponent* At,float Near);
    // The same for a spot in the world, to be moved by hand, or with Near 0 for a sound all around.
    static UAudioComponent* Spread(USoundWaveProcedural* Sound,AActor* Owner,float Near);
    virtual int32 OnGeneratePCMAudio(TArray<uint8>& Audio,int32 Count) override
    {
        Mix.SetNumUninitialized(Count,EAllowShrinking::No);
        Fill(Mix.GetData(),Count);
        Audio.SetNumUninitialized(Count*sizeof(int16));
        int16* Samples = reinterpret_cast<int16*>(Audio.GetData());
        for (int32 I=0; I<Count; ++I) Samples[I] = int16(FMath::Clamp(Mix[I]*32767.f,-32000.f,32000.f));
        return Count;
    }
protected:
    static UAudioComponent* Prepare(USoundWaveProcedural* Sound,AActor* Owner,float Near);
    virtual void Fill(float*,int32) {}
private:
    TArray<float> Mix;
};

// Tyres on the road, wind, rain, and the car's own handles and doors.
UCLASS()
class URideSound : public USynthSound
{
    GENERATED_BODY()
public:
    TAtomic<float> Speed{0.f}, Air{0.f}, Wet{0.f}, Grass{0.f}, Touch{1.f}, Rain{0.f}, Wipe{0.f}, Cabin{0.f}, Shut{0.f}, Distance{6.f}, Gain{0.f};
    TAtomic<float> Bump{0.f};       // consumed by the generator
    TAtomic<int32> Turns{0}, Shifts{0}, Tugs{0}, Drops{0}, Opens{0}, Slams{0}, Ticks{0}, Tocks{0}, Knobs{0};
    static inline TAtomic<float> Volume{1.f};
protected:
    virtual void Fill(float* Out,int32 Count) override;
private:
    FRideSynth Synth;
};

UCLASS()
class UPasserSound : public USynthSound
{
    GENERATED_BODY()
public:
    TAtomic<float> Speed{0.f}, Load{.3f}, Wet{0.f}, Shut{0.f}, Distance{60.f}, Gain{0.f}, Kind{0.f};
    TAtomic<bool> Van{false};
    static inline TAtomic<float> Volume{1.f};
protected:
    virtual void Fill(float* Out,int32 Count) override;
private:
    FPasserSynth Synth;
};

UCLASS()
class UCrashSound : public USynthSound
{
    GENERATED_BODY()
public:
    TAtomic<float> Hit{0.f}, Glass{0.f};    // consumed by the generator
    TAtomic<float> Scrape{0.f}, Cabin{0.f}, Gain{1.f};
    static inline TAtomic<float> Volume{1.f};
protected:
    virtual void Fill(float* Out,int32 Count) override;
private:
    FCrashSynth Synth;
};

// Warnings, chimes, switches, fans, rain, radio static and Morse on the flight deck.
UCLASS()
class UCockpitSound : public USynthSound
{
    GENERATED_BODY()
public:
    TAtomic<bool> Bell{false}, Horn{false}, Power{false}, Shaker{false}, Clack{false};
    TAtomic<int32> Chimes{0}, Clicks{0};
    TAtomic<float> Hiss{0.f}, Rain{0.f}, Air{0.f}, Wipe{0.f}, Breath{0.f}, Gain{1.f};
    // One bit per tenth of a second, first unit in the lowest bit.
    TAtomic<uint64> Morse{0};
    TAtomic<int32> MorseUnits{0};
    static inline TAtomic<float> Volume{1.f};
protected:
    virtual void Fill(float* Out,int32 Count) override;
private:
    FDeckSynth Synth;
};

// Weather, birds and the player's own steps, in stereo.
UCLASS()
class UOutdoorSound : public USynthSound
{
    GENERATED_BODY()
public:
    UOutdoorSound(const FObjectInitializer& Init) : Super(Init) { NumChannels = 2; }
    TAtomic<float> City{0.f}, Gulls{0.f};
    TAtomic<float> Rain{0.f}, Wind{0.f}, Trees{.5f}, Birds{0.f}, Roof{0.f}, Shut{0.f}, Wet{0.f}, Gain{0.f}, Weight{.5f}, Door{0.f};
    TAtomic<int32> Steps{0}, Ground{0}, Squeaks{0}, Clunks{0};
    static inline TAtomic<float> Volume{1.f};
protected:
    virtual void Fill(float* Out,int32 Count) override;
private:
    FOutdoorSynth Synth;
};

// A shore or an apron at work.
UCLASS()
class UPlaceSound : public USynthSound
{
    GENERATED_BODY()
public:
    TAtomic<int32> Kind{0};
    TAtomic<float> Wind{0.f}, Shut{0.f}, Gain{0.f}, Distance{10.f};
    void Reseed(uint32 Seed) { Synth.Reseed(Seed); }    // before it plays
protected:
    virtual void Fill(float* Out,int32 Count) override;
private:
    FPlaceSynth Synth;
};

// Keeps the outdoor sound in step with the world and the player.
USTRUCT()
struct FSoundscape
{
    GENERATED_BODY()
    void Update(class ASimGameMode& Game,float Dt);
    void Flick() { if (Sound) ++Sound->Squeaks; }
    void DoorMoves(bool Moving);
    FSoundStage Stage;
    // A listener sitting in a closed vehicle hears everything outside through its glass.
    static bool Enclosed(const UWorld* World);
private:
    UPROPERTY()
    TObjectPtr<UOutdoorSound> Sound;
    // Two stretches of the nearest shore, and the nearest ground power unit.
    UPROPERTY()
    TObjectPtr<UPlaceSound> Spots[3];
    UPROPERTY()
    TObjectPtr<UAudioComponent> SpotVoices[3];
    void Surround(class ASimGameMode& Game,FVector Ear,float Dt);
    FVector Water[2] = {};
    bool Wet[2] = {};
    float Woods = 0, Survey = 0;
    double Strode = 0;
    float Sinking = 0;
    bool Aloft = false, Moved = false;
    float DoorLeft = 0;
};
