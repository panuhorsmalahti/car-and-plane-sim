#pragma once
#include "CoreMinimal.h"

// Game tuning in litres, Celsius, bar and metres per second.
struct FRoadSystems
{
    float Fuel = 65, Coolant = 85, Brakes = 21, Pressure = 2.3f;
    float PreviousSpeed = 0, Wear = 0, Starter = 0;
    bool Running = true, Leak = false, Puncture = false, Seized = false;

    void Ignition()
    {
        if (Running || Starter>0) { Running = false; Starter = 0; }
        else if (!Seized && Fuel>0) Starter = 1.15f;
    }
    void Advance(float Dt,float Load,float Speed,float Brake,float Ambient,float Rain)
    {
        if (Starter>0)
        {
            Starter = FMath::Max(0.f,Starter-Dt);
            Running = Starter==0;
        }
        if (Running)
        {
            Fuel = FMath::Max(0.f,Fuel-Dt*(1.1f+Load*(12+Speed*.95f))/3600);
            if (Leak) Coolant += Dt*(.6f+Load*1.6f);
            else Coolant += (86+Load*12-Coolant)*FMath::Min(1.f,Dt*.035f);
            Seized = Coolant>=128;
            if (Seized || Fuel<=0) Running = false;
        }
        else Coolant += (Ambient-Coolant)*FMath::Min(1.f,Dt*.008f);

        // Only heat the discs for kinetic energy lost under pedal braking.
        const float Loss = FMath::Max(0.f,PreviousSpeed*PreviousSpeed-Speed*Speed);
        Brakes += Loss*.091f*Brake;
        Brakes += (Ambient-Brakes)*FMath::Min(1.f,Dt*(.009f+.00055f*Speed+.02f*Rain));
        PreviousSpeed = Speed;
        if (Puncture) Pressure = FMath::Max(.25f,Pressure-Dt*.18f);
        Wear = FMath::Min(1.f,Wear+Speed*Dt*(Puncture ? .0003f : .000002f));
    }
    // Approximate pressure regulator and hot-oil viscosity response, in bar.
    float OilPressure(float RPM) const
    {
        if (!Running) return 0.f;
        const float Viscosity = FMath::Clamp(1.f+(85.f-Coolant)*.012f,.45f,1.8f);
        return FMath::Clamp((.9f+RPM*.0008f)*Viscosity,0.f,7.8f);
    }
    float Power() const { return Running ? FMath::Clamp((129-Coolant)/23,.18f,1.f) : 0; }
    float BrakeFactor() const { return FMath::Clamp(1-(Brakes-360)/490,.31f,1.f); }
    float FrontRightGrip() const { return (.32f+.68f*Pressure/2.3f)*(1-.32f*Wear); }
    const TCHAR* Status() const
    {
        return Seized ? TEXT("ENGINE SEIZED") : Fuel<=0 ? TEXT("EMPTY") :
            Starter>0 ? TEXT("CRANKING") : !Running ? TEXT("OFF") :
            Power()<1 ? TEXT("OVERHEAT") : TEXT("RUNNING");
    }
};
