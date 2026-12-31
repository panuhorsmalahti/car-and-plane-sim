// The crew's part of a flight along the route: hand flying off the runway, then the switches, flaps and wheels around the autopilot.
#include "Airliner.h"

void AAirliner::FlyRoute()
{
    const FlightState& S = State;
    auto& G = Guidance;
    using EVertical = FDeckGuidance::EVertical;
    const double Radio = S.aboveGround-2.65, ToGo = Computer.Remaining(S);
    auto Press = [&](const TCHAR* Key) { G.Select(Key,0,S,Computer); };
    auto Flaps = [&](int32 Degrees) { Controls.flaps = FMath::Max(Controls.flaps,Handling::Lever(Degrees)); };
    if (S.onGround)
    {
        if (!CrewAloft)
        {
            Controls.throttle = FMath::Min(1.,Controls.throttle+FlightDelta*.35);
            PitchTarget = S.knots>140 ? 11 : 0;
        }
        else
        {
            Controls.throttle = 0;
            PitchTarget = 0;
            if (S.groundKnots<25) Controls.brake = 1;
            if (S.groundKnots<.5) { Guidance.Disengage(); Crewed = CrewAloft = false; }
        }
        Parked = false;
        return;
    }
    CrewAloft = true;
    if (!G.Engaged())
    {
        if (Radio>12) Controls.gear = 0;
        // Again whenever the autopilot has let go high up; low down it stays with the hands.
        if (Radio>130 && Computer.Active.Legs.IsValidIndex(Computer.Leg))
        {
            G.AutoThrottle = false;
            for (const TCHAR* Key : {TEXT("LNAV"),TEXT("VNAV"),TEXT("A/T"),TEXT("CMD A")}) Press(Key);
            ++CrewPresses;
        }
        return;
    }
    if (ToGo>30) { if (S.knots>185) Controls.flaps = S.knots>205 ? 0 : FMath::Min(Controls.flaps,Handling::Lever(1)); return; }
    if (S.knots<225 && ToGo<20) Flaps(1);
    if (S.knots<205 && ToGo<16) Flaps(5);
    if (ToGo<14 && !G.ArmedVertical && G.Vertical==EVertical::Route) Press(TEXT("APP"));
    if (G.Channel==1 && (G.ArmedVertical || G.Vertical==EVertical::Approach)) Press(TEXT("CMD B"));
    if (ToGo<7.5) { Controls.gear = 1; if (S.knots<195) Flaps(15); }
    if (ToGo<6 && S.knots<175) Flaps(30);
    const double Clean = Handling::Manoeuvre(S.flaps,S.massKg);
    G.Speed = FMath::RoundToInt32(ToGo>7.5 ? FMath::Clamp(Clean,180.,210.) : Clean);
    if (G.Vertical==EVertical::Approach && G.Thrust!=FDeckGuidance::EThrust::Speed) Press(TEXT("SPEED"));
    SetSetting(TEXT("AUTOBRAKE"),3);
}
