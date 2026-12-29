#pragma once
#include "CoreMinimal.h"

// Where the ground lies low, from the same picture the pavement is drawn with (T_Patches, copied to Content/Environment/Patches.bin
// by Tools/Art/ground_textures.py). Rain gathers there, and in winter that is where the ice is. Any thread may ask.
namespace LowSpots
{
    // 0 on the crests to 1 in the deepest hollows, half on level ground. Place in centimetres.
    float Low(double X,double Y);
    // How far over its edges a hollow is filled, 0 dry to 1 standing water. The runway is cambered and grooved, so little stays there.
    // tarmac() in Tools/Art/road_materials.py has the same numbers.
    inline float Water(float Low,float Fill,float Drained)
    {
        const float Edge = .72f-.16f*Fill+Drained;
        return FMath::SmoothStep(Edge,Edge+.04f,Low)*FMath::Min(1.f,Fill*4);
    }
    // Share of snow under a tyre: thin snow lies in the hollows first.
    inline float Snow(float Low,float Road,float Drained) { return FMath::SmoothStep(.0f,.30f,Road*1.45f+(Low-.5f)*1.3f-.40f-Drained*2); }
    constexpr float Runway = .07f, Circuit = .03f;
    // Metres that a hollow lies below the road around it.
    inline float Dip(float Low) { return .022f*FMath::SmoothStep(.54f,.72f,Low); }
}
