#pragma once
#include "CoreMinimal.h"
#include "LowSpots.h"

// Unevenness of the ground, too fine for the collision meshes. The height spectrum follows ISO 8608:
// amplitudes grow with the root of the wavelength, and each class is twice as rough as the one before.
// The same place always has the same bumps, so left and right wheels feel different ones.
namespace RoadSurface
{
    // Roughness against a class B road, the usual good public road.
    constexpr float Runway = .45f, Circuit = .55f, Street = 1.f, Lane = 1.5f, Turf = 3.6f;

    inline float Hash(int32 X,int32 Y)
    {
        uint32 H = uint32(X)*374761393u+uint32(Y)*668265263u;
        H = (H^(H>>13))*1274126177u;
        return float((H^(H>>16))&0xffff)/32767.5f-1.f;
    }
    inline float Noise(double X,double Y)
    {
        const double Fx = FMath::FloorToDouble(X), Fy = FMath::FloorToDouble(Y);
        const int32 I = int32(Fx), J = int32(Fy);
        float U = float(X-Fx), V = float(Y-Fy);
        U = U*U*(3-2*U); V = V*V*(3-2*V);
        return FMath::Lerp(FMath::Lerp(Hash(I,J),Hash(I+1,J),U),FMath::Lerp(Hash(I,J+1),Hash(I+1,J+1),U),V);
    }
    // Metres above the mesh at a place given in metres.
    inline float Height(double X,double Y,float Rough)
    {
        if (Rough<=0) return 0;
        float Sum = 0;
        // A tyre rolls over anything much shorter than its own contact patch.
        for (float Wave = 16; Wave>.4f; Wave *= .5f)
            Sum += FMath::Sqrt(Wave)*Noise(X*2/Wave+Wave*37,Y*2/Wave-Wave*53);
        // Roads have worn hollows where water stands; those of the runway and the circuit are shallow.
        return Rough*.00115f*Sum-(Rough<Turf ? LowSpots::Dip(LowSpots::Low(X*100,Y*100))*FMath::Min(1.f,Rough*Rough) : 0.f);
    }
}
