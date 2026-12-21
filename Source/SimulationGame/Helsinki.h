#pragma once
#include "CoreMinimal.h"

namespace Helsinki
{
    constexpr double Runway = 640000;
    constexpr double Stand = Runway-16000;
    constexpr double RoadStart = 32000;
    constexpr double Bend = 610000;
    constexpr double Parking = Bend+10000;
    constexpr double Crosswalk = -3000;
    constexpr double West = -34000;
    // The garage, car and default spawn sit about 1 km south-west of Hangar 01.
    // The old course layout is translated by this offset next to the airport.
    constexpr double HomeX = -95000.0;
    constexpr double HomeY = 590000.0;
    inline double RoadX(double Y)
    {
        const double T = FMath::Clamp((Y-RoadStart)/(Bend-RoadStart),0.,1.);
        const double S = FMath::Sin(T*UE_DOUBLE_PI);
        return West*(0.5-0.5*FMath::Cos(T*UE_DOUBLE_PI))
            + S*S*(13700*FMath::Sin(4*UE_DOUBLE_PI*T)+4700*FMath::Sin(8*UE_DOUBLE_PI*T));
    }
    inline FVector Taxi(double X,double Y) { return {100*X,Runway+100*Y,0}; }
}
