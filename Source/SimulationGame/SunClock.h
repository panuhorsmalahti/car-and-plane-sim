#pragma once
#include "CoreMinimal.h"

// Where the sun and moon stand over Helsinki, and the colours of the sky for that height of the sun.
// The clock starts at the hour the daytime sky was photographed.
struct FSunClock
{
    static constexpr float PhotoHour = 14.62f, PhotoYaw = 205.f, PhotoHeight = 47.9f;
    float Hour = PhotoHour, Aim = -1;
    double Dec = 20.1, Noon = 13.45;     // late July

    // Late July, early October, the middle of February and late April, each by the clock people keep then.
    void Season(int32 Which)
    {
        static const double Tilt[] = {20.1,-5,-13,12}, Middle[] = {13.45,13.13,12.57,13.33};
        Dec = Tilt[Which]; Noon = Middle[Which];
    }
    // Hours from sunrise to noon.
    float HalfDay() const
    {
        return float(FMath::RadiansToDegrees(FMath::Acos(-FMath::Tan(FMath::DegreesToRadians(60.31))*FMath::Tan(FMath::DegreesToRadians(Dec))))/15);
    }

    // Four times of day to step through: afternoon, sunset, night, sunrise.
    void Step()
    {
        const float Stops[] = {float(Noon)-HalfDay()+.56f,PhotoHour,float(Noon)+HalfDay()-.56f,24.4f};
        for (float Stop : Stops) if (Stop>Goal()+.4f) { Aim = Stop; return; }
        Aim = Stops[0]+24;
    }
    void Set(float To) { Hour = FMath::Fmod(To+24,24.f); Aim = -1; }
    float Goal() const { return Aim<0 ? Hour : Aim; }
    void Advance(float Seconds,float Rate)
    {
        if (Aim>=0)
        {
            Hour = FMath::Min(Aim,Hour+Seconds*2.2f);
            if (Hour<Aim) return;
            Aim = -1;
        }
        Hour = FMath::Fmod(Hour+Seconds*Rate/3600,24.f);
    }
    FString Text() const
    {
        const int32 Minutes = FMath::FloorToInt32(FMath::Fmod(Hour,24.f)*60);
        return FString::Printf(TEXT("%02d:%02d"),Minutes/60,Minutes%60);
    }
    // Towards the sun, north along X and east along Y.
    FVector Sun() const
    {
        const double Lat = FMath::DegreesToRadians(60.31), Tilt = FMath::DegreesToRadians(Dec), H = FMath::DegreesToRadians((Hour-Noon)*15);
        return FVector(FMath::Cos(Lat)*FMath::Sin(Tilt)-FMath::Sin(Lat)*FMath::Cos(Tilt)*FMath::Cos(H),-FMath::Sin(H)*FMath::Cos(Tilt),
            FMath::Sin(Lat)*FMath::Sin(Tilt)+FMath::Cos(Lat)*FMath::Cos(Tilt)*FMath::Cos(H)).GetSafeNormal();
    }
    float Height() const { return float(FMath::RadiansToDegrees(FMath::Asin(Sun().Z))); }
    FVector Moon() const
    {
        return FRotator(12+20*FMath::Cos((Hour-.7)*UE_TWO_PI/24),170+(Hour-(Hour<12 ? 0 : 24))*13,0).Vector();
    }

    struct FLook { float Height; FLinearColor High, Low, Glow, Sun, Shade; };
    // Levels at night are far above the real ones, as the picture is exposed for eyes that have got used to the dark.
    FLook Look() const
    {
        static const FLook Table[] = {
            {-10,{.0050f,.0090f,.026f},{.013f,.017f,.032f},{.018f,.012f,.014f},{0,0,0},{.021f,.029f,.050f}},
            {-7,{.0075f,.014f,.042f},{.034f,.034f,.055f},{.10f,.042f,.032f},{0,0,0},{.032f,.042f,.070f}},
            {-4,{.016f,.031f,.090f},{.13f,.085f,.095f},{.46f,.16f,.065f},{0,0,0},{.066f,.078f,.115f}},
            {-1,{.038f,.070f,.17f},{.36f,.20f,.15f},{1.3f,.44f,.13f},{0,0,0},{.135f,.13f,.165f}},
            {1.5f,{.055f,.105f,.24f},{.50f,.30f,.20f},{1.9f,.70f,.20f},{1.5f,.52f,.16f},{.19f,.17f,.185f}},
            {6,{.075f,.145f,.32f},{.56f,.42f,.32f},{1.7f,.85f,.34f},{5.0f,2.75f,1.35f},{.27f,.245f,.235f}},
            {14,{.095f,.19f,.43f},{.54f,.52f,.50f},{.9f,.62f,.36f},{8.4f,6.6f,4.7f},{.37f,.34f,.30f}},
            {28,{.105f,.225f,.52f},{.50f,.57f,.68f},{.35f,.30f,.22f},{10.4f,9.4f,8.1f},{.45f,.418f,.36f}},
            {42,{.105f,.235f,.56f},{.46f,.56f,.72f},{.2f,.18f,.15f},{11.f,10.582f,9.955f},{.47f,.4371f,.376f}}};
        // Cold winter air holds little haze, so a low sun is whiter than the same one in summer.
        const float Real = Height(), At = Real+(Dec<-10 ? 8*FMath::Clamp(Real/8,0.f,1.f) : 0.f);
        constexpr int32 Count = UE_ARRAY_COUNT(Table);
        if (At<=Table[0].Height) return Table[0];
        for (int32 I=1; I<Count; ++I)
        {
            if (At>Table[I].Height) continue;
            const FLook &A = Table[I-1], &B = Table[I];
            const float T = (At-A.Height)/(B.Height-A.Height);
            auto Mix = [T](const FLinearColor& X,const FLinearColor& Y) { return FMath::Lerp(X,Y,T); };
            return {At,Mix(A.High,B.High),Mix(A.Low,B.Low),Mix(A.Glow,B.Glow),Mix(A.Sun,B.Sun),Mix(A.Shade,B.Shade)};
        }
        return Table[Count-1];
    }
    // Lamps come on around sunset.
    float Dark() const { return FMath::Clamp((3.5f-Height())/4,0.f,1.f); }
};
