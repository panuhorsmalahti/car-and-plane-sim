#include "UseTarget.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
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

void AUseTarget::Configure(AActor* Panel, UPointLightComponent* Lamp)
{
    Door = Panel;
    Light = Lamp;
    if (Door) ClosedPosition = Door->GetActorLocation();
    SetActorTickEnabled(Door != nullptr);
}

void AUseTarget::ConfigureHangar(AActor* Panel)
{
    Hangar = true;
    Configure(Panel,nullptr);
}

FString AUseTarget::Prompt() const
{
    if (Hangar) return State.OpenRequested ? TEXT("Close hangar entrance") : TEXT("Open hangar entrance");
    if (Light) return Light->IsVisible() ? TEXT("Turn light off") : TEXT("Turn light on");
    return State.OpenRequested ? TEXT("Close garage") : TEXT("Open garage");
}

void AUseTarget::ActivateTarget()
{
    if (Light) Light->ToggleVisibility();
    if (Door) State.OpenRequested = !State.OpenRequested;
}

void AUseTarget::Tick(float Seconds)
{
    Super::Tick(Seconds);
    if (!IsValid(Door.Get())) return;
    if (State.Offset == (State.OpenRequested ? FGarageState::Travel : 0.f)) return;

    FCollisionObjectQueryParams Occupants(ECC_Pawn);
    Occupants.AddObjectTypesToQuery(ECC_Vehicle);
    const bool Occupied = GetWorld()->OverlapAnyTestByObjectType(
        ClosedPosition, FQuat::Identity, Occupants,
        FCollisionShape::MakeBox(Hangar ? FVector(160,30,120) : FVector(30,160,120)));
    State.Advance(Seconds, Occupied);
    Door->SetActorLocation(ClosedPosition + (Hangar ? FVector(State.Offset,0,0) : FVector(0,State.Offset,0)));
}
