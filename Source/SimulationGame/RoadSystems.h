#pragma once
#include "CoreMinimal.h"

// Game tuning in litres, Celsius, bar and metres per second.
struct FRoadSystems
{
    float Fuel = 65, Coolant = 85, Pressure = 2.3f;
    float Starter = 0;
    float Oil = 82;                                    // sump oil, Celsius
    float Boost = -480;                                // manifold gauge pressure, mmHg
    float Injector = 0, Exhaust = 21, Intake = 21;     // duty %, Celsius, Celsius
    // Crash damage: how fast coolant escapes (1 is the open hose of Leak), the intercooler and the engine itself.
    float Holed = 0, Cooler = 0, Broken = 0;
    float Clutch = 90, Burnt = 0;                      // plate temperature, Celsius, and share of its lining gone
    bool Running = true, Leak = false, Puncture = false, Seized = false;

    void Ignition()
    {
        if (Running || Starter>0) { Running = false; Starter = 0; }
        else if (!Seized && Fuel>0) Starter = 1.15f;
    }
    void Advance(float Dt,float Load,float Speed,float Ambient,float RPM=900)
    {
        const float Revs = FMath::Clamp(RPM/8000.f,0.f,1.f);
        // Oil lags the water by minutes. Revs and load heat it through friction and
        // piston jets; the water-cooled exchanger and airflow past the sump pull it back.
        const float OilTarget = Running ? Coolant-1.f+24.f*Revs*Revs+32.f*Load*Revs-.14f*FMath::Min(Speed,60.f) : Ambient;
        const float OilRate = Running ? .006f+.012f*Revs : .004f;
        Oil += (OilTarget-Oil)*(1.f-FMath::Exp(-OilRate*Dt));
        // Twin turbos need exhaust flow before they make boost.
        const float Spool = FMath::Clamp((RPM-2000.f)/2200.f,0.f,1.f);
        const float BoostTarget = !Running ? 0.f : FMath::Lerp(-485.f+250.f*Revs,660.f*Spool*(1.f-.8f*Cooler),Load);
        Boost += (BoostTarget-Boost)*(1.f-FMath::Exp(-5.f*Dt));
        Injector = Running ? FMath::Clamp(1.5f+3.f*Revs+Load*Revs*82.f,0.f,100.f) : 0.f;
        const float ExhaustTarget = Running ? 330.f+180.f*Revs+400.f*Load*Revs : Ambient;
        Exhaust += (ExhaustTarget-Exhaust)*(1.f-FMath::Exp(-(Running ? .35f : .02f)*Dt));
        const float IntakeTarget = Ambient+(Running ? FMath::Max(0.f,Boost)*(.04f+.05f*Cooler)+10.f/(1.f+Speed*.2f) : 0.f);
        Intake += (IntakeTarget-Intake)*(1.f-FMath::Exp(-.12f*Dt));
        if (Starter>0)
        {
            Starter = FMath::Max(0.f,Starter-Dt);
            Running = Starter==0;
        }
        if (Running)
        {
            Fuel = FMath::Max(0.f,Fuel-Dt*(1.1f+Load*(12+Speed*.95f))/3600);
            const float Escape = Leak ? 1.f : Holed;
            if (Escape>0) Coolant += Dt*Escape*(.6f+Load*1.6f);
            else Coolant += (86+Load*12-Coolant)*FMath::Min(1.f,Dt*.035f);
            Seized = Coolant>=128 || Broken>=.95f;
            if (Seized || Fuel<=0) Running = false;
        }
        else Coolant += (Ambient-Coolant)*FMath::Min(1.f,Dt*.008f);

        if (Puncture) Pressure = FMath::Max(.25f,Pressure-Dt*.18f);
    }
    // The plate slips while the engine turns faster than the gearbox: pulling away, holding the car
    // on the brakes against the throttle, or letting the pedal up on the wrong revs. Slip is heat.
    // Joules arriving all at once come in as Jolt.
    void SlipClutch(float Dt,float Torque,float SlipRadians,float Jolt)
    {
        constexpr float Capacity = 3000;   // J per degree of plate and flywheel face
        Clutch += (FMath::Abs(Torque*SlipRadians)*Dt+Jolt)/Capacity;
        Clutch += (90-Clutch)*(1-FMath::Exp(-Dt/45));
        Clutch = FMath::Min(Clutch,700.f);
        if (Clutch>330) Burnt = FMath::Min(1.f,Burnt+Dt*(Clutch-330)*.00035f);
    }
    // Share of the engine's torque that gets through. A hot plate fades, a burnt one stays weak.
    float ClutchGrip() const { return FMath::Clamp(1.f-(Clutch-260)/320,.35f,1.f)*(1.f-.8f*Burnt); }
    // Approximate pressure regulator and hot-oil viscosity response, in bar.
    float OilPressure(float RPM) const
    {
        if (!Running) return 0.f;
        const float Viscosity = FMath::Clamp(1.f+(90.f-Oil)*.010f,.45f,1.8f);
        return FMath::Clamp((.9f+RPM*.0008f)*Viscosity,0.f,7.8f);
    }
    // Overheated water or oil both make the engine computer pull torque.
    float Power() const { return Running ? FMath::Min(FMath::Clamp((129-Coolant)/23,.18f,1.f),
        FMath::Clamp((160-Oil)/25,.3f,1.f))*(1.f-.65f*Broken)*(1.f-.32f*Cooler) : 0; }
    const TCHAR* Status() const
    {
        return Seized ? TEXT("ENGINE SEIZED") : Fuel<=0 ? TEXT("EMPTY") :
            Starter>0 ? TEXT("CRANKING") : !Running ? TEXT("OFF") :
            Coolant>106 || Oil>135 ? TEXT("OVERHEAT") : Power()<1 ? TEXT("DAMAGED") : TEXT("RUNNING");
    }
};
