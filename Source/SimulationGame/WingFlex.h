#pragma once

#include "CoreMinimal.h"

// The 737's wings bend. Each is a sprung mass on the end of a beam: lift pulls it up, its own weight and that of the
// fuel pull it down, and it rings when the wheels hit the runway. M_Airframe (Tools/Art/wet_vehicles.py) draws the curve.
struct FWingFlex
{
    static constexpr double Root = 190, Tip = 1716;
    double Bend[2] = {};      // left and right, cm at the tip, from how the wing hangs on the ground

    // How much of the bend at the tip a point has this far from the middle of the aircraft.
    static double Share(double Y)
    {
        const double U = FMath::Max(0.,(FMath::Abs(Y)-Root)/(Tip-Root));
        return U*U*(3-U)/2;
    }
    double At(double Y) const { return Bend[Y>0]*Share(Y); }

    struct FLoad
    {
        double Lift = 0;      // over the weight of the aircraft
        double Load = 1;      // what an accelerometer on the floor shows, in g
        double Roll = 0;      // aileron, right wing down positive
        double Knots = 0;
        double Rough = 0;     // bumps in the air or the runway, 0 to 1
    };
    void Step(const FLoad& In,double Seconds)
    {
        // A metre up in level flight. Beyond one g the mass of the wing holds part of that back.
        const double Air = FMath::Clamp(FMath::Square(In.Knots/250),0.,1.6), Even = 105*FMath::Clamp(In.Lift,-.8,3.)-25*(FMath::Clamp(In.Load,-1.,3.5)-1);
        const double Spring = FMath::Square(2*UE_DOUBLE_PI*1.9), Damp = 2*(.05+.10*Air)*2*UE_DOUBLE_PI*1.9;
        for (double Left = FMath::Min(Seconds,.25); Left>1e-6; Left -= 1/120.)
        {
            const double Dt = FMath::Min(Left,1/120.);
            Clock += Dt;
            for (int32 Side=0; Side<2; ++Side)
            {
                const double Gust = FMath::PerlinNoise1D(Clock*1.7+Side*41)+.7*FMath::PerlinNoise1D(Clock*4.3+Side*83);
                const double Want = Even+(Side ? -9 : 9)*In.Roll*Air+22*In.Rough*Gust;
                Rate[Side] += (Spring*(Want-Bend[Side])-Damp*Rate[Side])*Dt;
                Bend[Side] = FMath::Clamp(Bend[Side]+Rate[Side]*Dt,-70.,260.);
            }
        }
    }
    void Rest() { *this = {}; }

private:
    double Rate[2] = {}, Clock = 0;
};
