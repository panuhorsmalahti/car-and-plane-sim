// A yoke or stick, rudder pedals and thrust levers on the desk.
#include "Airliner.h"
#include "Controllers.h"
#include "SimSettings.h"

void AAirliner::ReadYoke(float Dt)
{
    auto& Desk = FControllers::Get();
    Yoke = {};
    if (Hypoxia>=1) return;
    Yoke.On = Desk.Yoke();
    // Fine around the middle, all of it at the stops.
    auto Shape = [](double V) { return V*(.55+.45*V*V); };
    Yoke.Pitch = Shape(Desk.Value(EControl::Pitch));
    Yoke.Roll = Shape(Desk.Value(EControl::Roll));
    Yoke.Yaw = Shape(Desk.Value(EControl::Rudder));
    Yoke.Brake = Desk.Value(EControl::JetBrake);
    Yoke.Trim = (Desk.Value(EControl::TrimUp)>.5f)-(Desk.Value(EControl::TrimDown)>.5f);
    if (Desk.Value(EControl::Release)>.5f && (Guidance.Engaged() || Crewed)) { Guidance.Disengage(); Crewed = false; }
    // The levers on the desk take over once they are moved, not from wherever they happen to stand.
    if (Desk.Has(EControl::Thrust))
    {
        const double Lever = Desk.Value(EControl::Thrust);
        if (LeverSeen<0) LeverSeen = Lever;
        if (FMath::Abs(Lever-LeverSeen)>.02) { LeverLive = true; LeverSeen = Lever; }
        Yoke.Thrust = Lever;
    }
    else LeverLive = false;
    // The feel unit stiffens the column with the speed of the air; the shaker rattles it.
    const auto& Wanted = FSimSettings::Get();
    const double Air = FMath::Min(1.,FMath::Square(State.knots/260));
    Desk.Feel(true,{StickShaker() ? .35f*Wanted.YokeForce*FMath::Sign(FMath::Sin(float(FPlatformTime::Seconds()*130))) : 0.f,.12f,
        float(FMath::Min(1.,(.25+.75*Air)*Wanted.YokeForce))});
}

void AAirliner::FlyYoke()
{
    if (LeverLive && Yoke.Thrust>=0 && !Crewed && !(Guidance.AutoThrottle && Guidance.Engaged())) Controls.throttle = State.running[0] || State.running[1] ? Yoke.Thrust : 0;
    if (!Crewed && Yoke.Brake>.03) Controls.brake = FMath::Max(Controls.brake,Yoke.Brake);
    if (!Crewed && FMath::Abs(Yoke.Yaw)>.03) Controls.yaw = Yoke.Yaw;
    if (!Yoke.On || Crewed) { YokeLive = false; return; }
    const bool Moved = FMath::Abs(Yoke.Pitch)>.03 || FMath::Abs(Yoke.Roll)>.03;
    if (Guidance.Engaged())
    {
        // Hauling on the column throws the autopilot out, a touch does not.
        if (FMath::Max(FMath::Abs(Yoke.Pitch),FMath::Abs(Yoke.Roll))<.3) { YokeLive = false; YokeTrim = Controls.pitch; return; }
        Guidance.Disengage();
    }
    if (Moved && !YokeLive) { YokeLive = true; YokeTrim = State.onGround ? 0 : Controls.pitch; }
    if (!YokeLive) return;
    const bool Helped = FSimSettings::Get().AutoTrim && !State.onGround;
    YokeTrim = FMath::Clamp(YokeTrim+Yoke.Trim*FlightDelta*.09,-.7,.7);
    if (State.onGround) YokeTrim += FMath::Clamp(-YokeTrim,-FlightDelta*.2,FlightDelta*.2);
    double Hold = 0;
    if (Helped && FMath::Abs(Yoke.Pitch)<.03)
    {
        // Let go, it stays where it was pointed, and the trim takes the weight.
        Hold = FMath::Clamp((HeldPitch-State.pitch)*.10,-.35,.35);
        YokeTrim = FMath::Clamp(YokeTrim+Hold*FlightDelta*.8,-.7,.7);
    }
    else HeldPitch = State.pitch;
    Controls.pitch = FMath::Clamp(YokeTrim+Yoke.Pitch+Hold,-1.,1.);
    if (FMath::Abs(Yoke.Roll)>.03 || !Helped)
    {
        Controls.roll = Yoke.Roll;
        HeldBank = FMath::Abs(State.bank)<3 ? 0 : FMath::Clamp(State.bank,-35.,35.);
    }
    else Controls.roll = FMath::Clamp((HeldBank-State.bank)*.045,-.5,.5);
    // The keys go on from here.
    PitchTarget = FMath::Clamp(State.pitch,-15.,20.);
    BankTarget = State.onGround ? 0 : FMath::Clamp(State.bank,-45.,45.);
}
