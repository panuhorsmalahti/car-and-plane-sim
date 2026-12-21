#include "Circuit.h"
#include "SummerWind.h"
#include <memory>
#include <cstdio>

int main(int argc,char** argv)
{
    std::unique_ptr<FlightModel,decltype(&FlightStop)> model(
        FlightStart(argc>1 ? argv[1] : "FlightData"),FlightStop);
    Circuit guide;
    FlightState s;
    FlightInput u;
    if (!FlightStep(model.get(),&u,&s)) return 1;
    guide.Begin(argc>2);
    for (int i=0; i<120*1000; ++i)
    {
        auto prev = guide.leg;
        if (guide.fromStand) s.east -= 160;
        guide.Update(s,u);
        if (argc>3)
        {
            // Saturated runway, gusting headwind and crosswind at 8x circuit speed.
            const double t = std::floor(i*FlightDelta*10/8)*.1;
            const auto wind = SummerWind::Sample(t,s.height,1);
            u.wetness = 1;
            u.temperatureC = 17;
            u.seaLevelHpa = 1006;
            u.humidityPct = 94;
            u.northWindMps = wind.north;
            u.eastWindMps = wind.east;
            u.downWindMps = -wind.up;
        }
        if ((guide.leg==Circuit::Roll || guide.leg==Circuit::Landing) && std::abs(s.east)>20)
            return 8;
        if (prev!=guide.leg || i%2400==0 || (guide.leg==Circuit::Final && i%600==0))
            std::printf("%3.1f L%d x%.0f y%.1f h%.1f v%.0f hdg%.1f bank%.1f pitch%.1f vs%.1f\n",
                i*FlightDelta,guide.leg,s.north,s.east,s.height,s.knots,s.heading,s.bank,s.pitch,s.climbFpm*0.00508);
        if (prev!=guide.leg && guide.leg==Circuit::Landing &&
            (s.north<0 || s.north>1200 || std::abs(s.east)>20 || s.gear<0.99 || s.climbFpm<-600)) return 4;
        if (guide.leg==Circuit::Complete)
        {
            if (!s.onGround || s.groundKnots>=0.5) return 5;
            if (guide.fromStand) return std::hypot(s.north,s.east+160)<3 ? 0 : 6;
            return s.north<3200 && std::abs(s.east)<25 ? 0 : 7;
        }
        if (!FlightStep(model.get(),&u,&s) || s.height<2) return 2;
    }
    return 3;
}
