#pragma once
#include "CoreMinimal.h"
#include "SummerWind.h"

// One summer front covers the playable region. Advance in world seconds, independent of flight assist.
struct FSummerWeather
{
    enum EMode { Auto, Shower, Fog, Clear };
    EMode Mode = Auto;
    float Clock = 0, Rain = 0, Mist = 0, Wetness = 0;

    void Cycle() { Mode = EMode((Mode+1)%4); }
    const TCHAR* Name() const
    {
        static const TCHAR* Names[] = { TEXT("Auto"), TEXT("Shower"), TEXT("Fog"), TEXT("Clear") };
        return Names[Mode];
    }
    void Advance(float Seconds)
    {
        Clock = FMath::Fmod(Clock+Seconds,540.f);
        const EMode Target = Mode!=Auto ? Mode :
            Clock<180 ? Clear : Clock<315 ? Shower : Clock<390 ? Fog : Clear;
        const float Rate = Mode==Auto ? .05f : .32f;
        Rain = FMath::FInterpConstantTo(Rain,Target==Shower ? 1.f : 0.f,Seconds,Rate);
        Mist = FMath::FInterpConstantTo(Mist,Target==Fog ? 1.f : 0.f,Seconds,Rate);
        Wetness = FMath::Clamp(Wetness+Seconds*(Rain/14.f-(1-Rain)*(1-.85f*Mist)/85.f),0.f,1.f);
    }
    // Local north/east/up in m/s. Vertical gusts fade near the runway.
    FVector Wind(double Height) const
    {
        const auto Sample = SummerWind::Sample(Clock,Height,Rain);
        return FVector(Sample.north,Sample.east,Sample.up);
    }
    float TemperatureC() const { return 21-4*Rain-6*Mist; }
    float PressureHpa() const { return 1015-9*Rain-3*Mist; }
    float HumidityPct() const { return 55+39*Rain+45*Mist; }
    float Grip() const { return 1.f-.4f*Wetness; }
};
