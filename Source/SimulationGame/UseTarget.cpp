#include "UseTarget.h"
#include "Components/LightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "SimGameMode.h"
#include "UObject/ConstructorHelpers.h"

AUseTarget::AUseTarget()
{
    PrimaryActorTick.bCanEverTick = true;
    auto* Button = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Switch"));
    SetRootComponent(Button);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    Button->SetStaticMesh(Cube.Object);
    Button->SetCollisionProfileName(TEXT("BlockAllDynamic"));
}

void AUseTarget::Configure(AActor* Panel, TConstArrayView<ULightComponent*> Lamps)
{
    Door = Panel;
    Lights.Reset();
    for (auto* Lamp : Lamps) Lights.Add(Lamp);
    if (Door) ClosedPosition = Door->GetActorLocation();
    SetActorTickEnabled(Door != nullptr);
}

void AUseTarget::ConfigureHangar(AActor* Panel)
{
    Hangar = true;
    Configure(Panel,{});
}

FString AUseTarget::Prompt() const
{
    if (Hangar) return State.OpenRequested ? TEXT("Close hangar entrance") : TEXT("Open hangar entrance");
    if (Lights.Num()) return Lights[0]->IsVisible() ? TEXT("Turn light off") : TEXT("Turn light on");
    return State.OpenRequested ? TEXT("Close garage") : TEXT("Open garage");
}

void AUseTarget::ActivateTarget()
{
    for (auto& Light : Lights) Light->ToggleVisibility();
    if (auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>()) Game->Soundscape.Flick();
    if (Door) State.OpenRequested = !State.OpenRequested;
}

void AUseTarget::Tick(float Seconds)
{
    Super::Tick(Seconds);
    if (!IsValid(Door.Get())) return;
    auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
    const auto* Ear = GetWorld()->GetFirstPlayerController();
    const bool Near = Game && Ear && Ear->GetPawn() && FVector::Dist(Ear->GetPawn()->GetActorLocation(),ClosedPosition)<3500;
    if (State.Offset == (State.OpenRequested ? FGarageState::Travel : 0.f))
    {
        if (Moving && Near) Game->Soundscape.DoorMoves(false);
        Moving = false;
        return;
    }
    if (Near) Game->Soundscape.DoorMoves(true);
    Moving = true;

    FCollisionObjectQueryParams Occupants(ECC_Pawn);
    Occupants.AddObjectTypesToQuery(ECC_Vehicle);
    const bool Occupied = GetWorld()->OverlapAnyTestByObjectType(
        ClosedPosition, FQuat::Identity, Occupants,
        FCollisionShape::MakeBox(Hangar ? FVector(160,30,120) : FVector(30,160,120)));
    State.Advance(Seconds, Occupied);
    Door->SetActorLocation(ClosedPosition + (Hangar ? FVector(State.Offset,0,0) : FVector(0,State.Offset,0)));
}
