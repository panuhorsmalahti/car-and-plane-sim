#include "SynthSound.h"
#include "Airliner.h"
#include "Helsinki.h"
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
    UAudioComponent* Voice = Prepare(Sound,At->GetOwner(),Near);
    Voice->SetupAttachment(At);
    Voice->RegisterComponent();
    Voice->Play();
    return Voice;
}

UAudioComponent* USynthSound::Spread(USoundWaveProcedural* Sound,AActor* Owner,float Near)
{
    UAudioComponent* Voice = Prepare(Sound,Owner,Near);
    Voice->RegisterComponentWithWorld(Owner->GetWorld());
    Voice->Play();
    return Voice;
}

UAudioComponent* USynthSound::Prepare(USoundWaveProcedural* Sound,AActor* Owner,float Near)
{
    auto* Voice = NewObject<UAudioComponent>(Owner);
    Voice->bAutoDestroy = false;
    Voice->bOverrideAttenuation = true;
    auto& Way = Voice->AttenuationOverrides;
    Way.bAttenuate = false;
    Way.bAttenuateWithLPF = false;
    Way.bSpatialize = Near>0;
    Way.NonSpatializedRadiusStart = Near*2.5f;
    Way.NonSpatializedRadiusEnd = Near;
    if (FSoundStage::TwoEars()) Way.SpatializationAlgorithm = SPATIALIZATION_HRTF;
    Voice->SetSound(Sound);
    FSoundStage::Join(Voice);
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
    In.Bell = Bell.Load(); In.Horn = Horn.Load(); In.Shaker = Shaker.Load(); In.Clack = Clack.Load(); In.Power = Power.Load(); In.Chimes = Chimes.Load(); In.Clicks = Clicks.Load();
    In.Hiss = Hiss.Load(); In.Rain = Rain.Load(); In.Air = Air.Load(); In.Wipe = Wipe.Load(); In.Breath = Breath.Load();
    In.Code = Morse.Load(); In.Units = MorseUnits.Load(); In.Gain = Gain.Load()*Volume.Load();
    Synth.Render(In,Out,Count);
}

void UOutdoorSound::Fill(float* Out,int32 Count)
{
    FOutdoorSynth::FInput In;
    In.Rain = Rain.Load(); In.Wind = Wind.Load(); In.Trees = Trees.Load(); In.Birds = Birds.Load(); In.Roof = Roof.Load();
    In.Shut = Shut.Load(); In.Wet = Wet.Load(); In.Gain = Gain.Load()*Volume.Load(); In.Weight = Weight.Load(); In.Door = Door.Load();
    In.City = City.Load(); In.Gulls = Gulls.Load();
    In.Steps = Steps.Load(); In.Ground = Ground.Load(); In.Squeaks = Squeaks.Load(); In.Clunks = Clunks.Load();
    Synth.Render(In,Out,Count/2);
}

void UPlaceSound::Fill(float* Out,int32 Count)
{
    FPlaceSynth::FInput In;
    In.Kind = Kind.Load(); In.Wind = Wind.Load(); In.Shut = Shut.Load(); In.Gain = Gain.Load()*UOutdoorSound::Volume.Load(); In.Distance = Distance.Load();
    Synth.Render(In,Out,Count);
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

void FSoundscape::Surround(ASimGameMode& Game,FVector Ear,float Dt)
{
    using namespace Helsinki;
    const FVector2D Here(Ear);
    // Look round for water and woods now and then.
    if ((Survey -= Dt)<=0)
    {
        Survey = .5f;
        const auto& Map = Game.Map;
        int32 Shade = 0;
        for (int32 I=0; I<12; ++I) Shade += Map.Covers(FWorldMap::Forest,Here+FVector2D(I<4 ? 1200 : 4000,0).GetRotated(I*97.));
        Woods = Shade/12.f;
        Wet[0] = Wet[1] = false;
        if (Map.Covers(FWorldMap::Water,Here)) { Wet[0] = true; Water[0] = {Ear.X,Ear.Y,20}; }
        else for (int32 Pick=0; Pick<2; ++Pick)
            for (double Far=250; Far<9500 && !Wet[Pick]; Far*=1.35)
                for (int32 I=0; I<24 && !Wet[Pick]; ++I)
                {
                    const FVector2D P = Here+FVector2D(Far,0).GetRotated(I*15.);
                    // The second stretch lies well to one side of the first.
                    if (Pick && FVector2D::DotProduct((P-Here).GetSafeNormal(),(FVector2D(Water[0])-Here).GetSafeNormal())>.7) continue;
                    if (!Map.Covers(FWorldMap::Water,P)) continue;
                    Wet[Pick] = true; Water[Pick] = {P.X,P.Y,20};
                }
    }
    const float Town = float(1-FMath::SmoothStep(45000.,240000.,Ear.Y));
    // The streets are quietest at about half past three.
    const float Awake = .62f-.38f*FMath::Cos((Game.Clock.Hour-3.5f)/24*2*UE_PI);
    Sound->City.Store(Town*Awake);
    Sound->Trees.Store(FMath::Lerp(.28f,1.15f,Woods));
    Sound->Gulls.Store(FMath::Max(.38f*Town,Wet[0] ? .3f : .03f));

    // The power units stand where Scenery.cpp parks them.
    FVector Unit(-3000,Stand+4300,90);
    for (int32 I=0; I<11; I+=2)
        if (const FVector Next(42900.+I*7200,Stand+2450,90); FVector::DistSquared(Next,Ear)<FVector::DistSquared(Unit,Ear)) Unit = Next;
    const float Shut = Enclosed(Game.GetWorld()) ? 1.f : 0.f;
    for (int32 I=0; I<3; ++I)
    {
        const FVector At = I<2 ? Water[I] : Unit;
        const float Metres = float(FVector::Dist(At,Ear)/100), Edge = I<2 ? 100.f : 320.f;
        const float Gain = I<2 && !Wet[I] ? 0.f : (I<2 ? .8f*FMath::Min(1.f,5/(2+Metres)) : FMath::Min(1.f,9/FMath::Max(Metres,1.f)))*FMath::Clamp((Edge-Metres)/(Edge*.4f),0.f,1.f);
        if (!Spots[I])
        {
            if (Gain<=0) continue;
            Spots[I] = NewObject<UPlaceSound>(&Game);
            Spots[I]->Kind.Store(I<2 ? FPlaceSynth::Shore : FPlaceSynth::Apron);
            Spots[I]->Reseed(0x5AFE1A4Eu+I*7919);
            SpotVoices[I] = USynthSound::Spread(Spots[I],&Game,I<2 ? 250 : 200);
        }
        Spots[I]->Gain.Store(Gain);
        if (Gain<=0) continue;
        Spots[I]->Wind.Store(float(Game.Weather.Wind(2).Size2D()));
        Spots[I]->Shut.Store(Shut);
        Spots[I]->Distance.Store(Metres);
        // Glide along the shore instead of jumping from one find to the next.
        const FVector Was = SpotVoices[I]->GetComponentLocation();
        SpotVoices[I]->SetWorldLocation(FVector::Dist(Was,At)>12000 ? At : FMath::VInterpTo(Was,At,Dt,2.5f));
    }
}

void FSoundscape::Update(ASimGameMode& Game,float Dt)
{
    UWorld* World = Game.GetWorld();
    const auto* PC = World->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager) return;
    if (!Sound)
    {
        Sound = NewObject<UOutdoorSound>(&Game);
        USynthSound::Spread(Sound,&Game,0);
    }
    const FVector Ear = PC->PlayerCameraManager->GetCameraLocation();
    const auto& Sky = Game.Weather;
    const float Height = float(FMath::Max(0.,Ear.Z)/100);
    // The ground falls silent below an aircraft.
    Sound->Gain.Store(Dt<=0 ? 0.f : 1-FMath::SmoothStep(25.f,140.f,Height));
    Sound->Rain.Store(Sky.Liquid());
    Sound->Wet.Store(Sky.Wetness);
    Sound->Wind.Store(float(Sky.Wind(2).Size2D())+1.2f);
    // Birds sing by day, most in the early morning, and keep quiet in rain and fog.
    const float High = Game.Clock.Height(), Hour = Game.Clock.Hour;
    const float Dawn = Hour>3 && Hour<8 ? 1.f : .6f;
    Sound->Birds.Store(Dawn*FMath::SmoothStep(-3.f,5.f,High)*FMath::Max(0.f,1-2*Sky.Rain)*(1-.7f*Sky.Mist)*(Sky.Frozen() ? .12f : Sky.Season==FSimWeather::Autumn ? .4f : 1.f));
    Sound->Roof.Store(Game.Falling().Covered(Ear) ? 1.f : 0.f);
    Sound->Shut.Store(Enclosed(World) ? 1.f : 0.f);
    if (DoorLeft>0 && (DoorLeft -= Dt)<=0) Sound->Door.Store(0.f);
    Surround(Game,Ear,Dt);
    Stage.Update(*World,*PC,Ear,Enclosed(World),Dt);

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
