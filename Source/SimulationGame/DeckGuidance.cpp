#include "DeckGuidance.h"
#include "Handling.h"

void FDeckGuidance::Disengage()
{
    Channel = 0;
    Cws = false;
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
        if (Channel==Desired && Cws==UseCws) Disengage();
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
    else if (Key==TEXT("HDG SEL")) Lateral = ELateral::Heading;
    else if (Key==TEXT("LNAV") && Fmc.Active.Legs.IsValidIndex(Fmc.Leg)) Lateral = ELateral::Route;
    else if (Key==TEXT("VOR LOC")) Lateral = ELateral::Localizer;
    else if (Key==TEXT("APP"))
    {
        Lateral = ELateral::Localizer;
        Vertical = EVertical::Approach;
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
    if (State.onGround || !State.running[0] || !State.running[1])
    {
        if (Engaged()) Disengage();
        return;
    }
    if (!Engaged() && !Director[0] && !Director[1] && Thrust==EThrust::Manual) return;
    const double Feet = (State.height-3.3)/.3048;
    // Thrust that holds a speed on a climb given in m/s.
    const auto Power = [&State](double Knots,double Climb) { return Handling::Throttle(Knots,State.flaps,State.gear,State.massKg,Climb); };
    if (Lateral==ELateral::Route && !Fmc.Active.Legs.IsValidIndex(Fmc.Leg))
    {
        Lateral = ELateral::Heading;
        Heading = FMath::RoundToInt32(State.heading)%360;
    }
    double Track = Heading;
    if (Lateral==ELateral::Route) Track = Fmc.Bearing(State,Fmc.Active.Legs[Fmc.Leg]);
    if (Lateral==ELateral::Localizer)
        Track = -FMath::RadiansToDegrees(FMath::Atan2(State.east,520.));
    if (Lateral!=ELateral::Roll)
        TargetBank = FMath::Clamp(FRotator::NormalizeAxis(Track-State.track)*1.6,-25.,25.);

    double Goal = Vertical==EVertical::Route ? Fmc.Active.CruiseFeet : Altitude;
    if (Vertical==EVertical::Approach) Goal = FMath::Max(0.,(430-State.north)*.056/.3048);
    if (Vertical==EVertical::Hold) Goal = HoldFeet;
    const double Error = Goal-Feet;
    if (Vertical!=EVertical::Pitch)
    {
        const double Limit = Vertical==EVertical::VerticalSpeed ? FMath::Abs(VerticalSpeed) : 1800.;
        const double Rate = Vertical==EVertical::VerticalSpeed && FMath::Abs(Error)>200 ?
            VerticalSpeed : FMath::Clamp(Error*5.,-Limit,Limit);
        const double Airspeed = Vertical==EVertical::Route ? Fmc.Active.CruiseKnots : Speed;
        TargetPitch = FMath::Clamp(Handling::Attitude(State.knots,State.flaps,State.massKg)+Rate*.003+(Rate-State.climbFpm)*.003-(Airspeed-State.knots)*.02,-6.,14.);
        if (FMath::Abs(Error)<25 && Vertical!=EVertical::Approach)
        {
            HoldFeet = Goal;
            Vertical = EVertical::Hold;
        }
        if (AutoThrottle && (Thrust==EThrust::Speed || Vertical==EVertical::Route || Vertical==EVertical::LevelChange))
            Controls.throttle = FMath::Clamp(Power(Airspeed,Rate*.00508)+(Airspeed-State.knots)*.03,0.,1.);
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
    default: return TEXT("PITCH");
    }
}

bool FDeckGuidance::Lit(const FString& Key) const
{
    if (Key==TEXT("FD L")) return Director[0];
    if (Key==TEXT("FD R")) return Director[1];
    if (Key==TEXT("A/T")) return AutoThrottle;
    if (Key==TEXT("CMD A")) return Channel==1 && !Cws;
    if (Key==TEXT("CMD B")) return Channel==2 && !Cws;
    if (Key==TEXT("CWS A")) return Channel==1 && Cws;
    if (Key==TEXT("CWS B")) return Channel==2 && Cws;
    if (Key==TEXT("HDG SEL")) return Lateral==ELateral::Heading;
    if (Key==TEXT("LNAV")) return Lateral==ELateral::Route;
    if (Key==TEXT("VOR LOC")) return Lateral==ELateral::Localizer;
    if (Key==TEXT("APP")) return Vertical==EVertical::Approach;
    if (Key==TEXT("ALT HLD")) return Vertical==EVertical::Hold;
    if (Key==TEXT("VNAV")) return Vertical==EVertical::Route;
    if (Key==TEXT("V/S")) return Vertical==EVertical::VerticalSpeed;
    if (Key==TEXT("LVL CHG")) return Vertical==EVertical::LevelChange;
    if (Key==TEXT("SPEED")) return Thrust==EThrust::Speed;
    return Key==TEXT("N1") && Thrust==EThrust::N1;
}
