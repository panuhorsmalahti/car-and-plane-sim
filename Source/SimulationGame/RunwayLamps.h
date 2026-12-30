#pragma once
#include "CoreMinimal.h"

struct FLamplight;

// The lamps of an airfield: each a small ball with a glow around it after dark, lighting the ground it stands on.
struct FRunwayLamps
{
    // Place takes the field's own centimetres into the world.
    FRunwayLamps(AActor* Region,USceneComponent* Root,FLamplight& Light,const FTransform& Place=FTransform::Identity);
    bool Ready() const { return Glow && Ball; }
    using FGroup = class UInstancedStaticMeshComponent*;
    // With an elevation they show white from above it and red from below.
    FGroup Make(FLinearColor Colour,float Elevation=0,bool Shines=false);
    void Put(FGroup Group,FVector P,double Size=42.);
    // Only the glow, seen from ahead of Way.
    void Beam(FVector P,FLinearColor Colour,FVector Way,float Size=26);
    void Papi(double X,double Y,double Step,double Z=24);
    FGroup Clear = nullptr, Amber = nullptr, Green = nullptr, Red = nullptr, Blue = nullptr;
private:
    AActor* Region;
    USceneComponent* Root;
    FLamplight& Light;
    FTransform Place;
    class UMaterialInterface* Glow;
    class UStaticMesh* Ball;
    TMap<FGroup,FLinearColor> Colours;
};

// A two figure runway number in white, read by whoever lands over it. In is the way they come, 1 or -1 along x.
void PaintNumber(int32 Number,double Threshold,double Centre,double In,double Z,TFunctionRef<void(double X,double Y,double Length,double Width)> Rect);
