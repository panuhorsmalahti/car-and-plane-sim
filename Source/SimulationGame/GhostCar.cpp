#include "GhostCar.h"
#include "SimGameMode.h"
#include "SimSettings.h"
#include "Skyline.h"
#include "VehicleArt.h"
#include "Components/MeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"

AGhostCar::AGhostCar()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AGhostCar::BeginPlay()
{
    Super::BeginPlay();
    SetActorHiddenInGame(true);
    FVehicleArt Art;
    if (!FApp::CanEverRender() || !Art.Read(TEXT("SkylineRival"))) return;
    Look = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Vehicles/M_Ghost.M_Ghost")),this);
    const FVector Road(0,0,-22-(32.66f-R34Suspension::StaticTireDeflection));
    for (const TCHAR* Layer : {TEXT("Coachwork"),TEXT("Body")}) Art.Mount(Layer,GetRootComponent(),Road);
    for (const auto& Hub : GetDefault<ASkyline>()->Drive->WheelSetups)
        Art.Mount(TEXT("Wheel"),GetRootComponent(),Hub.AdditionalOffset,FRotator(0,Hub.AdditionalOffset.Y<0 ? 180 : 0,0));
    TInlineComponentArray<UMeshComponent*> Meshes(this);
    for (UMeshComponent* Mesh : Meshes)
    {
        for (int32 I=0; I<Mesh->GetNumMaterials(); ++I) Mesh->SetMaterial(I,Look);
        Mesh->SetCastShadow(false);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }
}

void AGhostCar::Tick(float Seconds)
{
    Super::Tick(Seconds);
    const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
    const auto* PC = GetWorld()->GetFirstPlayerController();
    const auto* Car = PC ? Cast<ASkyline>(PC->GetPawn()) : nullptr;
    const auto& Track = Game->Track;
    const bool Show = Car && FSimSettings::Get().Ghost && !Game->Race && Track.Running && Track.BestTape.Num()>1 && Track.Current<Track.TapeTime;
    SetActorHiddenInGame(!Show);
    if (!Show) return;
    const FTransform Pose = Track.GhostPose(Track.Current);
    SetActorLocationAndRotation(Pose.GetLocation(),Pose.GetRotation());
    // Thin air when the two cars are in the same place.
    if (Look) Look->SetScalarParameterValue(TEXT("Solid"),FMath::Clamp(float((FVector::Dist(Pose.GetLocation(),Car->GetActorLocation())-250)/900),0.f,1.f));
}
