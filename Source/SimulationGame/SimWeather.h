#pragma once
#include "CoreMinimal.h"
#include "SummerWind.h"

// What the weather is doing at one place, and what it has done to the ground there.
struct FWeatherState
{
    float Rain = 0, Mist = 0;       // falling now (as snow in winter), and fog
    float Wetness = 0, Pools = 0;   // the film on open ground, and how far the hollows have filled
    float Snow = 0, Road = 0;       // cover on open ground, and on roads that are ploughed and driven on
    float Ice = 0;                  // on the low spots of the roads
};

// Showers and fog banks cross the region from the south-west, so it can rain over the airport while the city is dry.
// Advance in world seconds, independent of flight assist. The members are the weather where the player is.
struct FSimWeather : FWeatherState
{
    enum EMode { Auto, Shower, Fog, Clear };
    enum ESeason { Summer, Autumn, Winter, Spring };
    EMode Mode = Auto;
    ESeason Season = Summer;
    float Clock = 0;

    void Cycle() { Mode = EMode((Mode+1)%4); }
    const TCHAR* Name() const;
    const TCHAR* SeasonName() const;
    // The ground is as weeks of that season have left it.
    void SetSeason(ESeason To);
    bool Frozen() const { return Season==Winter; }

    // As after a quarter of an hour of it, or none, for pictures and tests.
    void Soak(bool Falling)
    {
        Rain = Falling; Wetness = Pools = Falling && !Frozen();
        if (Frozen()) { Snow = Falling ? 1 : .85f; Road = Falling ? 1 : .34f; Ice = .8f; }
    }
    void Advance(float Seconds) { Advance(Seconds,Last); }
    void Advance(float Seconds,FVector2D Place);
    // At another place, in Unreal centimetres.
    FWeatherState At(FVector2D Place) const;

    float Liquid() const { return Frozen() ? 0.f : Rain; }
    float Snowing() const { return Frozen() ? Rain : 0.f; }
    // For drivers: 0 on a dry road, 1 on a wet one, more on snow.
    float Slippery() const { return FMath::Max(Wetness,FMath::Min(1.5f,Road*1.7f)); }
    // Local north/east/up in m/s. Vertical gusts fade near the runway.
    FVector Wind(double Height) const
    {
        const auto Sample = SummerWind::Sample(Clock,Height,Rain);
        return FVector(Sample.north,Sample.east,Sample.up);
    }
    float TemperatureC() const { return TemperatureC(*this); }
    float TemperatureC(const FWeatherState& S) const
    {
        switch (Season)
        {
        case Autumn: return 8-2*S.Rain-3*S.Mist;
        case Winter: return -9+5*S.Rain+2*S.Mist;      // snow comes with milder air
        case Spring: return 9-3*S.Rain-4*S.Mist;
        default: return 21-4*S.Rain-6*S.Mist;
        }
    }
    float PressureHpa() const { return 1015-9*Rain-3*Mist; }
    float HumidityPct() const { return FMath::Min(100.f,(Season==Summer ? 55 : 68)+(Season==Summer ? 39 : 26)*Rain+45*Mist); }
    float Grip() const { return 1.f-.4f*Wetness; }

    // The whole region in squares, for clouds and the weather radar.
    static constexpr int32 Side = 32;
    static constexpr double Square = 160000, West = -2600000, South = -1600000;   // the corner in Y and X
    const TArray<FWeatherState>& Region() const { return Cells; }

private:
    EMode Due(FVector2D Place) const;
    void Step(FWeatherState& S,EMode Target,float Seconds) const;
    TArray<FWeatherState> Cells;
    FVector2D Last = FVector2D::ZeroVector, Origin = FVector2D::ZeroVector;
    bool Placed = false;
    int32 Next = 0;
    float Waiting = 0;
};
