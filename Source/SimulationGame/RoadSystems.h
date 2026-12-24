#pragma once
#include "CoreMinimal.h"

// Game tuning in litres, Celsius, bar and metres per second.
struct FRoadSystems
{
    float Fuel = 65, Coolant = 85, Brakes = 21, Pressure = 2.3f;
    float PreviousSpeed = 0, Wear = 0, Starter = 0;
    float Oil = 82;                                    // sump oil, Celsius
    float Boost = -480;                                // manifold gauge pressure, mmHg
    float Injector = 0, Exhaust = 21, Intake = 21;     // duty %, Celsius, Celsius
    bool Running = true, Leak = false, Puncture = false, Seized = false;

    void Ignition()
    {
        if (Running || Starter>0) { Running = false; Starter = 0; }
        else if (!Seized && Fuel>0) Starter = 1.15f;
    }
    void Advance(float Dt,float Load,float Speed,float Brake,float Ambient,float Rain,float RPM=900)
    {
        const float Revs = FMath::Clamp(RPM/8000.f,0.f,1.f);
        // Oil lags the water by minutes. Revs and load heat it through friction and
        // piston jets; the water-cooled exchanger and airflow past the sump pull it back.
        const float OilTarget = Running ? Coolant-1.f+24.f*Revs*Revs+32.f*Load*Revs-.14f*FMath::Min(Speed,60.f) : Ambient;
        const float OilRate = Running ? .006f+.012f*Revs : .004f;
        Oil += (OilTarget-Oil)*(1.f-FMath::Exp(-OilRate*Dt));
        // Twin turbos need exhaust flow before they make boost.
        const float Spool = FMath::Clamp((RPM-2000.f)/2200.f,0.f,1.f);
        const float BoostTarget = !Running ? 0.f : FMath::Lerp(-485.f+250.f*Revs,660.f*Spool,Load);
        Boost += (BoostTarget-Boost)*(1.f-FMath::Exp(-5.f*Dt));
        Injector = Running ? FMath::Clamp(1.5f+3.f*Revs+Load*Revs*82.f,0.f,100.f) : 0.f;
        const float ExhaustTarget = Running ? 330.f+180.f*Revs+400.f*Load*Revs : Ambient;
        Exhaust += (ExhaustTarget-Exhaust)*(1.f-FMath::Exp(-(Running ? .35f : .02f)*Dt));
        const float IntakeTarget = Ambient+(Running ? FMath::Max(0.f,Boost)*.04f+10.f/(1.f+Speed*.2f) : 0.f);
        Intake += (IntakeTarget-Intake)*(1.f-FMath::Exp(-.12f*Dt));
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
        const float Viscosity = FMath::Clamp(1.f+(90.f-Oil)*.010f,.45f,1.8f);
        return FMath::Clamp((.9f+RPM*.0008f)*Viscosity,0.f,7.8f);
    }
    // Overheated water or oil both make the engine computer pull torque.
    float Power() const { return Running ? FMath::Min(FMath::Clamp((129-Coolant)/23,.18f,1.f),
        FMath::Clamp((160-Oil)/25,.3f,1.f)) : 0; }
    float BrakeFactor() const { return FMath::Clamp(1-(Brakes-360)/490,.31f,1.f); }
    float FrontRightGrip() const { return (.32f+.68f*Pressure/2.3f)*(1-.32f*Wear); }
    const TCHAR* Status() const
    {
        return Seized ? TEXT("ENGINE SEIZED") : Fuel<=0 ? TEXT("EMPTY") :
            Starter>0 ? TEXT("CRANKING") : !Running ? TEXT("OFF") :
            Power()<1 ? TEXT("OVERHEAT") : TEXT("RUNNING");
    }
};
