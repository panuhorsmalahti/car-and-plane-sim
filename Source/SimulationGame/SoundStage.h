#pragma once
#include "CoreMinimal.h"
#include "Sound/SoundEffectSubmix.h"
#include "SoundStage.generated.h"

class APlayerController;
class UAudioComponent;
class USoundWaveProcedural;

// Runs FRoomSynth on everything that is sent to it.
UCLASS()
class URoomPreset : public USoundEffectSubmixPreset
{
    GENERATED_BODY()
public:
    URoomPreset(const FObjectInitializer& Init) : Super(Init) {}
    virtual FText GetAssetActionName() const override { return FText::FromString(TEXT("Room")); }
    virtual UClass* GetSupportedClass() const override { return StaticClass(); }
    virtual USoundEffectPreset* CreateNewPreset(UObject* Parent,FName Name,EObjectFlags Flags) const override { return NewObject<URoomPreset>(Parent,StaticClass(),Name,Flags); }
    virtual FSoundEffectBase* CreateNewEffect() const override;
    virtual void Init() override {}
};

// Where every sound meets the ear: walls muffle what is behind them, the space around the listener answers, headphones
// get a pair of ears, and a crash or a warning pushes the rest back for a moment.
class FSoundStage
{
public:
    // Offers the headphone sound to the engine; before the audio device starts.
    static void Install();
    // The components are found again by the stage; a lost one is forgotten.
    static void Join(UAudioComponent* Voice);
    // A blow to the ears, 0 to 1.
    static void Strike(float Force) { Blow = FMath::Max(Blow,Force); }
    // Loudness after walls and ducking, for a mix made without the engine.
    static float Level(const USoundWaveProcedural* Sound);
    static bool TwoEars();

    void Update(UWorld& World,const APlayerController& PC,FVector Ear,bool Enclosed,float Dt);
    // What the listener is standing in.
    float Size = 10, Closed = 0, Seconds = .3f, Early = 0, Tail = 0;
    float Shock = 0, Alarm = 0;

private:
    struct FVoice
    {
        TWeakObjectPtr<UAudioComponent> Player;
        float Hidden = 0, HiddenTo = 0, Wait = 0;
        float Volume = -1, Cut = -1, Send = -1;
        int32 Ears = -1;
    };
    static inline TArray<FVoice> Voices;
    static inline float Blow = 0;
    static float Blocked(const UWorld& World,const FVoice& Voice,const AActor* Listener,FVector Ear);
    void Feel(const UWorld& World,const AActor* Listener,FVector Ear);
    static constexpr int32 Rays = 36;
    float Reach[Rays] = {};
    int32 Ray = 0;
    bool Felt = false;
    FVector LastEar = FVector::ZeroVector;
};
