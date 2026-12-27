#pragma once

#include "CoreMinimal.h"

class UProceduralMeshComponent;
class FVehicleArt;

// Landing gear of the 737. The nose leg swings forwards between two doors; the main legs swing inwards, each with a
// door of its own that closes the gap under the wing. The main wheels have no doors: they end up flush with the belly.
struct FGearRig
{
    void Build(const FVehicleArt& Art,USceneComponent* Parent);
    // 1 down and locked, 0 up with the nose doors shut.
    void Pose(double Down);
    void Parts(TArray<USceneComponent*>& Out) const;

    // Share of the way, from 0 up to 1 down.
    static double Leg(double Down) { return FMath::SmoothStep(.16,1.,Down); }
    static double Doors(double Down) { return FMath::SmoothStep(0.,.16,Down); }

private:
    TWeakObjectPtr<UProceduralMeshComponent> Nose, Main[2], NoseDoor[2], Stowed;
};
