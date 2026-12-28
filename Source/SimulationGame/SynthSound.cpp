#include "SynthSound.h"
#include "Airliner.h"
#include "SimGameMode.h"
#include "Skyline.h"
#include "Walker.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

UAudioComponent* USynthSound::Place(USoundWaveProcedural* Sound,USceneComponent* At,float Near)
{
    if (!At || !At->GetOwner()) return nullptr;
    auto* Voice = NewObject<UAudioComponent>(At->GetOwner());
    Voice->bAutoDestroy = false;
    Voice->bOverrideAttenuation = true;
    auto& Way = Voice->AttenuationOverrides;
    Way.bAttenuate = false;
    Way.bAttenuateWithLPF = false;
    Way.bSpatialize = true;
    Way.NonSpatializedRadiusStart = Near*2.5f;
    Way.NonSpatializedRadiusEnd = Near;
    Voice->SetSound(Sound);
    Voice->SetupAttachment(At);
    Voice->RegisterComponent();
    Voice->Play();
    return Voice;
}

void URideSound::Fill(float* Out,int32 Count)
{
    FRideSynth::FInput In;
    In.Speed = Speed.Load(); In.Air = Air.Load(); In.Wet = Wet.Load(); In.Grass = Grass.Load(); In.Touch = Touch.Load();
    In.Rain = Rain.Load(); In.Wipe = Wipe.Load(); In.Cabin = Cabin.Load(); In.Shut = Shut.Load(); In.Distance = Distance.Load();
    In.Gain = Gain.Load()*Volume.Load(); In.Bump = Bump.Exchange(0.f);
    In.Turns = Turns.Load(); In.Shifts = Shifts.Load(); In.Tugs = Tugs.Load(); In.Drops = Drops.Load(); In.Opens = Opens.Load();
    In.Slams = Slams.Load(); In.Ticks = Ticks.Load(); In.Tocks = Tocks.Load(); In.Knobs = Knobs.Load();
    Synth.Render(In,Out,Count);
}

void UPasserSound::Fill(float* Out,int32 Count)
{
    FPasserSynth::FInput In;
    In.Speed = Speed.Load(); In.Load = Load.Load(); In.Wet = Wet.Load(); In.Shut = Shut.Load(); In.Distance = Distance.Load();
    In.Gain = Gain.Load()*Volume.Load(); In.Kind = Kind.Load(); In.Van = Van.Load();
    Synth.Render(In,Out,Count);
}

void UCrashSound::Fill(float* Out,int32 Count)
{
    FCrashSynth::FInput In;
    In.Hit = Hit.Exchange(0.f); In.Glass = Glass.Exchange(0.f); In.Scrape = Scrape.Load(); In.Cabin = Cabin.Load();
    In.Gain = Gain.Load()*Volume.Load();
    Synth.Render(In,Out,Count);
}

void UCockpitSound::Fill(float* Out,int32 Count)
{
    FDeckSynth::FInput In;
    In.Bell = Bell.Load(); In.Horn = Horn.Load(); In.Power = Power.Load(); In.Chimes = Chimes.Load(); In.Clicks = Clicks.Load();
    In.Hiss = Hiss.Load(); In.Rain = Rain.Load(); In.Air = Air.Load(); In.Wipe = Wipe.Load(); In.Breath = Breath.Load();
    In.Code = Morse.Load(); In.Units = MorseUnits.Load(); In.Gain = Gain.Load()*Volume.Load();
    Synth.Render(In,Out,Count);
}

void UOutdoorSound::Fill(float* Out,int32 Count)
{
    FOutdoorSynth::FInput In;
    In.Rain = Rain.Load(); In.Wind = Wind.Load(); In.Trees = Trees.Load(); In.Birds = Birds.Load(); In.Roof = Roof.Load();
    In.Shut = Shut.Load(); In.Wet = Wet.Load(); In.Gain = Gain.Load()*Volume.Load(); In.Weight = Weight.Load(); In.Door = Door.Load();
    In.Steps = Steps.Load(); In.Ground = Ground.Load(); In.Squeaks = Squeaks.Load(); In.Clunks = Clunks.Load();
    Synth.Render(In,Out,Count/2);
}

bool FSoundscape::Enclosed(const UWorld* World)
{
    const auto* PC = World ? World->GetFirstPlayerController() : nullptr;
    const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
    if (!Pawn || PC->GetViewTarget()!=Pawn) return false;
    if (const auto* Car = Cast<ASkyline>(Pawn)) return Car->Inside();
    if (const auto* Jet = Cast<AAirliner>(Pawn)) return Jet->Inside();
    return false;
}

void FSoundscape::DoorMoves(bool Moving)
{
    if (!Sound) return;
    if (Moving) DoorLeft = .15f;
    else if (DoorLeft>0) { ++Sound->Clunks; DoorLeft = 0; }
    Sound->Door.Store(Moving ? 1.f : 0.f);
}

void FSoundscape::Update(ASimGameMode& Game,float Dt)
{
    UWorld* World = Game.GetWorld();
    const auto* PC = World->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager) return;
    if (!Sound)
    {
        Sound = NewObject<UOutdoorSound>(&Game);
        UGameplayStatics::PlaySound2D(World,Sound,1,1,0,nullptr,nullptr,false);
    }
    const FVector Ear = PC->PlayerCameraManager->GetCameraLocation();
    const auto& Sky = Game.Weather;
    const float Height = float(FMath::Max(0.,Ear.Z)/100);
    // The ground falls silent below an aircraft.
    Sound->Gain.Store(Dt<=0 ? 0.f : 1-FMath::SmoothStep(25.f,140.f,Height));
    Sound->Rain.Store(Sky.Rain);
    Sound->Wet.Store(Sky.Wetness);
    Sound->Wind.Store(float(Sky.Wind(2).Size2D())+1.2f);
    // Birds sing by day, most in the early morning, and keep quiet in rain and fog.
    const float High = Game.Clock.Height(), Hour = Game.Clock.Hour;
    const float Dawn = Hour>3 && Hour<8 ? 1.f : .6f;
    Sound->Birds.Store(Dawn*FMath::SmoothStep(-3.f,5.f,High)*FMath::Max(0.f,1-2*Sky.Rain)*(1-.7f*Sky.Mist));
    Sound->Roof.Store(Game.Falling().Covered(Ear) ? 1.f : 0.f);
    Sound->Shut.Store(Enclosed(World) ? 1.f : 0.f);
    if (DoorLeft>0 && (DoorLeft -= Dt)<=0) Sound->Door.Store(0.f);

    const auto* Walker = Cast<AWalker>(PC->GetPawn());
    if (!Walker) { Strode = 0; Aloft = false; return; }
    const auto* Legs = Walker->GetCharacterMovement();
    const double Pace = Walker->GetVelocity().Size2D();
    const FVector Feet = Walker->GetActorLocation();
    auto Tread = [&](float Weight)
    {
        const bool Under = Game.Falling().Covered(Feet);
        Sound->Ground.Store(Under || Game.Map.Paved(FVector2D(Feet)) ? FOutdoorSynth::Hard : FOutdoorSynth::Lawn);
        Sound->Weight.Store(Weight);
        ++Sound->Steps;
    };
    if (Legs->IsFalling()) { Aloft = true; Sinking = float(-Walker->GetVelocity().Z); return; }
    if (Aloft)
    {
        Aloft = false;
        if (Sinking>120) Tread(FMath::Clamp(Sinking/330,.6f,1.5f));
        Strode = 0;
    }
    if (Pace<20) { Strode = FMath::Min(Strode,30.); return; }
    // Longer strides at a run.
    const double Stride = FMath::GetMappedRangeValueClamped(FVector2D(100,500),FVector2D(68,165),Pace);
    Strode += Pace*Dt;
    if (Strode>=Stride)
    {
        Strode = FMath::Fmod(Strode,Stride);
        Tread(FMath::GetMappedRangeValueClamped(FVector2D(100,500),FVector2D(.34,.85),Pace)*(Walker->bIsCrouched ? .5f : 1.f));
    }
}
