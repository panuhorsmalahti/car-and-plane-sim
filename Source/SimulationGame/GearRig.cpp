#include "GearRig.h"
#include "ProceduralMeshComponent.h"
#include "VehicleArt.h"

void FGearRig::Build(const FVehicleArt& Art,USceneComponent* Parent)
{
    // The hinges in Tools/Art/airliner.py.
    Nose = Art.Mount(TEXT("NoseGear"),Parent,{1340,0,-45});
    Stowed = Art.Mount(TEXT("WheelsUp"),Parent);
    for (int32 I=0; I<2; ++I)
    {
        const double S = I ? 1 : -1;
        Main[I] = Art.Mount(I ? TEXT("MainGearR") : TEXT("MainGearL"),Parent,{-240,S*287,-40});
        NoseDoor[I] = Art.Mount(I ? TEXT("NoseDoorR") : TEXT("NoseDoorL"),Parent,{1322,S*30,-108.545});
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
    static const FVector Hinge = FVector(312,0,23.791).GetSafeNormal();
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
