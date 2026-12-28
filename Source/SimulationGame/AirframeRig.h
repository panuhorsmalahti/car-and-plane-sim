#pragma once

#include "CoreMinimal.h"
#include "WingFlex.h"

class UMeshComponent;
class FVehicleArt;

// The 737's moving surfaces, each a part of its own: flaps that run out behind the wing as they drop, slats, spoilers,
// ailerons, elevators and the rudder; and the wings themselves, which bend. The hinges are written by Tools/Art/airliner.py.
struct FAirframeRig
{
    // Shares of full travel. Flaps 0 up to 1 for thirty and beyond; the controls from -1 to 1, nose up, right wing down and nose right positive.
    struct FPose
    {
        double Flaps = 0, Spoilers = 0, Pitch = 0, Roll = 0, Yaw = 0;
        bool OnGround = false;
    };
    void Build(const FVehicleArt& Art,USceneComponent* Parent);
    // Moves towards the pose at the speed of the real actuators; no time means at once.
    void Pose(const FPose& Wanted,double Seconds);
    // Bends the wings, and all the parts on them. No time puts them at rest.
    void Flex(const FWingFlex::FLoad& Load,double Seconds);
    const FWingFlex& Wings() const { return Bent; }
    // For pictures: a bend that stays until the next step.
    void Hold(double Left,double Right) { Bent.Bend[0] = Left; Bent.Bend[1] = Right; Show(); }
    void Parts(TArray<USceneComponent*>& Out) const;

private:
    enum EKind { FlapIn, FlapOut, Slat, Spoiler, GroundSpoiler, Aileron, Elevator, Rudder };
    struct FSurface
    {
        TWeakObjectPtr<UMeshComponent> Mesh;
        EKind Kind;
        double Side;
        FVector Hinge, Axis;
    };
    TArray<FSurface> Surfaces;
    TWeakObjectPtr<UMeshComponent> Wing;
    FWingFlex Bent, Shown;
    void Show();
    FPose Now;
};
