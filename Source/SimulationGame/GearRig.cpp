#include "GearRig.h"
#include "AirframeHinges.h"
#include "Components/MeshComponent.h"
#include "VehicleArt.h"

void FGearRig::Build(const FVehicleArt& Art,USceneComponent* Parent)
{
    using namespace AirframeHinge;
    Nose = Art.Mount(TEXT("NoseGear"),Parent,NoseGear);
    Stowed = Art.Mount(TEXT("WheelsUp"),Parent);
    for (int32 I=0; I<2; ++I)
    {
        Main[I] = Art.Mount(I ? TEXT("MainGearR") : TEXT("MainGearL"),Parent,I ? MainGearR : MainGearL);
        NoseDoor[I] = Art.Mount(I ? TEXT("NoseDoorR") : TEXT("NoseDoorL"),Parent,I ? NoseDoorR : NoseDoorL);
    }
    Pose(1);
}

void FGearRig::Pose(double Down)
{
    const double Up = 1-Leg(Down), Open = Doors(Down);
    const bool Away = Up>.999;
    if (Nose.IsValid())
    {
        Nose->SetRelativeRotation(FRotator(88*Up,0,0));
        Nose->SetVisibility(!Away);
    }
    if (Stowed.IsValid()) Stowed->SetVisibility(Away);
    // The belly rises towards the nose, and the door hinges with it.
    const FVector& Hinge = AirframeHinge::NoseDoorAxis;
    for (int32 I=0; I<2; ++I)
    {
        const double S = I ? 1 : -1;
        if (Main[I].IsValid())
        {
            Main[I]->SetRelativeRotation(FQuat(FVector::ForwardVector,FMath::DegreesToRadians(-S*90*Up)));
        }
        if (NoseDoor[I].IsValid()) NoseDoor[I]->SetRelativeRotation(FQuat(Hinge,FMath::DegreesToRadians(S*86*Open)));
    }
}

void FGearRig::Parts(TArray<USceneComponent*>& Out) const
{
    for (const auto& Part : {Nose,Main[0],Main[1],NoseDoor[0],NoseDoor[1],Stowed}) if (Part.IsValid()) Out.Add(Part.Get());
}
