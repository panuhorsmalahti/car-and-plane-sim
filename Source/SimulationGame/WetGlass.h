#pragma once
#include "CoreMinimal.h"

class UMaterialInstanceDynamic;
class UProceduralMeshComponent;

// One windscreen wiper: a stroke there and back, and a pause.
struct FWiper
{
    double Into = 1000, Beat = 1.35, Gap = 1000;   // seconds since the stroke began, its length, time between the last two
    bool Used = false;
    // Speed 0 finishes the stroke and parks, 1 wipes now and then, 2 slowly, 3 fast.
    void Step(int32 Speed,double Dt,double Pause=3.5);
    double Sweep() const { return Into<Beat ? .5-.5*FMath::Cos(UE_DOUBLE_TWO_PI*Into/Beat) : 0; }
};

// Rain on the windows of a vehicle (Tools/Art/wet_vehicles.py): moves the running drops and tells the glass where it was
// wiped. Glass is measured across the car and up the slope of the screen from its foot, in cm.
class FWetGlass
{
public:
    // Up is the slope of the screen in the X-Z plane from a point Foot at its base; nothing behind From is windscreen.
    void Fit(const TArray<TPair<FName,UMaterialInstanceDynamic*>>& Finishes,const TArray<FName>& Panes,FVector2D Foot,FVector2D Up,float From);
    // Pivot, inner and outer reach of each blade, which way it lies when parked (1 towards +Y), the angle it lies at and its sweep.
    void SetWipers(const FVector4f (&Reach)[2],const float (&Lie)[2],float Rest,float Sweep);
    // Damp on the inside of the left and right half of the windscreen, 0 to 1.
    void SetFog(float Left,float Right);
    // Speed of the air past the glass in m/s.
    void Update(const FWiper (&Wipers)[2],float Air,float Rain,float Dt);
private:
    TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> Looks;
    double Front = 0, Side = 0;
    float Lean = 0;
    bool Upwards = false;
};

// The Skyline's two wipers, shaped to the curve of the windscreen as they move.
class FSkylineWipers
{
public:
    enum ELever { Automatic, Off, Slow, Fast };
    void Build(USceneComponent* Chassis,FVector Road,const TArray<TPair<FName,UMaterialInstanceDynamic*>>& Finishes);
    void Update(int32 Lever,bool Power,float Air,float Rain,float Wet,float Dt);
    FWiper Blades[2];
private:
    void Shape(int32 Index);
    FWetGlass Glass;
    TWeakObjectPtr<UProceduralMeshComponent> Mesh[2];
    double Shown[2] = {-1,-1};
};
