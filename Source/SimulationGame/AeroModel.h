#pragma once
#include "CoreMinimal.h"

// Road car aerodynamics for the BNR34, in SI units and the body frame (x forward, y right).
// Coefficients are estimates for a road-going V-spec, not wind tunnel data.
namespace Aero
{
    constexpr float FrontalArea = 2.04f;     // m2
    constexpr float BaseDrag = .34f;
    constexpr float SideArea = 3.5f;         // side force slope times area, m2
    constexpr float FrontLift = .07f;        // downforce coefficient at the front axle
    constexpr float SideForceAhead = .30f;   // m ahead of the centre of mass
    constexpr int32 WingLevels = 4;

    // Each step of rear wing angle buys downforce with drag.
    inline float RearLift(int32 Wing) { return .08f+.06f*FMath::Clamp(Wing,0,WingLevels-1); }
    inline float DragCoefficient(int32 Wing)
    {
        static const float Induced[WingLevels] = {0.f,.008f,.020f,.035f};
        return BaseDrag+Induced[FMath::Clamp(Wing,0,WingLevels-1)];
    }

    // Moist air is a little lighter than dry air at the same pressure.
    inline float Density(float TempC,float PressureHpa,float HumidityPct)
    {
        const float Vapour = 6.112f*FMath::Exp(17.62f*TempC/(243.12f+TempC))*FMath::Clamp(HumidityPct,0.f,100.f)/100.f;
        return (PressureHpa-.378f*Vapour)*100.f/(287.05f*(TempC+273.15f));
    }

    struct FForces
    {
        float X = 0, Y = 0;                 // drag and side force on the body, N
        float FrontDown = 0, RearDown = 0;  // N
        float AirSpeed = 0;                 // m/s
    };

    // AirX and AirY are the velocity of the air relative to the car, so driving
    // forwards in still air gives a negative AirX. FrontTravel is jounce in metres.
    // Wake runs from 0 in clean air to 1 right behind another car.
    inline FForces Forces(float AirX,float AirY,float Rho,int32 Wing,float FrontTravel,float Wake)
    {
        FForces Out;
        Out.AirSpeed = FMath::Sqrt(AirX*AirX+AirY*AirY);
        if (Out.AirSpeed<.1f) return Out;
        const float Yaw = AirY/Out.AirSpeed;
        const float Half = .5f*Rho;
        // A car shows more of itself to a flow that arrives at an angle.
        Out.X = Half*DragCoefficient(Wing)*FrontalArea*(1.f+1.2f*Yaw*Yaw)*Out.AirSpeed*AirX*(1.f-.35f*Wake);
        Out.Y = Half*SideArea*Out.AirSpeed*AirY*(1.f-.2f*Wake);
        // The splitter and wing only work on air arriving from ahead.
        const float Head = Half*FMath::Square(FMath::Min(AirX,0.f))*FrontalArea;
        // A nose closer to the road speeds up the air beneath it.
        const float Ground = FMath::Clamp(1.f+4.f*FrontTravel,.8f,1.25f);
        Out.FrontDown = Head*FrontLift*Ground*(1.f-.30f*Wake);
        Out.RearDown = Head*RearLift(Wing)*(1.f-.20f*Wake);
        return Out;
    }
}
