#include "SimFlight.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

// Flies the 737 by numbers and compares it with published figures for the 737-800:
// Eurocontrol's aircraft performance database, Elsevier's civil jet data tables and Vref cards.
namespace
{
constexpr double Empty = 91400*.45359237, Knot = .514444;
int Bad = 0;

void Say(const char* what, double value, double low, double high, const char* unit, const char* real)
{
    const bool ok = value>=low && value<=high;
    Bad += !ok;
    std::printf("%-34s %8.1f %-6s %s  (published: %s)\n",what,value,unit,ok ? "ok " : "OFF",real);
}

struct Pilot
{
    std::unique_ptr<FlightModel,decltype(&FlightStop)> model;
    FlightInput u;
    FlightState s;
    double t = 0, last = 0, trim = 0;
    Pilot(const char* root, double payload) : model(FlightStart(root),FlightStop)
    {
        u.payloadKg = payload;
        u.brake = 1;
        u.throttle = 0;
        for (int i=0; i<600; ++i) Step();
    }
    double Weight() const { return s.massKg; }
    bool Step()
    {
        t += FlightDelta;
        const double before = s.pitch;
        const bool ok = FlightStep(model.get(),&u,&s);
        last = (s.pitch-before)/FlightDelta;
        return ok;
    }
    void Pitch(double target)
    {
        const double miss = std::clamp(target-s.pitch,-4.,4.);
        trim = std::clamp(trim+miss*.02*FlightDelta,-1.,1.);
        u.pitch = std::clamp(miss*.10-last*.06+trim,-1.,1.);
        u.roll = std::clamp(-s.bank*.03,-.3,.3);
    }
};

double Slow(Pilot& p, double flaps, double gear)
{
    // One g, losing a knot a second, until it no longer holds its height.
    p.u.flaps = flaps;
    p.u.gear = gear;
    double hold = p.s.pitch, best = 1000, sink = 0;
    const double height = p.s.height;
    for (int i=0; i<120*220; ++i)
    {
        const double t = i*FlightDelta;
        if (t<25) p.u.throttle = p.s.knots<175 ? .6 : .2;
        else p.u.throttle = flaps>.5 ? .35 : flaps>0 ? .1 : 0;
        const double want = std::clamp((height-p.s.height)*8.,-600.,600.);
        hold = std::clamp(hold+std::clamp((want-p.s.climbFpm)*.002,-1.2,1.2)*FlightDelta,-8.,24.);
        p.Pitch(hold);
        if (!p.Step()) return 0;
        if (t<25) continue;
        best = std::min(best,p.s.knots);
        sink = p.s.load<.97 && p.s.pitch>8 && p.s.climbFpm<-500 ? sink+FlightDelta : 0;
        if (sink>.4) break;
    }
    std::printf("  %.0f s, pitch %.1f, load %.2f, sinking %.0f fpm, %.0f m\n",p.t,p.s.pitch,p.s.load,p.s.climbFpm,p.s.height);
    const double speed = best*std::sqrt(54431/p.Weight());
    // Recover before the next one.
    hold = 2;
    p.u.flaps = std::min(flaps,.375);
    p.u.gear = 0;
    for (int i=0; i<120*150; ++i)
    {
        p.u.throttle = p.s.knots>205 ? .35 : 1;
        const double want = std::clamp((height-p.s.height)*6.,-1200.,1500.);
        if (i>120*8) hold = std::clamp(hold+std::clamp((want-p.s.climbFpm)*.0015,-1.,1.)*FlightDelta,-4.,12.);
        p.Pitch(hold);
        p.Step();
    }
    return speed;
}

double Climb(Pilot& p, double knots, double mach, double from, double to)
{
    // Speed on pitch at climb power; metres in, feet a minute out.
    double hold = p.s.pitch, start = -1, begin = 0;
    for (int i=0; i<120*1800 && p.s.height<to; ++i)
    {
        const double sound = 340.3*std::sqrt(std::max(216.65,288.15-.0065*p.s.height)/288.15);
        const double fast = mach>0 ? (p.s.trueKnots*Knot/sound-mach)*380 : p.s.knots-knots;
        hold = std::clamp(hold+std::clamp(fast*.03,-.5,.5)*FlightDelta*6,-3.,18.);
        p.Pitch(std::clamp(hold+std::clamp(fast*.25,-3.,3.),-4.,20.));
        if (!p.Step()) return 0;
        if (start<0 && p.s.height>=from) { start = p.s.height; begin = p.t; }
    }
    return start<0 ? 0 : (p.s.height-start)/.3048/(p.t-begin)*60;
}
}

int main(int argc, char** argv)
{
    const char* root = argc>1 ? argv[1] : "FlightData";
    {
        Pilot p(root,70530-Empty-10886);
        std::printf("Take-off weight %.0f kg\n",p.Weight());
        const double fuel = p.s.fuelKg, begin = p.s.north;
        p.u.flaps = .375;
        for (int i=0; i<120*10; ++i) p.Step();
        p.u.brake = 0;
        p.u.throttle = 1;
        const double go = p.t;
        double lift = 0, away = 0, hold = 0, ground = p.s.aboveGround, rolled = 0;
        while (p.t<go+90)
        {
            if (p.s.knots>138) hold = std::min(hold+3*FlightDelta,p.s.knots>170 ? 17. : 15.);
            if (p.s.knots>138) p.Pitch(hold); else p.u.pitch = 0;
            if (p.s.knots>138 && p.s.pitch<9) p.u.pitch = std::clamp((3-p.last)*.4+.4,0.,1.);
            if (!p.Step()) return 1;
            if (!rolled && !p.s.onGround) { rolled = p.s.north-begin; lift = p.s.knots; }
            if (!away && p.s.aboveGround-ground>10.7) { away = p.s.north-begin; break; }
        }
        std::printf("Leaves the ground at %.0f kt after %.0f m\n",lift,rolled);
        Say("Take-off, 15 percent margin",away*1.15,1700,2450,"m","2300 at 70.5 t");
        p.u.gear = 0;
        const double first = Climb(p,165,0,300,1524);
        Say("Initial climb at 165 kt",first,2500,3700,"fpm","3000");
        p.u.flaps = 0;
        p.u.throttle = .93;
        Say("Climb at 290 kt to FL150",Climb(p,290,0,2600,4572),1800,3200,"fpm","2000");
        Say("Climb at 290 kt to FL240",Climb(p,290,0,4800,7315),1500,2600,"fpm","2000");
        Say("Climb at Mach .78",Climb(p,0,.78,8900,10668),900,1900,"fpm","1500");
        // Level at FL350.
        double flow = 0;
        hold = p.s.pitch;
        const double height = p.s.height;
        for (int i=0; i<120*600; ++i)
        {
            const double want = std::clamp((height-p.s.height)*6.,-900.,900.);
            hold = std::clamp(hold+std::clamp((want-p.s.climbFpm)*.001,-.5,.5)*FlightDelta,-4.,8.);
            p.Pitch(hold);
            const double mach = p.s.trueKnots*Knot/296.5;
            p.u.throttle = std::clamp(p.u.throttle+(.785-mach)*FlightDelta*2,.2,1.);
            p.Step();
            flow += (p.s.flowKgHour[0]+p.s.flowKgHour[1])/(120*600);
        }
        std::printf("Cruise pitch %.1f deg, N1 %.0f\n",p.s.pitch,p.s.n1Left);
        Say("Cruise fuel at FL350, M.785",flow,2100,2800,"kg/h","about 2400 to 2500");
        Say("Cruise true airspeed",p.s.trueKnots,440,465,"kt","460");
        std::printf("Used %.0f kg\n",fuel-p.s.fuelKg);
    }
    {
        Pilot p(root,54431-Empty-10886+1500);
        p.u.flaps = .375;
        for (int i=0; i<120*10; ++i) p.Step();
        p.u.brake = 0;
        p.u.throttle = 1;
        double hold = 0;
        for (int i=0; i<120*120 && p.s.height<200; ++i)
        {
            if (p.s.knots>130) { hold = std::min(hold+3*FlightDelta,15.); p.Pitch(hold); }
            p.Step();
        }
        p.u.gear = 0;
        Climb(p,200,0,300,1500);
        // At 54.4 t. Vref is 1.23 times the stalling speed; the card says 135 kt with flaps 30.
        Say("Stall, flaps up",Slow(p,0,0),138,152,"kt","140 to 160 clean");
        Say("Stall, flaps 5",Slow(p,.375,0),112,124,"kt","about 117");
        Say("Stall, flaps 30",Slow(p,.875,1),105,115,"kt","110 (Vref 135)");
        Say("Stall, flaps 40",Slow(p,1,1),101,112,"kt","107 (Vref 131)");
    }
    {
        // Landing at the maximum landing weight, dry, from 50 feet.
        Pilot p(root,65310-Empty-10886+600);
        p.u.flaps = .375;
        for (int i=0; i<120*10; ++i) p.Step();
        p.u.brake = 0;
        p.u.throttle = 1;
        double hold = 0;
        for (int i=0; i<120*120 && p.s.height<200; ++i)
        {
            if (p.s.knots>135) { hold = std::min(hold+3*FlightDelta,15.); p.Pitch(hold); }
            p.Step();
        }
        Climb(p,170,0,200,500);
        p.u.gear = 1;
        p.u.flaps = 1;
        const double vref = 131*std::sqrt(p.Weight()/54431);
        double over = 0, touch = 0, power = 0;
        hold = 0;
        for (int i=0; i<120*400; ++i)
        {
            const double up = p.s.aboveGround-2.6;
            const bool down = touch>0;
            if (!down)
            {
                const double want = up<9 ? -170 : -720;
                hold = std::clamp(hold+std::clamp((want-p.s.climbFpm)*.004,-3.,3.)*FlightDelta,-6.,9.);
                p.Pitch(hold);
                power = std::clamp(power+(vref-p.s.knots)*.004*FlightDelta,.0,.8);
                p.u.throttle = up<6 ? 0 : std::clamp(power+(vref-p.s.knots)*.05,0.,.9);
                if (!over && up<15.24) { over = p.s.north; std::printf("Over the threshold at %.0f kt (Vref %.0f), pitch %.1f\n",p.s.knots,vref,p.s.pitch); }
            }
            else { p.Pitch(0); p.u.throttle = 0; p.u.brake = 1; p.u.spoilers = 1; p.u.reverse = 0; }
            if (!p.Step()) return 1;
            if (over && !touch && p.s.onGround) touch = p.s.north;
            if (down && p.s.groundKnots<1) break;
        }
        std::printf("Weight %.0f kg, touches down %.0f m in\n",p.Weight(),touch-over);
        Say("Landing distance from 50 ft",p.s.north-over,850,1650,"m","1600 field length");
    }
    return Bad ? 1 : 0;
}
