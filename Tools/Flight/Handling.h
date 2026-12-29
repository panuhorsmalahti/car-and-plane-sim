#pragma once
#include <algorithm>
#include <cmath>

// What a 737-800 pilot knows by heart: flap detents, speeds, and the attitude and thrust that hold them.
namespace Handling
{
    // Lever positions from the quadrant, as shares of its travel.
    inline constexpr int Detents = 9;
    inline constexpr int Degrees[Detents] = {0,1,2,5,10,15,25,30,40};
    inline int Detent(double flaps) { return std::clamp(int(std::lround(flaps*(Detents-1))),0,Detents-1); }
    inline int FlapDegrees(double flaps) { return Degrees[Detent(flaps)]; }
    inline double Lever(int degrees)
    {
        int i = 0;
        while (i+1<Detents && Degrees[i]<degrees) ++i;
        return i/double(Detents-1);
    }

    inline double Between(const double (&y)[6],double flaps)
    {
        static const double x[] = {0,.125,.375,.625,.875,1};
        int i = 0;
        while (i<4 && flaps>x[i+1]) ++i;
        return y[i]+(y[i+1]-y[i])*std::clamp((flaps-x[i])/(x[i+1]-x[i]),0.,1.);
    }
    // Stalling speed at one g, 54.4 t; it goes with the root of the weight.
    inline double Stall(double flaps,double massKg)
    {
        static const double kt[] = {150,133,121,115,109,106};
        return Between(kt,flaps)*std::sqrt(massKg/54431);
    }
    inline double Vref(double flaps,double massKg) { return 1.23*Stall(flaps,massKg); }
    // Speed at which each setting is flown before the next one goes out.
    inline double Manoeuvre(double flaps,double massKg)
    {
        const double extra = (massKg-54431)/1000*1.4;
        return flaps<.06 ? 200+extra : flaps<.3 ? 180+extra : flaps<.55 ? 160+extra : flaps<.8 ? 147+extra : Vref(flaps,massKg)+5;
    }

    inline double LiftNeeded(double knots,double massKg)
    {
        const double v = std::max(knots,90.)*.514444;
        return massKg*9.81/(.5*1.225*v*v*124.6);
    }
    // Nose attitude in level flight, degrees.
    inline double Attitude(double knots,double flaps,double massKg)
    {
        static const double zero[] = {.20,.28,.48,.70,.95,1.08};
        return std::clamp((LiftNeeded(knots,massKg)+.03-Between(zero,flaps))/4.75*57.2958,-6.,14.);
    }
    // Throttle that holds the speed on a path climbing at this rate in m/s.
    inline double Throttle(double knots,double flaps,double gear,double massKg,double climb)
    {
        static const double drag[] = {0,.005,.012,.028,.052,.070};
        const double cl = LiftNeeded(knots,massKg), v = std::max(knots,90.)*.514444;
        const double cd = .020+.040*cl*cl+.018*gear+Between(drag,flaps);
        const double thrust = massKg*9.81*(cd/cl+climb/v);
        const double share = thrust/(2*26000*4.44822*.93);
        return std::clamp(std::sqrt(std::max(0.,(share-.045)/.955)),0.,1.);
    }
}
