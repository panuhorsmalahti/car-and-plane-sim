#include "DeckGuidance.h"
#include "Handling.h"

void FDeckGuidance::Disengage()
{
    Channel = 0;
    Rolling = false;
    Trim = 0;
    Cws = ArmedLateral = ArmedVertical = false;
    Thrust = EThrust::Manual;
    Lateral = ELateral::Roll;
    Vertical = EVertical::Pitch;
}

void FDeckGuidance::Select(const FString& Key,int32 Direction,const FlightState& State,const FDeckComputer& Fmc)
{
    const int32 Step = Direction ? Direction : 1;
    const auto Rotate = [Step](int32 Value) { return (Value+Step+360)%360; };
    if (Key==TEXT("CRS L")) Course[0] = Rotate(Course[0]);
    else if (Key==TEXT("CRS R")) Course[1] = Rotate(Course[1]);
    else if (Key==TEXT("N1 SET")) N1 = FMath::Clamp(N1+Step,40,100);
    else if (Key==TEXT("IAS")) Speed = FMath::Clamp(Speed+Step,100,340);
    else if (Key==TEXT("HDG")) Heading = Rotate(Heading);
    else if (Key==TEXT("ALT")) Altitude = FMath::Clamp(Altitude+Step*100,0,41000);
    else if (Key==TEXT("VS")) VerticalSpeed = FMath::Clamp(VerticalSpeed+Step*100,-4000,4000);
    else if (Key==TEXT("FD L")) Director[0] = !Director[0];
    else if (Key==TEXT("FD R")) Director[1] = !Director[1];
    else if (Key==TEXT("A/T"))
    {
        AutoThrottle = !AutoThrottle;
        if (!AutoThrottle) Thrust = EThrust::Manual;
    }
    else if (Key==TEXT("CMD A") || Key==TEXT("CMD B") || Key==TEXT("CWS A") || Key==TEXT("CWS B"))
    {
        const bool UseCws = Key.StartsWith(TEXT("CWS"));
        const int32 Desired = Key.EndsWith(TEXT("A")) ? 1 : 2;
        // The second autopilot joins the first for a landing.
        if (Channel && Channel!=3 && Channel!=Desired && !Cws && !UseCws && (ArmedVertical || Vertical==EVertical::Approach)) Channel = 3;
        else if ((Channel & Desired) && Cws==UseCws) Disengage();
        else if (!State.onGround && State.aboveGround>35)
        {
            Channel = Desired;
            Cws = UseCws;
            if (Cws)
            {
                Lateral = ELateral::Roll;
                Vertical = EVertical::Pitch;
            }
            if (Lateral==ELateral::Roll) TargetBank = State.bank;
            if (Vertical==EVertical::Pitch) TargetPitch = State.pitch;
        }
    }
    else if (Key==TEXT("HDG SEL")) { Lateral = ELateral::Heading; ArmedLateral = ArmedVertical = false; }
    else if (Key==TEXT("LNAV") && Fmc.Active.Legs.IsValidIndex(Fmc.Leg)) { Lateral = ELateral::Route; ArmedLateral = ArmedVertical = false; }
    else if (Key==TEXT("VOR LOC") && Beam)
    {
        ArmedLateral = !ArmedLateral && Lateral!=ELateral::Localizer;
        ArmedVertical = false;
    }
    else if (Key==TEXT("APP") && Beam)
    {
        const bool Off = ArmedVertical || Vertical==EVertical::Approach;
        ArmedVertical = !Off;
        ArmedLateral = !Off && Lateral!=ELateral::Localizer;
        if (Off && Vertical==EVertical::Approach) { HoldFeet = (State.height-3.3)/.3048; Vertical = EVertical::Hold; }
    }
    else if (Key==TEXT("ALT HLD"))
    {
        HoldFeet = (State.height-3.3)/.3048;
        Vertical = EVertical::Hold;
    }
    else if (Key==TEXT("V/S")) Vertical = EVertical::VerticalSpeed;
    else if (Key==TEXT("LVL CHG")) Vertical = EVertical::LevelChange;
    else if (Key==TEXT("VNAV") && !Fmc.Active.Legs.IsEmpty()) Vertical = EVertical::Route;
    else if (Key==TEXT("SPEED") && AutoThrottle) Thrust = EThrust::Speed;
    else if (Key==TEXT("N1") && AutoThrottle) Thrust = EThrust::N1;
}

void FDeckGuidance::Update(const FlightState& State,const FDeckComputer& Fmc,FlightInput& Controls)
{
    if (State.onGround && Channel==3 && Vertical==EVertical::Flare && Beam && State.groundKnots>25)
    {
        Rolling = true;
        const double To = FMath::Clamp(-Beam->Across(State.north,State.east)*.5,-6.,6.);
        Steer = FMath::Clamp(FRotator::NormalizeAxis(Beam->Track+To-State.track)*.09+FRotator::NormalizeAxis(Beam->Track-State.heading)*.03,-.8,.8);
        TargetBank = TargetPitch = 0;
        return;
    }
    if (State.onGround || !State.running[0] || !State.running[1])
    {
        if (Engaged()) Disengage();
        Flying = false;
        return;
    }
    // It takes over from the attitude it finds.
    if (Engaged() && !Flying) TargetPitch = State.pitch;
    Flying = Engaged();
    if (!Engaged() && !Director[0] && !Director[1] && Thrust==EThrust::Manual) return;
    const double Feet = (State.height-3.3)/.3048;
    // Thrust that holds a speed on a climb given in m/s.
    const auto Power = [&State](double Knots,double Climb) { return Handling::Throttle(Knots,State.flaps,State.gear,State.massKg,Climb); };
    if (Lateral==ELateral::Route && !Fmc.Active.Legs.IsValidIndex(Fmc.Leg))
    {
        Lateral = ELateral::Heading;
        Heading = FMath::RoundToInt32(State.heading)%360;
    }
    const double Speed_ = FMath::Max(60.,State.groundKnots*.5144);
    const double Off = Beam ? Beam->Across(State.north,State.east) : 0;
    if (ArmedLateral && Beam && Beam->Covers(State.north,State.east))
    {
        // The turn begins where a circle at 25 degrees of bank touches the centreline.
        const double Turn = FMath::Min(100.,FMath::Abs(FRotator::NormalizeAxis(Beam->Track-State.track)));
        const double Room = Speed_*Speed_/(9.81*.466)*(1-FMath::Cos(FMath::DegreesToRadians(Turn)));
        if (Turn<100 && (FMath::Abs(Off)<Room+Speed_*2 || FMath::Abs(Beam->Localizer(State.north,State.east))<.4))
        {
            Lateral = ELateral::Localizer;
            ArmedLateral = false;
        }
    }
    if (ArmedVertical && Beam && Lateral==ELateral::Localizer && FMath::Abs(Beam->Localizer(State.north,State.east))<2 &&
        FMath::Abs(Beam->Glide(State.north,State.east,State.height))<.12)
    {
        Vertical = EVertical::Approach;
        ArmedVertical = false;
    }
    if (!Beam && (Lateral==ELateral::Localizer || Vertical==EVertical::Approach || Vertical==EVertical::Flare))
    {
        // The signal is gone: hold what there is.
        if (Lateral==ELateral::Localizer) { Lateral = ELateral::Heading; Heading = (FMath::RoundToInt32(State.track)+360)%360; }
        if (Vertical!=EVertical::Pitch) { HoldFeet = Feet; Vertical = EVertical::Hold; }
    }
    double Track = Heading;
    if (Lateral==ELateral::Route) Track = Fmc.Course(State);
    if (Lateral==ELateral::Localizer)
        Track = Beam->Track-FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Off,FMath::Max(520.,Speed_*9))),-40.,40.);
    if (Lateral!=ELateral::Roll)
        TargetBank = FMath::Clamp(FRotator::NormalizeAxis(Track-State.track)*1.6,-25.,25.);

    const double Radio = (State.aboveGround-2.65)/.3048;
    if (Vertical==EVertical::Approach && Radio<50 && Channel==3) Vertical = EVertical::Flare;
    // One autopilot alone does not land.
    if (Vertical==EVertical::Approach && Radio<100 && Engaged() && Channel!=3) { Disengage(); return; }
    const bool Slope = Vertical==EVertical::Approach || Vertical==EVertical::Flare;
    double Goal = Vertical==EVertical::Route ? Fmc.PathFeet(State) : Vertical==EVertical::Hold ? HoldFeet : Altitude;
    if (Slope) Goal = (Beam->Level(Beam->Touch)+FMath::Max(0.,Beam->Touch-Beam->Along(State.north,State.east))*.05241)/.3048;
    const double Error = Goal-Feet, Sink = State.groundKnots*101.27*.05241;
    // Once down the slope it levels off where the path lies above, but does not climb back.
    Descending = Vertical==EVertical::Route && Goal<Fmc.Active.CruiseFeet-1 && Error<(Descending ? 4000 : 250);
    if (Vertical!=EVertical::Pitch)
    {
        const double Airspeed = Vertical==EVertical::Route ? Fmc.PathKnots(State) : Speed;
        double Rate;
        if (Vertical==EVertical::Flare) Rate = -FMath::Max(150.,Radio*12);
        else if (Vertical==EVertical::Approach) { Trim = FMath::Clamp(Trim+Error*FlightDelta*.7,-450.,450.); Rate = -Sink+Trim+FMath::Clamp(Error*7,-700.,700.); }
        else if (Descending) Rate = -Sink+FMath::Clamp(Error*4,-1300.,Sink);
        else if (Vertical==EVertical::VerticalSpeed && FMath::Abs(Error)>200) Rate = VerticalSpeed;
        else
        {
            const double Limit = Vertical==EVertical::VerticalSpeed ? FMath::Abs(VerticalSpeed) : Vertical==EVertical::Route ? 2400. : 1800.;
            Rate = FMath::Clamp(Error*5.,-Limit,Limit);
        }
        // Speed comes before climb when there is no thrust left for both.
        if (Rate>0 && Vertical!=EVertical::VerticalSpeed) Rate *= FMath::Clamp(1+(State.knots-Airspeed+4)/12,.45,1.);
        const double PerFpm = State.trueKnots>100 ? .5658/State.trueKnots : .003;
        const double Before = TargetPitch;
        TargetPitch = Handling::Attitude(State.knots,State.flaps,State.massKg)+Rate*PerFpm+(Rate-State.climbFpm)*(Slope ? .0045 : .003);
        if (!Slope) TargetPitch -= (Airspeed-State.knots)*.02;
        TargetPitch = FMath::Clamp(TargetPitch,Vertical==EVertical::Flare ? 1. : -6.,14.);
        if (!Slope) TargetPitch = FMath::Clamp(TargetPitch,Before-2.5*FlightDelta,Before+2.5*FlightDelta);
        if (FMath::Abs(Error)<25 && !Slope && Vertical!=EVertical::Route)
        {
            HoldFeet = Goal;
            Vertical = EVertical::Hold;
        }
        if (Vertical==EVertical::Flare)
        {
            if (Radio<30 && AutoThrottle) Controls.throttle = FMath::Max(0.,Controls.throttle-FlightDelta*.22);
        }
        else if (AutoThrottle && (Thrust==EThrust::Speed || Vertical==EVertical::Route || Vertical==EVertical::LevelChange))
        {
            const double Short = Airspeed-State.knots;
            if (FMath::Abs(Short)<20) Push = FMath::Clamp(Push+Short*FlightDelta*.003,-.3,.5);
            Controls.throttle = FMath::Clamp(Power(Airspeed,Rate*.00508)+Short*.03+Push,0.,1.);
        }
    }
    else if (Thrust==EThrust::Speed)
        Controls.throttle = FMath::Clamp(Power(Speed,State.climbFpm*.00508)+(Speed-State.knots)*.03,0.,1.);
    if (Thrust==EThrust::N1)
    {
        const double Actual = .5*(State.n1Left+State.n1Right);
        Controls.throttle = FMath::Clamp(Controls.throttle+(N1-Actual)*FlightDelta*.03,0.,1.);
    }
}

FString FDeckGuidance::LateralLabel() const
{
    if (Rolling) return TEXT("ROLLOUT");
    switch (Lateral)
    {
    case ELateral::Heading: return TEXT("HDG SEL");
    case ELateral::Route: return TEXT("LNAV");
    case ELateral::Localizer: return TEXT("LOC");
    default: return TEXT("ROLL");
    }
}

FString FDeckGuidance::VerticalLabel() const
{
    switch (Vertical)
    {
    case EVertical::Hold: return TEXT("ALT HOLD");
    case EVertical::VerticalSpeed: return TEXT("V/S");
    case EVertical::LevelChange: return TEXT("LVL CHG");
    case EVertical::Route: return TEXT("VNAV");
    case EVertical::Approach: return TEXT("G/S");
    case EVertical::Flare: return TEXT("FLARE");
    default: return TEXT("PITCH");
    }
}

bool FDeckGuidance::Lit(const FString& Key) const
{
    if (Key==TEXT("FD L")) return Director[0];
    if (Key==TEXT("FD R")) return Director[1];
    if (Key==TEXT("A/T")) return AutoThrottle;
    if (Key==TEXT("CMD A")) return (Channel & 1) && !Cws;
    if (Key==TEXT("CMD B")) return (Channel & 2) && !Cws;
    if (Key==TEXT("CWS A")) return (Channel & 1) && Cws;
    if (Key==TEXT("CWS B")) return (Channel & 2) && Cws;
    if (Key==TEXT("HDG SEL")) return Lateral==ELateral::Heading;
    if (Key==TEXT("LNAV")) return Lateral==ELateral::Route;
    if (Key==TEXT("VOR LOC")) return (ArmedLateral && !ArmedVertical) || (Lateral==ELateral::Localizer && Vertical!=EVertical::Approach && Vertical!=EVertical::Flare && !ArmedVertical);
    if (Key==TEXT("APP")) return ArmedVertical || Vertical==EVertical::Approach || Vertical==EVertical::Flare;
    if (Key==TEXT("ALT HLD")) return Vertical==EVertical::Hold;
    if (Key==TEXT("VNAV")) return Vertical==EVertical::Route;
    if (Key==TEXT("V/S")) return Vertical==EVertical::VerticalSpeed;
    if (Key==TEXT("LVL CHG")) return Vertical==EVertical::LevelChange;
    if (Key==TEXT("SPEED")) return Thrust==EThrust::Speed;
    return Key==TEXT("N1") && Thrust==EThrust::N1;
}
