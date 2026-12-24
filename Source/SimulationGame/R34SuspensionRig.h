#pragma once
#include "CoreMinimal.h"

class FVehicleArt;

// Visible multilink hardware, posed from the simulated hub positions every frame.
class FR34SuspensionRig
{
public:
    void Build(const FVehicleArt& Art,USceneComponent* Chassis,const FVector (&Hubs)[4]);
    // Upright is the hub transform relative to the chassis.
    void Pose(int32 Wheel,const FTransform& Upright,float Travel,float Spin);

private:
    struct FPart
    {
        TWeakObjectPtr<USceneComponent> Mesh;
        float Length = 1;
    };
    struct FCorner
    {
        TArray<FPart> Links;
        FPart Damper, Rod, Coil, Arb, Drop, Shaft;
        FVector Hub = FVector::ZeroVector;
    };
    FCorner Corners[4];
};
