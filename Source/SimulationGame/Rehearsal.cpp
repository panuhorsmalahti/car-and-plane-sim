#include "Rehearsal.h"
#include "Airliner.h"
#include "CarDamage.h"
#include "PersonRig.h"
#include "SimGameMode.h"
#include "Skyline.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "PipelineStateCache.h"
#include "ShaderCompiler.h"

namespace
{
    constexpr float RehearsalPace = .002f;
    constexpr double RehearsalWait = 30;     // s for one step; a first start may have to compile everything

    bool bRehearsed = false;

    int32 ShadersLeft()
    {
        int32 Jobs = int32(PipelineStateCache::NumActivePrecacheRequests());
#if WITH_EDITOR
        if (GShaderCompilingManager) Jobs += GShaderCompilingManager->GetNumRemainingJobs();
#endif
        return Jobs;
    }
}

void FRehearsal::Begin(ASimGameMode& Game)
{
    const TCHAR* Line = FCommandLine::Get();
    if (!FApp::CanEverRender()) return;
    if (!FParse::Param(Line,TEXT("Rehearse")) && (FCString::Strifind(Line,TEXT("RunTests")) || FCString::Strifind(Line,TEXT("-Film=")))) return;
    On = true;
    Start = Began = FPlatformTime::Seconds();
}

void FRehearsal::Look(ASimGameMode& Game,const FTransform& From,bool Deep)
{
    auto* PC = Game.GetWorld()->GetFirstPlayerController();
    if (!Eye.IsValid()) Eye = Game.GetWorld()->SpawnActor<ACameraActor>();
    if (!PC || !Eye.IsValid()) return;
    Eye->SetActorTransform(From);
    auto* Lens = Eye->GetCameraComponent();
    Lens->bConstrainAspectRatio = false;
    Lens->SetFieldOfView(70);
    // Photo mode's blur.
    auto& Set = Lens->PostProcessSettings;
    Set.bOverride_DepthOfFieldFstop = Set.bOverride_DepthOfFieldSensorWidth = Set.bOverride_DepthOfFieldBladeCount = Set.bOverride_DepthOfFieldMinFstop = Set.bOverride_DepthOfFieldFocalDistance = Deep;
    Set.DepthOfFieldFstop = 2.8f;
    Set.DepthOfFieldMinFstop = 1.2f;
    Set.DepthOfFieldSensorWidth = 36;
    Set.DepthOfFieldBladeCount = 7;
    Set.DepthOfFieldFocalDistance = 400;
    PC->SetViewTarget(Eye.Get());
}

void FRehearsal::Enter(ASimGameMode& Game)
{
    UWorld* World = Game.GetWorld();
    auto* PC = World->GetFirstPlayerController();
    ASkyline* Skyline = Cast<ASkyline>(PC->GetPawn());
    for (TActorIterator<ASkyline> It(World); It && !Skyline; ++It) if (!It->Rival) Skyline = *It;
    AAirliner* Jet = Cast<AAirliner>(PC->GetPawn());
    for (TActorIterator<AAirliner> It(World); It && !Jet; ++It) Jet = *It;
    // Wipers, lamps and drops on the glass need time to pass. An aircraft in the air cannot wait for them.
    UGameplayStatics::SetGlobalTimeDilation(World,(Step==Shower || Step==Night) && !Cast<AAirliner>(PC->GetPawn()) ? 1.f : RehearsalPace);
    switch (Step)
    {
    case Effects:
        if (Skyline)
        {
            const FTransform Body = Skyline->GetActorTransform();
            const FVector Ahead = Body.TransformPosition({450,0,10});
            // Smoke, soot, dust and flames; scraps, sparks and a dented skin; soil and rubber.
            if (auto* Trace = Skyline->FindComponentByClass<UTyreTrace>())
            {
                for (float Tone : {.04f,.93f,2.2f,3.f})
                    for (int32 I=0; I<3; ++I) Trace->Smoke(Ahead+FMath::VRand()*40,FVector::ZeroVector,160,.08f,.5f,Tone);
                Trace->Rubber(Ahead,Ahead+Body.GetUnitAxis(EAxis::X),1);
                Trace->Furrow(Ahead,Ahead+Body.GetUnitAxis(EAxis::X),1,.01f);
            }
            Skyline->Damage->Rehearse(true);
            Look(Game,FTransform(Body.TransformVector({-1,.25,-.25}).Rotation(),Body.TransformPosition({900,-220,150})));
        }
        break;
    case Shower:
        Game.Weather.Mode = FSummerWeather::Shower;
        Game.Weather.Rain = Game.Weather.Wetness = 1;
        break;
    case Night:
        Game.Weather.Mode = FSummerWeather::Fog;
        Game.Weather.Rain = .5f;
        Game.Weather.Mist = 1;
        Game.Clock.Set(0);
        break;
    case Views:
        Turned = 0;
        PC->SetViewTarget(Seat.IsValid() ? Seat.Get() : PC->GetPawn());
        break;
    case Folk:
        for (TObjectIterator<UPersonRig> It; It; ++It)
            if (It->GetWorld()==World)
            {
                It->Shelter();
                Look(Game,FTransform(FRotator(-6,0,0),It->GetComponentLocation()+FVector(-320,0,150)));
            }
        break;
    case Car:
        if (Skyline) Look(Game,FTransform(FRotator(-16,0,0),FVector(-35,34,63))*Skyline->GetActorTransform());
        break;
    case Deck:
        if (Jet) Look(Game,FTransform(FRotator(-14,0,0),FVector(1370,-49,157))*Jet->GetActorTransform());
        break;
    case Lens:
        Game.Weather = Weather;
        Game.Clock = Clock;
        if (Skyline) Look(Game,FTransform(FRotator(-8,150,0),FVector(520,-300,120))*Skyline->GetActorTransform(),true);
        break;
    case Back:
        Game.Weather = Weather;
        Game.Clock = Clock;
        if (Skyline) Skyline->Damage->Rehearse(false);
        PC->SetViewTarget(Seat.IsValid() ? Seat.Get() : PC->GetPawn());
        UGameplayStatics::SetGlobalTimeDilation(World,1);
        break;
    default: break;
    }
}

void FRehearsal::Advance(ASimGameMode& Game)
{
    if (!On) return;
    auto* PC = Game.GetWorld()->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager || !PC->GetPawn()) return;
    ++Frames;
    const double Now = FPlatformTime::Seconds();
    if (Step==Settle && Frames==1)
    {
        // Kept from the start, as the last step puts them back.
        Weather = Game.Weather;
        Clock = Game.Clock;
        Seat = PC->GetViewTarget();
        Place = PC->GetPawn()->GetActorLocation();
        PC->GetPawn()->DisableInput(PC);
        // Weather and lamps must follow at once.
        Interval = Game.GetActorTickInterval();
        Game.SetActorTickInterval(0);
        UGameplayStatics::SetGlobalTimeDilation(Game.GetWorld(),RehearsalPace);
    }
    // The player's own views, one after the other and back to the first.
    if (Step==Views && Frames%8==0)
    {
        auto* Skyline = Cast<ASkyline>(PC->GetPawn());
        auto* Jet = Cast<AAirliner>(PC->GetPawn());
        const int32 Count = Skyline ? 4 : Jet ? 3 : 0;
        if (Turned<Count)
        {
            ++Turned;
            if (Skyline) Skyline->NextView(); else Jet->NextView();
            return;
        }
    }
    const int32 Least = Step==Back ? 20 : Step==Views ? 42 : Step==Shower || Step==Night ? 30 : 12;
    if (Frames<Least || (ShadersLeft()>0 && Now-Began<RehearsalWait)) return;
    if (Step==Last) { Finish(Game); return; }
    // Once is enough; a new game later on only settles.
    Step = Step==Settle && bRehearsed ? int32(Back) : Step+1;
    Frames = 0;
    Began = Now;
    Enter(Game);
}

void FRehearsal::Finish(ASimGameMode& Game)
{
    auto* PC = Game.GetWorld()->GetFirstPlayerController();
    PC->GetPawn()->EnableInput(PC);
    Game.SetActorTickInterval(Interval);
    if (Eye.IsValid()) Eye->Destroy();
    On = false;
    bRehearsed = true;
    UE_LOG(LogTemp,Display,TEXT("Rehearsal took %.1f s; the player moved %.0f cm"),FPlatformTime::Seconds()-Start,FVector::Dist(Place,PC->GetPawn()->GetActorLocation()));
}
