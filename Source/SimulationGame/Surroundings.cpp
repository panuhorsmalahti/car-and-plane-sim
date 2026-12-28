#include "Surroundings.h"
#include "Airliner.h"
#include "HelsinkiTraffic.h"
#include "SimGameMode.h"
#include "Skyline.h"
#include "Walker.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SceneCaptureComponentCube.h"
#include "Components/SphereReflectionCaptureComponent.h"
#include "Engine/SceneCaptureCube.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Scalability.h"

void FSurroundings::Prepare(ASimGameMode& Game)
{
    // The engine looks through a cube camera of its own. Its list of what to leave out also counts for Nanite meshes,
    // which ignore bVisibleInReflectionCaptures.
    UWorld* World = Game.GetWorld();
    for (TActorIterator<ASceneCaptureCube> Cube(World); Cube; ++Cube)
    {
        auto& Out = Cube->GetCaptureComponentCube()->HiddenActors;
        Out.Reset();
        for (TActorIterator<ASkyline> It(World); It; ++It) Out.Add(*It);
        for (TActorIterator<AAirliner> It(World); It; ++It) Out.Add(*It);
        for (TActorIterator<AWalker> It(World); It; ++It) Out.Add(*It);
        if (Game.Traffic) Out.Add(Game.Traffic);
        // Headlamps would leave their pool of light behind in every mirror after the car has gone.
        Cube->GetCaptureComponentCube()->ShowFlags.SetSpotLights(false);
    }
}

void FSurroundings::Update(ASimGameMode& Game,float Dt)
{
    if (!FApp::CanEverRender()) return;
    UWorld* World = Game.GetWorld();
    const auto* PC = World->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager || World->GetTimeSeconds()<1) return;
    const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
    const APawn* Pawn = PC->GetPawn();
    FVector At = Pawn && FVector::Dist(Pawn->GetActorLocation(),Eye)<8000 ? Pawn->GetActorLocation()+FVector(0,0,70) : Eye;
    const bool Jet = Pawn && Pawn->IsA<AAirliner>();
    // High up there is only sky to mirror. The lowest quality level does without, and Lumen traces its own.
    const auto Quality = Scalability::GetQualityLevels();
    const bool Wanted = At.Z<12000 && Quality.ReflectionQuality>=1 && Quality.GlobalIlluminationQuality<4;
    if (!Wanted)
    {
        for (auto& Place : Places) if (Place) Place->Destroy();
        Places.Reset();
        Seen.Reset();
        Since = 1000;
        return;
    }
    const FVector Pace = Dt>1e-4f && FVector::Dist(At,LastAt)<2000 ? (At-LastAt)/Dt : FVector::ZeroVector;
    LastAt = At;
    Since += Dt;
    const auto& Sky = Game.Weather;
    const FVector4f Now(float(Game.Clock.Hour),Game.LampsLit(),FMath::Min(1.f,float(Sky.Rain+.7f*Sky.Mist)),float(Sky.Wetness));
    double Nearest = 1e9;
    for (const auto& Place : Places) if (Place) Nearest = FMath::Min(Nearest,FVector::Dist(Place->GetActorLocation(),At));
    // Every 14 m in town, further apart at speed: the views need a few frames each.
    const double Speed = Pace.Size(), Apart = (Jet ? 3000 : 1400)+Speed*.75;
    const float Reach = float((Jet ? 7000 : 4200)+Speed*1.6);
    if (Nearest>Apart && (Since>.3 || Places.IsEmpty()))
    {
        Since = 0;
        // A little ahead, since it is ready a moment later. After a jump the sky and the lamps may still be settling, and
        // the very first view is caught before there is a camera to hide the car from: those are taken twice.
        Places.Add(Catch(Game,At+Pace.GetClampedToMaxSize(5000)*.35,Reach));
        Seen.Add(Nearest>10000 ? FVector4f(-9,0,0,0) : Now);
        Retaken = 0;
        while (Places.Num()>4)
        {
            if (Places[0]) Places[0]->Destroy();
            Places.RemoveAt(0);
            Seen.RemoveAt(0);
        }
    }
    // Taken again when the light there has changed, the nearest first and one at a time.
    Retaken += Dt;
    if (Retaken<1) return;
    int32 Stale = INDEX_NONE;
    double Closest = 1e9;
    for (int32 I = 0; I<Places.Num(); ++I)
    {
        const FVector4f Off = Seen[I]-Now;
        const double Away = Places[I] ? FVector::Dist(Places[I]->GetActorLocation(),At) : 1e9;
        if (FMath::Max(FMath::Max(FMath::Abs(Off.X)*.4f,FMath::Abs(Off.Y)),FMath::Max(FMath::Abs(Off.Z),FMath::Abs(Off.W)))>.05f && Away<Closest) { Stale = I; Closest = Away; }
    }
    if (Stale==INDEX_NONE) return;
    Retaken = 0;
    Seen[Stale] = Now;
    Prepare(Game);
    CastChecked<USphereReflectionCaptureComponent>(Places[Stale]->GetRootComponent())->RefreshCapture(false,true);
}

AActor* FSurroundings::Catch(ASimGameMode& Game,FVector At,float Reach)
{
    Prepare(Game);
    auto* Holder = Game.GetWorld()->SpawnActor<AActor>();
    auto* Place = NewObject<USphereReflectionCaptureComponent>(Holder);
    Place->bRuntimeCapture = true;
    Place->SetMobility(EComponentMobility::Movable);
    Place->InfluenceRadius = Reach;    // where two overlap the smaller wins
    Place->MaxViewDistance = 60000;
    Place->SetWorldLocation(At);
    // The world is lit by the sky in the views as it is outside them.
    Place->RuntimeSkylightScale = FLinearColor::White;
    Holder->SetRootComponent(Place);
    Place->RegisterComponent();
    return Holder;
}

void FSurroundings::Draw(UWorld* World)
{
    // UGameEngine::Tick only comes by when a capture has just been added, so views would stop after their first side.
    if (!Places.IsEmpty() && World->Scene && !UReflectionCaptureComponent::HasReflectionCapturesToUpdate())
        UReflectionCaptureComponent::UpdateReflectionCaptureContents(World,nullptr,false,false,true);
}
