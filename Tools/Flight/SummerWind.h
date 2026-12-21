#pragma once
#include <algorithm>
#include <cmath>

struct SummerWind
{
    double north, east, up;
    static SummerWind Sample(double seconds, double height, double rain)
    {
        const double altitude = std::clamp(height/150.,0.,1.);
        const double gust = std::sin(seconds*1.7)+.4*std::sin(seconds*3.1);
        const double scale = rain*(1+.45*altitude);
        return {(-5-gust)*scale,(1.3+.6*gust)*scale,altitude*std::sin(seconds*2.7)*scale};
    }
};
