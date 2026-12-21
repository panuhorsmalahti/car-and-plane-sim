#include "SimFlight.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

int main(int argc, char** argv)
{
    std::unique_ptr<FlightModel,decltype(&FlightStop)> model(
        FlightStart(argc>1 ? argv[1] : "FlightData"),FlightStop);
    if (!model) return 1;
    FlightInput u;
    FlightState s;
    double peak = 0, fuel = 0;
    bool landed = false;
    for (int i=0; i<120*75; ++i)
    {
        const double t = i*FlightDelta;
        landed |= peak>10 && s.onGround;
        u.brake = t<2 || landed;
        u.throttle = t<32;
        u.reverse = landed && s.groundKnots>40;
        u.spoilers = landed;
        const double target = t<32 ? 12 : s.height<12 ? 4 : 1;
        u.pitch = s.knots>130 && !landed ? std::clamp((target-s.pitch)*0.12,-0.5,0.8) : 0;
        if (!FlightStep(model.get(),&u,&s)) return 2;
        if (!i) fuel = s.fuelKg;
        if (i==120*25 && (s.n1Left<90 || s.n1Right<90 || s.knots<130)) return 3;
        peak = std::max(peak,s.height);
    }
    std::printf("Peak %.1f m, stopped at %.1f m, lateral %.1f m, %.2f kt, fuel used %.1f kg\n",
        peak,s.north,s.east,s.groundKnots,fuel-s.fuelKg);
    return landed && s.onGround && s.groundKnots<1 && std::abs(s.east)<25 &&
        s.north<3200 && fuel>s.fuelKg ? 0 : 4;
}
