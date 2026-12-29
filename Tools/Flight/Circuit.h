#pragma once
#include "SimFlight.h"
#include "Handling.h"
#include <algorithm>
#include <cmath>
#include <vector>

// Game-only demonstration over the level test field. Coordinates in runway metres.
struct Circuit
{
    enum Leg { TaxiOut, Roll, Departure, Crosswind, Downwind, Base, Final, Landing, TaxiHome, Complete };
    Leg leg = Roll;
    double pitch = 0, bank = 0, desired = 0;
    static constexpr double Radius = 1950, Far = 4600, Near = -5250;
    static constexpr double Rad = 3.141592653589793/180;

    struct Point { double x, y; };
    static std::vector<Point> TaxiPath(bool returning)
    {
        std::vector<Point> path;
        auto line = [&](double x,double y)
        {
            if (!path.empty())
            {
                const Point p = path.back();
                const int n = int(std::hypot(x-p.x,y-p.y)/4);
                for (int i=1;i<n;++i) path.push_back({p.x+(x-p.x)*i/n,p.y+(y-p.y)*i/n});
            }
            path.push_back({x,y});
        };
        auto arc = [&](double x,double y,int start,int end)
        {
            for (int a=start;a!=end;a+=start<end ? 3 : -3)
                line(x+70*std::cos(a*Rad),y+70*std::sin(a*Rad));
            line(x+70*std::cos(end*Rad),y+70*std::sin(end*Rad));
        };
        if (returning)
        {
            line(950,0);
            arc(1430,-70,90,0);
            arc(1430,-230,0,-90);
            arc(-120,-230,-90,-270);
            line(0,-160);
        }
        else
        {
            line(0,-160);
            arc(100,-90,-90,0);
            arc(240,-70,180,90);
            line(365,0);
        }
        return path;
    }
    std::vector<Point> path;
    size_t index = 0;
    bool fromStand = false;
    void Begin(bool stand)
    {
        *this = Circuit{};
        fromStand = stand;
        if (stand) leg = TaxiOut;
    }

    void Taxi(const FlightState& s,FlightInput& u)
    {
        if (path.empty()) path = TaxiPath(leg==TaxiHome);
        auto range = [&](Point p) { return std::hypot(p.x-s.north,p.y-s.east); };
        while (index+1<path.size() && range(path[index+1])<range(path[index])) ++index;
        size_t look = index;
        while (look+1<path.size() && range(path[look])<24) ++look;
        desired = std::atan2(path[look].y-s.east,path[look].x-s.north)/Rad;
        u = {};
        u.yaw = std::clamp(std::remainder(desired-s.heading,360.)*0.058,-1.,1.);
        const double left = range(path.back());
        double speed = leg==TaxiHome && left<50 && look+15>=path.size() ? std::max(2.,left*0.35) : 11.;
        u.throttle = std::clamp((speed-s.groundKnots)*0.065+0.12,0.,0.38);
        u.brake = std::clamp((s.groundKnots-speed)*0.12,0.,0.5);
        if (leg==TaxiHome && left<2)
        {
            u.throttle = u.yaw = 0;
            u.brake = 1;
            if (s.groundKnots<0.5) leg = Complete;
        }
        if (leg==TaxiOut && s.north>350)
        {
            leg = Roll;
            path.clear();
            index = 0;
        }
    }

    void Update(const FlightState& s, FlightInput& u)
    {
        const double x = s.north, y = s.east;
        if (leg==TaxiOut || leg==TaxiHome) { Taxi(s,u); return; }
        if (leg==Roll && !s.onGround && s.height>10) leg = Departure;
        if (leg==Departure && x>Far) leg = Crosswind;
        if (leg==Crosswind && y<-Radius && x<Far) leg = Downwind;
        if (leg==Downwind && x<Near) leg = Base;
        if (leg==Base && y>-Radius && x>Near) leg = Final;
        if (leg==Final && s.onGround) leg = Landing;
        if (leg==Landing && s.groundKnots<0.5) leg = fromStand ? TaxiHome : Complete;

        // Follow two straight legs and two constant-radius turns.
        double course = 0, feed = 0;
        if (leg==Crosswind || leg==Base)
        {
            double dx = x-(leg==Crosswind ? Far : Near), dy = y+Radius;
            double error = std::hypot(dx,dy)-Radius;
            course = std::atan2(dy,dx)/Rad-90-std::atan2(error,600.)/Rad;
            feed = -std::atan2(s.groundKnots*s.groundKnots*0.2646,9.81*Radius)/Rad;
        }
        else if (leg==Downwind) course = 180+std::atan2(y+2*Radius,650.)/Rad;
        else course = -std::atan2(y,leg==Final ? 430. : 700.)/Rad;
        desired = std::fmod(course+360.,360.);
        bank = s.onGround ? 0 : std::clamp(feed+std::remainder(course-s.heading,360.)*2.4,-35.,35.);
        // Clean up to flaps 5 for the circuit, 15 on base, 30 on final.
        const double wanted = Handling::Lever(leg>=Final ? 30 : leg==Base ? 15 : 5);
        const double speed = leg>=Final ? Handling::Vref(wanted,s.massKg)+5 : leg==Base ? Handling::Manoeuvre(wanted,s.massKg)+5 : 190;
        double target = 305;
        if (leg==Final) target = 3.3+std::max(0.,430-x)*0.056;
        double climb = std::clamp((target-s.height)*0.14,-8.,12.);
        if (leg==Final && x<430) climb -= 5;
        if (leg==Final && s.height<26) climb = -std::clamp((s.height-2.6)*0.17,0.9,3.7);
        const double actual = s.climbFpm*0.00508;
        pitch = std::clamp(Handling::Attitude(s.knots,s.flaps,s.massKg)+climb*0.58+(climb-actual)*0.6+(speed-s.knots)*0.02,-6.,14.);
        if (leg==Roll) pitch = s.knots>140 ? 12 : 0;
        u.throttle = leg==Roll ? 1 : std::clamp(Handling::Throttle(speed,s.flaps,s.gear,s.massKg,climb)+(speed-s.knots)*0.03,0.,1.);
        if (leg==Final && s.height<9) u.throttle = 0;
        u.gear = s.height<65 || leg>=Base;
        u.flaps = wanted;
        u.brake = u.spoilers = leg>=Landing;
        u.reverse = leg==Landing && s.groundKnots>35;
        if (leg>=Landing) pitch = bank = u.throttle = 0;
        u.pitch = std::clamp((pitch-s.pitch)*0.12,-0.65,0.8);
        u.roll = std::clamp((bank-s.bank)*0.045,-0.75,0.75);
        // Hold the runway centerline against weathercocking during ground rolls.
        const double track = -std::atan2(y,150.)/Rad;
        u.yaw = s.onGround && (leg==Roll || leg==Landing)
            ? std::clamp(std::remainder(track-s.heading,360.)*.07,-.45,.45) : 0;
    }
};
