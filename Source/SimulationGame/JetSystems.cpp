#include "Airliner.h"
#include "OverheadLayout.h"
#include "GameFramework/HUD.h"

bool AAirliner::Ready() const
{
    return !Fault[0] && !Fault[1] && Requested[0] && Requested[1] && State.running[0] && State.running[1];
}

// Keys 1 and 2: the ground crew does the whole start, or the fuel is cut.
void AAirliner::ToggleEngine(int Index)
{
    PanelOpen = true;
    if (Requested[Index])
    {
        Requested[Index] = Assisted[Index] = false;
        Guided = Accelerated = false;
    }
    else if (!Fault[Index] && BusPowered() && Controls.throttle<.01 && State.fuelKg>0 && !FirePulled[Index*2] &&
        Whole(Index ? TEXT("START 2") : TEXT("START 1")) && Whole(TEXT("IGNITION")))
    {
        Requested[Index] = Assisted[Index] = true;
        for (const TCHAR* Unit : {TEXT("IRS L"),TEXT("IRS R")}) if (!Setting(Unit)) SetSetting(Unit,2);
        for (const TCHAR* Pump : {TEXT("FUEL L AFT"),TEXT("FUEL L FWD"),TEXT("FUEL R FWD"),TEXT("FUEL R AFT")}) SetSetting(Pump,1);
    }
}

// The start lever itself: fuel and spark, whether or not the starter turns.
void AAirliner::MoveStartLever(int32 Side)
{
    Requested[Side] = !Requested[Side];
    Assisted[Side] = false;
    const double N2 = State.n2[Side];
    if (!Requested[Side])
    {
        Guided = Accelerated = false;
        ClickFeedback = TEXT("Start lever CUTOFF");
    }
    else if (State.running[Side]) ClickFeedback = TEXT("Start lever IDLE");
    else if (Fault[Side]) ClickFeedback = TEXT("Start lever IDLE   The engine has failed");
    else if (!Cranking[Side]) ClickFeedback = TEXT("Start lever IDLE, but the starter is not turning");
    else if (N2<20)
    {
        Early[Side] = true;
        ClickFeedback = FString::Printf(TEXT("Fuel at N2 %.0f%%: too early, watch the EGT"),N2);
    }
    else ClickFeedback = FString::Printf(TEXT("Start lever IDLE at N2 %.0f%%"),N2);
}

// The left igniters need alternating current, the right ones also work from the battery.
bool AAirliner::Sparking(int32 Side) const
{
    if (!Whole(TEXT("IGNITION"))) return false;
    const int32 Selected = Setting(TEXT("IGNITION"));
    return (Selected<2 && TransferBus(Side)) || (Selected>0 && Power.Live[FJetElectrics::StandbyAc]);
}

void AAirliner::UpdateStart(int32 I,double Seconds)
{
    const FName Knob = I ? TEXT("START 2") : TEXT("START 1");
    const bool Running = State.running[I]!=0;
    if (Assisted[I]) Cranking[I] = Requested[I] && !Running && BusPowered();
    else
    {
        // A solenoid holds the switch at GRD until the engine turns by itself, or the air or current goes.
        const bool Turn = Setting(Knob)==0 && !Running && State.n2[I]<56 && DuctPressure(I) && Fed(Knob);
        if (Setting(Knob)==0 && !Turn) SetSetting(Knob,1);
        Cranking[I] = Turn;
    }
    if (Running && Assisted[I])
    {
        Assisted[I] = false;
        Power.Select(I,I ? FJetElectrics::Idg2 : FJetElectrics::Idg1);
    }
    // Without its pumps an engine still draws fuel from its own wing tank, but not in thin air.
    const bool Pumped[2] = {
        SwitchOn(TEXT("FUEL L FWD")) || SwitchOn(TEXT("FUEL L AFT")) || SwitchOn(TEXT("CTR PUMP L")),
        SwitchOn(TEXT("FUEL R FWD")) || SwitchOn(TEXT("FUEL R AFT")) || SwitchOn(TEXT("CTR PUMP R"))};
    const bool Fuel = State.fuelKg>0 && !FirePulled[I*2] && (Pumped[I] || (Setting(TEXT("CROSSFEED")) && Pumped[1-I]) || State.height<9100);
    if (Fault[I]) Requested[I] = false;
    if (!Requested[I]) FuelCut[I] = Early[I] = false;
    const bool Lit = Requested[I] && Fuel && !FuelCut[I] && (Running || Assisted[I] || Sparking(I));
    Controls.engineOn[I] = Lit;
    // Alight, the engine helps itself up to idle after the starter has let go.
    Controls.crank[I] = Running || Cranking[I] || (Lit && State.n2[I]>50) ? 2 : 0;
    const bool Guarded = Setting(I ? TEXT("EEC 2") : TEXT("EEC 1"))>0;
    // Fuel that does not light within fifteen seconds is shut off again.
    Unlit[I] = Requested[I] && Fuel && !Lit && Cranking[I] && !FuelCut[I] ? Unlit[I]+Seconds : 0;
    if (Unlit[I]>15 && Guarded) FuelCut[I] = true;
    // Fuel before there is air enough to carry the heat away.
    const bool Hot = Early[I] && Lit && !Running && State.n2[I]>15;
    StartHeat[I] = FMath::Max(0.,StartHeat[I]+Seconds*(Hot ? 55. : -30.));
    if (Running) Early[I] = false;
    if (StartHeat[I]>0 && State.exhaustC[I]+StartHeat[I]>725)
    {
        if (Guarded) FuelCut[I] = true;
        else if (StartHeat[I]>560) FailEngine(I);
    }
}

void AAirliner::OperateFire(int32 Unit,int32 Direction)
{
    if (!Direction)
    {
        FirePulled[Unit] = !FirePulled[Unit];
        if (!FirePulled[Unit]) { ClickFeedback = TEXT("Fire switch in"); return; }
        Silenced = true;
        if (Unit==1) { ApuStarted = false; ApuCooling = 0; SetSetting(TEXT("APU START"),0); }
        else { Guidance.Disengage(); Assisted[Unit/2] = false; }
        ClickFeedback = Unit==1 ? TEXT("APU shut down   Wheel: discharge the bottle") : TEXT("Fuel, hydraulics, bleed and generator shut   Wheel: discharge a bottle");
        Electrify();
        return;
    }
    if (!FirePulled[Unit]) { ClickFeedback = TEXT("Locked   Click to pull it first"); return; }
    if (!Power.Live[FJetElectrics::Hot]) { ClickFeedback = TEXT("No battery power for the squib"); return; }
    // Turned left or right for that bottle; both reach either engine.
    const int32 Bottle = Unit==1 ? 1 : Direction<0 ? 0 : 2;
    if (BottleUsed[Bottle]) { ClickFeedback = TEXT("That bottle is empty"); return; }
    BottleUsed[Bottle] = true;
    if (Unit!=1) Burning[Unit/2] = false;
    ClickFeedback = Unit==1 ? TEXT("APU bottle discharged") : Bottle ? TEXT("Right bottle discharged") : TEXT("Left bottle discharged");
}

void AAirliner::Electrify(double Seconds)
{
    using E = FJetElectrics;
    E::FInput In;
    for (int32 I=0; I<2; ++I)
        In.Ready[E::Idg1+I] = State.running[I] && State.n2[I]>52 && !DriveGone[I] && !FirePulled[I*2] && Whole(I ? TEXT("GEN 2") : TEXT("GEN 1"));
    In.Ready[E::Apu] = ApuReady() && Whole(TEXT("APU GEN 1"));
    In.Ready[E::Ground] = Parked && Whole(TEXT("GRD PWR"));
    In.Air = !State.onGround;
    In.Battery = Battery;
    In.Tie = Setting(TEXT("BUS TIE"))>0 && Whole(TEXT("BUS TIE"));
    In.Utility = Setting(TEXT("CAB UTIL"))>0;
    In.Standby = Whole(TEXT("STBY PWR")) ? Setting(TEXT("STBY PWR")) : 1;
    In.Cranking = ApuStarted && ApuSpool<.5 ? 340 : 0;
    // What always runs: computers, valves, displays, galleys.
    const double Base[E::Buses] = {14,14,22,58,3,14,16,14,14,2,.3};
    for (int32 I=0; I<E::Buses; ++I) In.Amps[I] = Base[I];
    if (!Setting(TEXT("PASS SEAT"))) In.Amps[E::Main] -= 14;
    for (const FDeckBreaker& Breaker : DeckBreakers)
        if (Breaker.Buses && Breaker.Feeds[0] && Whole(Breaker.Feeds[0]) && Setting(Breaker.Feeds[0])>0)
            for (int32 I=0; I<E::Buses; ++I) if (Breaker.Buses>>I & 1) { In.Amps[I] += Breaker.Amps*.3; break; }
    Power.Step(In,Seconds);
}

// What a pilot would do next to bring a cold aircraft to life.
FString AAirliner::StartStep() const
{
    using E = FJetElectrics;
    if (!Battery) return TEXT("BATTERY switch on (overhead, electrical)");
    if (!Power.Ac())
    {
        if (ApuReady()) return TEXT("APU GEN switches on");
        if (ApuStarted) return FString::Printf(TEXT("APU starting %.0f%%"),ApuSpool*100);
        return TEXT("GRD POWER on, or APU to START");
    }
    if (!SwitchOn(TEXT("FUEL L FWD")) || !SwitchOn(TEXT("FUEL R FWD"))) return TEXT("Fuel pumps on");
    if (!Setting(TEXT("IRS L")) || !Setting(TEXT("IRS R"))) return TEXT("IRS selectors to NAV (behind the overhead)");
    for (int32 I : {1,0})
    {
        if (State.running[I]) continue;
        const TCHAR* N = I ? TEXT("2") : TEXT("1");
        if (Fault[I]) return FString::Printf(TEXT("Engine %s has failed: P for ground service"),N);
        if (FuelCut[I]) return FString::Printf(TEXT("Start %s aborted: start lever to CUTOFF"),N);
        if (!Cranking[I])
        {
            if (!DuctPressure(I)) return TEXT("APU BLEED on, isolation valve AUTO");
            if (PackRunning(0) || PackRunning(1)) return TEXT("Both PACK switches off");
            return FString::Printf(TEXT("ENGINE START %s to GRD (wheel down)"),N);
        }
        if (!Requested[I]) return State.n2[I]<22 ? FString::Printf(TEXT("Engine %s motoring, N2 %.0f%%"),N,State.n2[I]) :
            FString::Printf(TEXT("Start lever %s to IDLE"),N);
        return FString::Printf(TEXT("Engine %s lighting up, N2 %.0f%%"),N,State.n2[I]);
    }
    for (int32 I=0; I<2; ++I) if (Power.Feed[I]!=E::Idg1+I) return FString::Printf(TEXT("GEN %d on"),I+1);
    if (!Setting(TEXT("PACK L")) || !Setting(TEXT("PACK R"))) return TEXT("PACK switches AUTO");
    if (!SwitchOn(TEXT("PROBE A")) || !SwitchOn(TEXT("PROBE B"))) return TEXT("Probe heat on");
    if (SwitchOn(TEXT("APU BLEED")) || Setting(TEXT("APU START"))) return TEXT("APU BLEED off, then APU off");
    return IrsAlign[0]<1 ? TEXT("IRS aligning: do not move") : TEXT("Ready to taxi");
}

void AAirliner::FailEngine(int Index)
{
    Fault[Index] = Burning[Index] = true;
    Requested[Index] = Assisted[Index] = false;
    Guided = Accelerated = false;
}

void AAirliner::Service()
{
    if (!PanelOpen || !Parked || !State.onGround || State.groundKnots>=.5 ||
        Requested[0] || Requested[1] || State.running[0] || State.running[1]) return;
    Power.Charge = 100;
    for (int32 I=0; I<3; ++I) FirePulled[I] = BottleUsed[I] = false;
    DriveGone[0] = DriveGone[1] = PassOxygen = false;
    Fault[0] = Fault[1] = Burning[0] = Burning[1] = false;
}

void AAirliner::UpdatePower()
{
    for (auto It=Springs.CreateIterator(); It; ++It)
        if (FlightSeconds>It.Value()) { SetSetting(It.Key(),1); It.RemoveCurrent(); }
    // Bus loads change slowly beside the flight model.
    ElectricDue += FlightDelta;
    if (ElectricDue>.1) { Electrify(ElectricDue); ElectricDue = 0; }
    if (!Power.Live[FJetElectrics::BatteryBus]) ApuStarted = false;
    // Switched off, it cools for a minute before it stops.
    if (ApuCooling>0 && (ApuCooling -= FlightDelta)<=0) ApuStarted = false;
    ApuSpool = FMath::Clamp(ApuSpool+FlightDelta*(ApuStarted ? .03 : -.06),0.,1.);
    Restowing = Controls.reverse>0 ? 10 : FMath::Max(0.,Restowing-FlightDelta);
    HighestAltitude = State.onGround ? 0 : FMath::Max(HighestAltitude,State.height/.3048);
    if ((CabinAltitude>14000 || Setting(TEXT("PASS OXY"))) && Power.Live[FJetElectrics::BatteryBus]) PassOxygen = true;
    // Exhaust peaks while the APU accelerates, then settles.
    const double Exhaust = ApuStarted && ApuSpool<.95 ? 680 : ApuStarted ? 390 : State.totalAirC;
    ApuExhaust += (Exhaust-ApuExhaust)*.25*FlightDelta;
    FuelTemperature += (State.totalAirC-FuelTemperature)*.002*FlightDelta;
    const double Altitude = FMath::Max(0.,(State.height-3.3)/.3048);
    const bool Packs = PackRunning(0) || PackRunning(1);
    if (Setting(TEXT("PRESS MODE"))!=2 && !Fed(TEXT("PRESS AUTO")))
    {
        // The controller is dead and the valve stays where it was; the cabin leaks toward what that gives.
        CabinAltitude += FMath::Clamp((Packs ? Altitude*FMath::Min(1.,OutflowValve*1.6) : Altitude)-CabinAltitude,-25.,25.)*FlightDelta;
    }
    else if (Setting(TEXT("PRESS MODE"))!=2)
    {
        // Automatic schedules 8000 ft of cabin at cruise, down to the landing field.
        const double Scheduled = Altitude*FMath::Min(1.,8000./FMath::Max(FlightAltitude,8000.));
        const double Wanted = !BusPowered() || !Packs ? Altitude :
            FMath::Clamp(Scheduled,FMath::Min(Altitude,LandAltitude),Altitude);
        OutflowValve += ((State.onGround ? 1. : Wanted<Altitude ? .25 : .6)-OutflowValve)*FlightDelta;
        CabinAltitude += FMath::Clamp(Wanted-CabinAltitude,-8.,8.)*FlightDelta;
    }
    else
    {
        // Manual: the open fraction of the valve sets how far the cabin follows outside.
        const double Wanted = Packs ? Altitude*OutflowValve : Altitude;
        CabinAltitude += FMath::Clamp(Wanted-CabinAltitude,-25.,25.)*FlightDelta;
    }
    const double Selected[] = {18,19.5,21,23,25};
    const bool Recirculating = SwitchOn(TEXT("RECIRC L")) || SwitchOn(TEXT("RECIRC R"));
    const double Rate = Packs ? (Setting(TEXT("PACK L"))==2 || Setting(TEXT("PACK R"))==2 ? .06 :
        Recirculating ? .025 : .018) : .025;
    CabinTemperature += ((Packs ? Selected[FMath::Clamp(Setting(TEXT("TEMP")),0,4)] : Controls.temperatureC)
        -CabinTemperature)*Rate*FlightDelta;
    for (int32 I=0; I<2; ++I) UpdateStart(I,FlightDelta);
    if (!Requested[0] && !Requested[1]) Controls.throttle = Controls.reverse = 0;
}

void AAirliner::DrawSystems(AHUD& Hud,float Width) const
{
    const FLinearColor Background(.005f,.017f,.034f,.94f);
    const FLinearColor Cyan(.15f,.84f,1);
    const float X = Width-363;
    const TCHAR* Names[] = {TEXT("-"),TEXT("GEN 1"),TEXT("GEN 2"),TEXT("APU"),TEXT("GROUND")};
    const FString Source = Power.Ac() ? Power.Feed[0]==Power.Feed[1] ? FString(Names[Power.Feed[0]]) :
        FString::Printf(TEXT("%s | %s"),Names[Power.Feed[0]],Names[Power.Feed[1]]) : FString(BusPowered() ? TEXT("BATTERY") : TEXT("BUS OFF"));
    Hud.DrawRect(Background,X,107,343,PanelOpen ? 136 : 30);
    Hud.DrawText(FString::Printf(TEXT("M   B738      %s     %s"),*Source,
        Fault[0] && Fault[1] ? TEXT("DUAL FAILURE") : Fault[0] ? TEXT("LEFT FAILURE") :
        Fault[1] ? TEXT("RIGHT FAILURE") : Ready() ? TEXT("NORMAL") : TEXT("CHECK ENGINES")),
        Ready() ? Cyan : FLinearColor::Yellow,X+10,115);
    if (!PanelOpen) return;
    Hud.DrawText(FString::Printf(TEXT("I   Battery %s     %.0f%%  %+.0f A     Fuel %.0f kg"),
        Battery ? TEXT("ON") : TEXT("OFF"),Power.Charge,Power.BatteryAmps,State.fuelKg),FLinearColor::White,X+10,133);
    for (int I=0; I<2; ++I)
    {
        const auto Mode = Fault[I] ? TEXT("FAILED") : State.running[I] ? TEXT("RUN") :
            FuelCut[I] ? TEXT("ABORT") : Cranking[I] || Requested[I] ? TEXT("START") : TEXT("OFF");
        Hud.DrawText(FString::Printf(TEXT("%d   %s   %s     N2 %.0f%%     Thrust %.0f lbf"),
            I+1,I ? TEXT("R") : TEXT("L"),Mode,State.n2[I],State.thrustLbs[I]),
            Fault[I] ? FLinearColor::Yellow : FLinearColor::White,X+10,151+18*I);
    }
    Hud.DrawText(TEXT("1 / 2   Start or cut engine     7 / 8   Fail L / R"),Cyan,X+10,187);
    Hud.DrawText(TEXT("P   Repair parked with both engines off"),Cyan,X+10,205);
    const bool Cruising = !State.onGround && Ready();
    Hud.DrawText(Fault[0] || Fault[1] ? FString(TEXT("Engine failure    /    Ground service required")) :
        Cruising ? FString(TEXT("Generators online")) : TEXT("Next:  ")+StartStep(),
        Ready() ? Cyan : FLinearColor::Yellow,X+10,223);
}
