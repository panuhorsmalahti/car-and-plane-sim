#pragma once
#include "CoreMinimal.h"

class APlayerController;
class UCameraComponent;

// What motion does to the head or the camera, and to the hands on a controller. Shared by the car and the 737.
// All of it can be turned down in Settings > Controls.
struct FCameraFeel
{
    struct FMotion
    {
        FVector Velocity = FVector::ZeroVector;   // m/s in the axes of the vehicle
        double TurnRate = 0;                      // degrees a second, right positive
        float Rough = 0;                          // steady shaking of the ground, 0 to 1
        float Slide = 0;                          // tyres past their grip, 0 to 1
        bool Inside = false, Behind = false;      // in a seat, or on the arm behind
    };
    // A knock from outside: a kerb, a crash, a touchdown. 1 is violent.
    void Knock(float Strength) { Shake = FMath::Min(1.2f,FMath::Max(Shake,Strength)+Strength*.25f); Thump = FMath::Max(Thump,Strength); }
    // A short click in the hands only, for a gear going in.
    void Click(float Strength) { Tap = FMath::Max(Tap,Strength); }
    void Reset();
    void Advance(const FMotion& Motion,float Dt);
    // Send it to the controller; quiet when the game is paused or nobody drives.
    void Rumble(APlayerController* PC,bool On);

    FVector Offset = FVector::ZeroVector;         // cm, for the camera
    FRotator Turn = FRotator::ZeroRotator;
    float Widen = 0;                              // degrees of view
    float Low = 0, High = 0;                      // the heavy and the light motor, 0 to 1

private:
    FVector Last = FVector::ZeroVector, Pull = FVector::ZeroVector, Lean = FVector::ZeroVector, Sway = FVector::ZeroVector;
    double Into = 0, Clock = 0;
    float Shake = 0, Thump = 0, Tap = 0;
    bool Fresh = true;
    uint64 Motors[2] = {};
};
