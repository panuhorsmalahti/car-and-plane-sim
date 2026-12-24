#pragma once

#include "CoreMinimal.h"

// One corner of the BNR34 V-spec's vented Brembo discs in SI units: pad friction
// against temperature, a disc with a fast friction surface over a slow core,
// convective and radiative cooling, caliper fluid that can boil, pad wear and water
// on the disc. Masses and coefficients are estimates for a road-sport brake.
namespace Brake
{
    constexpr float NominalMu = .41f;              // at which MaxBrakeTorque is rated
    constexpr float NewPad = 11.f;                 // mm
    constexpr float BoilingPoint = 230.f;          // C, part-used DOT 4

    struct FState
    {
        float Surface = 20, Core = 20, Fluid = 20; // C
        float Pad = NewPad;
        float Vapour = 0;                          // share of pedal travel lost to bubbles, 0..1
        float Wet = 0;                             // water film on the disc, 0..1
        float Pressure = 0;                        // line pressure as a share of the demand, lagged
    };

    // Sport road pad: a little weak cold, strongest hot, then fading as the resin gasses.
    inline float PadFriction(float T)
    {
        if (T<150) return FMath::Lerp(.37f,.42f,FMath::Clamp((T-20)/130,0.f,1.f));
        if (T<420) return .42f;
        if (T<650) return FMath::Lerp(.42f,.24f,(T-420)/230);
        return FMath::Lerp(.24f,.17f,FMath::Clamp((T-650)/200,0.f,1.f));
    }

    // Share of the cold-rated torque now produced for the same pedal effort.
    inline float Effectiveness(const FState& S)
    {
        const float Pads = S.Pad>.5f ? 1.f : .55f;            // down to the backing plate
        return PadFriction(S.Surface)/NominalMu*(1.f-.85f*S.Vapour)*(1.f-.35f*S.Wet)*Pads;
    }

    // Torque opposing the wheel. Demand is the cold-rated torque for the pedal position.
    inline float Torque(FState& S,float Demand,float Dt)
    {
        // Lines and pad take-up lag the foot by a few hundredths of a second.
        S.Pressure += (Demand-S.Pressure)*FMath::Min(1.f,Dt/.045f);
        return FMath::Max(0.f,S.Pressure)*Effectiveness(S);
    }

    // Work is the power turned into heat at this disc, in watts. Speed is road speed.
    inline void Heat(FState& S,bool Front,float Work,float Speed,float Air,float Water,float Dt)
    {
        const float SurfaceMass = Front ? 700.f : 520.f;       // J/K
        const float CoreMass = Front ? 3200.f : 2300.f;
        const float Area = Front ? .15f : .12f;                // m2 exposed to air
        const float Inward = 450.f*(S.Surface-S.Core);
        const float Convection = Area*(18.f+9.f*FMath::Pow(Speed,.8f));
        const auto Radiated = [Area,Air](float T)
        {
            return .55f*5.67e-8f*Area*(FMath::Pow(T+273.15f,4.f)-FMath::Pow(Air+273.15f,4.f));
        };
        const float Spray = 1.f+1.5f*Water;
        S.Surface += (.95f*Work-Inward-.45f*Convection*Spray*(S.Surface-Air)-.5f*Radiated(S.Surface))*Dt/SurfaceMass;
        const float ToFluid = 3.5f*(S.Core-S.Fluid);
        S.Core += (Inward-.55f*Convection*Spray*(S.Core-Air)-.5f*Radiated(S.Core)-ToFluid)*Dt/CoreMass;
        S.Fluid += (ToFluid-(2.f+.25f*Speed)*(S.Fluid-Air))*Dt/800.f;
        // Bubbles form quickly and take a while to condense.
        if (S.Fluid>BoilingPoint) S.Vapour = FMath::Min(1.f,S.Vapour+Dt*(S.Fluid-BoilingPoint)*.004f);
        else S.Vapour = FMath::Max(0.f,S.Vapour-Dt*(BoilingPoint-S.Fluid)*.0006f);
        const float Hot = 1.f+FMath::Max(0.f,S.Surface-350.f)/100.f;
        S.Pad = FMath::Max(0.f,S.Pad-Work*Dt*Hot/4.e7f);
        // Spray wets the disc; the pads wipe it off and heat boils it away.
        S.Wet += Dt*(Water*FMath::Min(Speed/20.f,1.f)*.25f-(Work>500 ? 1.2f : 0.f)-FMath::Max(0.f,S.Surface-90.f)*.02f-.02f);
        S.Wet = FMath::Clamp(S.Wet,0.f,1.f);
    }

    inline void Reset(FState& S,float Air)
    {
        S = FState();
        S.Surface = S.Core = S.Fluid = Air;
    }
}
