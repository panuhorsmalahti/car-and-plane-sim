#include "SimFlight.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

int Run(const char* root, double wetness, double& stop)
{
    std::unique_ptr<FlightModel,decltype(&FlightStop)> model(
        FlightStart(root),FlightStop);
    if (!model) return 1;
    FlightInput u;
    FlightState s;
    u.wetness = wetness;
    double peak = 0, fuel = 0;
    bool landed = false;
    for (int i=0; i<120*75; ++i)
    {
        const double t = i*FlightDelta;
        landed |= peak>10 && s.onGround;
        u.brake = t<2 || landed;
        u.throttle = t<34.5;
        u.reverse = landed && s.groundKnots>40;
        u.spoilers = landed;
        const double target = t<34.5 ? 12 : s.height<12 ? 4 : 1;
        u.flaps = .375;
        u.pitch = s.knots>130 && !landed ? std::clamp((target-s.pitch)*0.12,-0.5,0.8) : 0;
        if (!FlightStep(model.get(),&u,&s)) return 2;
        if (!i) fuel = s.fuelKg;
        if (i==120*25 && (s.trueKnots<100 || s.track<0 || s.track>=360 ||
            !std::isfinite(s.totalAirC) || s.exhaustC[0]<100 || s.oilPsi[1]<=0 ||
            !std::isfinite(s.oilC[0]) || s.flowKgHour[1]<=0)) return 5;
        if (i==120*25) std::printf("After 25 s: %.0f kt, N1 %.0f\n",s.knots,s.n1Left);
        if (i==120*25 && (s.n1Left<90 || s.n1Right<90 || s.knots<118)) return 3;
        peak = std::max(peak,s.height);
    }
    stop = s.north;
    std::printf("Peak %.1f m, stopped at %.1f m, lateral %.1f m, %.2f kt, fuel used %.1f kg\n",
        peak,s.north,s.east,s.groundKnots,fuel-s.fuelKg);
    return landed && s.onGround && s.groundKnots<1 && std::abs(s.east)<25 &&
        s.north<3200 && fuel>s.fuelKg ? 0 : 4;
}

static bool CheckEngines(const char* root)
{
    std::unique_ptr<FlightModel,decltype(&FlightStop)> model(FlightStart(root,1),FlightStop);
    FlightInput u;
    FlightState s;
    auto run = [&](int seconds)
    {
        for (int i=0;i<120*seconds;++i)
            if (!FlightStep(model.get(),&u,&s)) return false;
        std::printf("Running %d/%d N2 %.1f/%.1f thrust %.0f/%.0f fuel %.2f\n",
            s.running[0],s.running[1],s.n2[0],s.n2[1],s.thrustLbs[0],s.thrustLbs[1],s.fuelKg);
        return true;
    };
    u.engineOn[0] = u.engineOn[1] = 0;
    if (!run(3) || s.running[0] || s.running[1] || s.n2[0]>1 || s.n2[1]>1) return false;
    const double fuel = s.fuelKg;
    u.engineOn[0] = 1;
    if (!run(55) || !s.running[0] || s.running[1] || s.thrustLbs[0]<100 || s.thrustLbs[1]>1) return false;
    u.engineOn[1] = 1;
    if (!run(55) || !s.running[0] || !s.running[1] || s.fuelKg>=fuel) return false;
    u.engineOn[0] = 0;
    if (!run(15) || s.running[0] || !s.running[1] || s.thrustLbs[0]>1 || s.thrustLbs[1]<100) return false;
    u.engineOn[0] = 1;
    return run(55) && s.running[0] && s.running[1];
}

int main(int argc, char** argv)
{
    const char* root = argc>1 ? argv[1] : "FlightData";
    if (!CheckEngines(root)) return 10;
    double dry, wet;
    if (int result = Run(root,0,dry)) return result;
    if (int result = Run(root,1,wet)) return result;
    if (wet < dry+10) return 5;
    std::unique_ptr<FlightModel,decltype(&FlightStop)> model(FlightStart(root),FlightStop);
    FlightInput u;
    FlightState s;
    u.northWindMps = -10;
    for (int i=0; i<120; ++i)
        if (!FlightStep(model.get(),&u,&s)) return 6;
    if (!(s.knots>16 && s.knots<23 && s.groundKnots<1)) return 7;
    const double standard = s.densityKgM3;
    u.temperatureC = 24;
    u.humidityPct = 80;
    u.seaLevelHpa = 1000;
    for (int i=0; i<120; ++i)
        if (!FlightStep(model.get(),&u,&s)) return 8;
    std::printf("Air density %.3f standard, %.3f warm and humid kg/m3\n",standard,s.densityKgM3);
    return standard>1.21 && standard<1.24 && s.densityKgM3>1.14 && s.densityKgM3<1.18 ? 0 : 9;
}
