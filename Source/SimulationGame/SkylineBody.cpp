#include "Skyline.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "ProceduralMeshComponent.h"
#include "VehicleArt.h"

void ASkyline::BuildBody()
{
    FVehicleArt Art;
    if (!ensureMsgf(Art.Read(TEXT("Skyline")),TEXT("Failed to load Skyline.vmesh"))) return;
    auto* Chassis = GetRootComponent();
    const FVector Road(0,0,-54.66);
    Art.Mount(TEXT("Body"),Chassis,Road);
    Steering = Art.Mount(TEXT("Steering"),Chassis,Road+FVector(17,34,83));
    Tach = Art.Mount(TEXT("Tach"),Chassis,Road+FVector(38.33,27,87));
    Speedometer = Art.Mount(TEXT("Speed"),Chassis,Road+FVector(38.33,41,87));
    for (const FChaosWheelSetup& Hub : Drive->WheelSetups)
    {
        auto* Pivot = NewObject<USceneComponent>(this);
        Pivot->SetupAttachment(Chassis);
        Pivot->SetRelativeLocation(Hub.AdditionalOffset);
        Pivot->RegisterComponent();
        Wheels.Add(Pivot);
        Art.Mount(TEXT("Wheel"),Pivot,FVector::ZeroVector,FRotator(0,Hub.AdditionalOffset.Y<0 ? 180 : 0,0));
    }
}

void ASkyline::UpdateInstruments()
{
    if (!Steering) return;
    Steering->SetRelativeRotation(FRotator(0,0,Drive->GetSteeringInput()*350));
    Tach->SetRelativeRotation(FRotator(0,0,-126+252*Drive->GetEngineRotationSpeed()/8000));
    Speedometer->SetRelativeRotation(FRotator(0,0,-126+252*FMath::Abs(Drive->GetForwardSpeed())*0.036/320));
}
