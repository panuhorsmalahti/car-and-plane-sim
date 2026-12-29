#include "SoundStage.h"
#include "HeadSynth.h"
#include "RoomSynth.h"
#include "SimSettings.h"
#include "SynthSound.h"
#include "AudioDevice.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Features/IModularFeatures.h"
#include "GameFramework/PlayerController.h"
#include "IAudioExtensionPlugin.h"
#include "Sound/SoundSubmix.h"

namespace SoundStageParts
{
TAtomic<float> Size{10.f}, Seconds{.3f}, Bright{5000.f}, Early{0.f}, Tail{0.f};
TAtomic<int32> Outputs{2};
constexpr float Farthest = 6000;

class FRoomEffect final : public FSoundEffectSubmix
{
    virtual void Init(const FSoundEffectSubmixInitData&) override { Synth = MakeUnique<FRoomSynth>(); }
    virtual void OnPresetChanged() override {}
    virtual uint32 GetDesiredInputChannelCountOverride() const override { return 2; }
    virtual void OnProcessAudio(const FSoundEffectSubmixInputData& In,FSoundEffectSubmixOutputData& Out) override
    {
        Outputs = In.NumDeviceChannels;
        if (In.NumChannels!=2 || Out.NumChannels<2) return;
        FRoomSynth::FInput Room;
        Room.Size = Size.Load(); Room.Seconds = Seconds.Load(); Room.Bright = Bright.Load(); Room.Early = Early.Load(); Room.Tail = Tail.Load();
        Mix.SetNumUninitialized(In.NumFrames*2,EAllowShrinking::No);
        Synth->Render(Room,In.AudioBuffer->GetData(),Mix.GetData(),In.NumFrames);
        float* To = Out.AudioBuffer->GetData();
        const int32 Wide = Out.NumChannels;
        for (int32 I=0; I<In.NumFrames; ++I)
        {
            To[I*Wide] += Mix[2*I]; To[I*Wide+1] += Mix[2*I+1];
            // The room is behind the listener too.
            if (Wide>=6) { To[I*Wide+4] += .8f*Mix[2*I+1]; To[I*Wide+5] += .8f*Mix[2*I]; }
        }
    }
    TUniquePtr<FRoomSynth> Synth;
    TArray<float> Mix;
};

class FTwoEars final : public IAudioSpatialization
{
public:
    virtual void Initialize(const FAudioPluginInitializationParams With) override
    {
        Heads.SetNum(With.NumSources);
    }
    virtual bool IsSpatializationEffectInitialized() const override { return true; }
    virtual void OnInitSource(const uint32 Source,const FName&,USpatializationPluginSourceSettingsBase*) override
    {
        if (Heads.IsValidIndex(Source)) Heads[Source] = FHeadSynth();
    }
    virtual void ProcessAudio(const FAudioPluginSourceInputData& In,FAudioPluginSourceOutputData& Out) override
    {
        if (!Heads.IsValidIndex(In.SourceId) || In.NumChannels!=1) return;
        const auto& At = *In.SpatializationParams;
        Heads[In.SourceId].Render({float(At.EmitterPosition.X),float(At.EmitterPosition.Y),float(At.EmitterPosition.Z),1-At.NonSpatializedAmount},
            In.AudioBuffer->GetData(),Out.AudioBuffer.GetData(),In.AudioBuffer->Num());
    }
private:
    TArray<FHeadSynth> Heads;
};

class FTwoEarsFactory final : public IAudioSpatializationFactory
{
    virtual FString GetDisplayName() override { return TEXT("TwoEars"); }
    virtual bool SupportsPlatform(const FString&) override { return true; }
    virtual TAudioSpatializationPtr CreateNewSpatializationPlugin(FAudioDevice*) override { return MakeShared<FTwoEars,ESPMode::ThreadSafe>(); }
};

// One bus for the life of the program: the audio device keeps hold of it.
USoundSubmix* Bus(UWorld& World)
{
    static USoundSubmix* Room = nullptr;
    static uint32 Known = MAX_uint32;
    FAudioDevice* Device = World.GetAudioDeviceRaw();
    if (!Device) return nullptr;
    if (!Room)
    {
        Room = NewObject<USoundSubmix>(GetTransientPackage(),TEXT("RoomSubmix"));
        Room->AddToRoot();
        Room->SubmixEffectChain.Add(NewObject<URoomPreset>(Room));
    }
    if (Known!=Device->DeviceID) { Known = Device->DeviceID; Device->RegisterSoundSubmix(Room,true); }
    return Room;
}
}

FSoundEffectBase* URoomPreset::CreateNewEffect() const { return new SoundStageParts::FRoomEffect; }

void FSoundStage::Install()
{
    static SoundStageParts::FTwoEarsFactory Factory;
    IModularFeatures::Get().RegisterModularFeature(IAudioSpatializationFactory::GetModularFeatureName(),&Factory);
}

bool FSoundStage::TwoEars() { return FSimSettings::Get().Headphones && SoundStageParts::Outputs.Load()==2; }

void FSoundStage::Join(UAudioComponent* Voice)
{
    Voices.RemoveAll([](const FVoice& V) { return !V.Player.IsValid(); });
    Voices.AddDefaulted_GetRef().Player = Voice;
}

float FSoundStage::Level(const USoundWaveProcedural* Sound)
{
    const auto* V = Voices.FindByPredicate([Sound](const FVoice& Voice) { return Voice.Player.IsValid() && Voice.Player->Sound==Sound; });
    return V && V->Volume>=0 ? V->Volume : 1;
}

float FSoundStage::Blocked(const UWorld& World,const FVoice& Voice,const AActor* Listener,FVector Ear)
{
    // Sound bends round small things, so look past the edges of the source as well as at its middle.
    const auto& Player = *Voice.Player;
    const FVector At = Player.GetComponentLocation()+FVector(0,0,60);
    const double Wide = Player.AttenuationOverrides.NonSpatializedRadiusEnd*.67;
    const FVector Aside = ((At-Ear).GetSafeNormal()^FVector::UpVector)*Wide;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(SoundStage),false,Player.GetOwner());
    if (Listener) Query.AddIgnoredActor(Listener);
    int32 Hidden = 0;
    for (const FVector& Spot : {At,At+FVector(0,0,Wide*.8),At+Aside,At-Aside}) Hidden += World.LineTraceTestByChannel(Ear,Spot,ECC_Visibility,Query);
    return Hidden/4.f;
}

void FSoundStage::Feel(const UWorld& World,const AActor* Listener,FVector Ear)
{
    using namespace SoundStageParts;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(SoundStage),false,Listener);
    // All round and overhead; the ground says nothing about a room. A few rays a frame, all at once after a jump.
    const bool Jump = !Felt || FVector::DistSquared(Ear,LastEar)>FMath::Square(1500.);
    Felt = true; LastEar = Ear;
    for (int32 N=0; N<(Jump ? Rays : 3); ++N)
    {
        Ray = (Ray+1)%Rays;
        const double Up = FMath::Square((Ray+.5)/Rays)*.98+.02, Round = Ray*2.39996, Flat = FMath::Sqrt(1-Up*Up);
        FHitResult Hit;
        Reach[Ray] = World.LineTraceSingleByChannel(Hit,Ear,Ear+FVector(Flat*FMath::Cos(Round),Flat*FMath::Sin(Round),Up)*Farthest,ECC_Visibility,Query) ? float(FMath::Max(Hit.Distance,30.)) : -1;
    }
    float Walls = 0, Sum = 0;
    for (float R : Reach) if (R>0) { ++Walls; Sum += R/100; }
    Closed = Walls/Rays;
    Size = Walls>0 ? FMath::Clamp(1.33f*Sum/Walls,1.5f,45.f) : 20.f;
}

void FSoundStage::Update(UWorld& World,const APlayerController& PC,FVector Ear,bool Enclosed,float Dt)
{
    using namespace SoundStageParts;
    if (Dt<=0) return;
    const APawn* Pawn = PC.GetPawn();
    const bool Own = Pawn && PC.GetViewTarget()==Pawn;
    Feel(World,Pawn,Ear);
    // Sabine's rule: walls and what stands by them swallow about a fifth, and an opening everything.
    const float Swallow = FMath::Min(1.f,.18f+.5f/Size+.8f*(1-Closed));
    Seconds = FMath::Clamp(.161f*Size/(4*Swallow),.12f,4.f);
    Early = .42f*Closed; Tail = .55f*Closed*Closed;
    float Cut = FMath::Lerp(6500.f,3800.f,FMath::Clamp(Size/40,0.f,1.f));
    if (Enclosed)
    {
        // Trim and seats leave a cabin nearly dry, and little of the room outside comes in.
        if (Closed<.6f) { Size = 2; Seconds = .12f; Early = .10f; Tail = .05f; Cut = 2500; }
        else { Early *= .35f; Tail *= .35f; Cut = 900; }
    }
    SoundStageParts::Size = Size; SoundStageParts::Seconds = Seconds; SoundStageParts::Early = Early; SoundStageParts::Tail = Tail; Bright = Cut;

    // Ears close up after a blow and open again over a second or two. A warning only asks for room.
    Shock = FMath::Max(Shock*FMath::Exp(-Dt/1.1f),FMath::Min(1.f,Blow));
    Blow = 0;
    bool Warned = false;
    for (const auto& V : Voices)
        if (V.Player.IsValid() && V.Player->GetWorld()==&World)
            if (const auto* Deck = Cast<UCockpitSound>(V.Player->Sound)) Warned |= Deck->Gain.Load()>0 && (Deck->Bell.Load() || Deck->Horn.Load());
    Alarm = FMath::FInterpConstantTo(Alarm,Warned ? 1.f : 0.f,Dt,Warned ? 6.f : 1.5f);

    USoundSubmix* Room = Bus(World);
    const int32 Ears = TwoEars();
    for (auto& V : Voices)
    {
        UAudioComponent* Player = V.Player.Get();
        if (!Player || Player->GetWorld()!=&World) continue;
        const bool Placed = Player->AttenuationOverrides.bSpatialize;
        if ((V.Wait -= Dt)<=0)
        {
            const bool First = V.Volume<0;
            V.Wait = First ? FMath::FRandRange(.02f,.12f) : .12f;
            V.HiddenTo = !Placed || (Own && Player->GetOwner()==Pawn) ? 0.f : Blocked(World,V,Pawn,Ear);
            if (First) V.Hidden = V.HiddenTo;
        }
        V.Hidden = FMath::FInterpTo(V.Hidden,V.HiddenTo,Dt,7.f);
        const bool Crash = Player->Sound && Player->Sound->IsA<UCrashSound>(), Deck = Player->Sound && Player->Sound->IsA<UCockpitSound>();
        const float Volume = (1-.62f*V.Hidden)*(Crash ? 1.f : 1-.72f*Shock)*(Crash || Deck ? 1.f : 1-.5f*Alarm);
        const float Low = 20000*FMath::Pow(.032f,V.Hidden)*(Crash ? 1.f : FMath::Pow(.12f,Shock));
        const float Send = 1-.6f*V.Hidden;
        if (V.Ears!=Ears && Placed)
        {
            // A playing sound keeps the way it was started.
            V.Ears = Ears;
            auto Way = Player->AttenuationOverrides;
            Way.SpatializationAlgorithm = Ears ? SPATIALIZATION_HRTF : SPATIALIZATION_Default;
            Player->Stop();
            Player->AdjustAttenuation(Way);
            Player->Play();
            V.Volume = V.Cut = V.Send = -1;
        }
        if (FMath::Abs(V.Volume-Volume)>.004f) Player->SetVolumeMultiplier(V.Volume = Volume);
        if (V.Cut<0) Player->SetLowPassFilterEnabled(true);
        if (FMath::Abs(V.Cut-Low)>.02f*Low) Player->SetLowPassFilterFrequency(V.Cut = Low);
        if (Room && FMath::Abs(V.Send-Send)>.02f) Player->SetSubmixSend(Room,V.Send = Send);
    }
}
