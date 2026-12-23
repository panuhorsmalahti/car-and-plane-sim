// Generated from Tools/Art/skyline_mirrors.py. Road-local centimeters.
#pragma once
#include "CoreMinimal.h"

struct FR34MirrorDefinition
{
    const TCHAR* Layer;
    FVector Origin;
    FRotator Rotation;
    double Width, Height, FieldScale;
    bool Convex;
};

inline const FR34MirrorDefinition R34Mirrors[] =
{
    {TEXT("MirrorCenter"),{36.0,0.0,119.5},{-0.5,-13.0,0},22.4,6.4,1.0,false},
    {TEXT("MirrorLeft"),{57.5,-91.5,95.0},{-4.5,-27.0,0},17.4,10.1,1.25,true},
    {TEXT("MirrorRight"),{57.5,91.5,95.0},{-6.0,15.0,0},17.4,10.1,1.25,true},
};
