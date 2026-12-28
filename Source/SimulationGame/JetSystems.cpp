#include "Airliner.h"
#include "GameFramework/HUD.h"

bool AAirliner::BusPowered() const
{
    return (Battery && Charge>0) || GeneratorOnline(0) || GeneratorOnline(1) || ApuPower() || GroundPower();
}

bool AAirliner::Ready() const
{
    return !Fault[0] && !Fault[1] && Requested[0] && Requested[1] && State.running[0] && State.running[1];
}

void AAirliner::ToggleEngine(int Index)
{
    PanelOpen = true;
    if (Requested[Index])
    {
        Requested[Index] = false;
        Guided = Accelerated = false;
    }
    else if (!Fault[Index] && BusPowered() && Controls.throttle<.01 && State.fuelKg>0 &&
        Fed(Index ? TEXT("START 2") : TEXT("START 1")) && Fed(TEXT("IGNITION")))
        Requested[Index] = true;
}

void AAirliner::FailEngine(int Index)
{
    if (!PanelOpen) return;
    Fault[Index] = Burning[Index] = true;
    Requested[Index] = false;
    Guided = Accelerated = false;
}

void AAirliner::Service()
{
    if (!PanelOpen || !Parked || !State.onGround || State.groundKnots>=.5 ||
        Requested[0] || Requested[1] || State.running[0] || State.running[1]) return;
    Charge = 100;
    Fault[0] = Fault[1] = Burning[0] = Burning[1] = false;
}

void AAirliner::UpdatePower()
{
    // One simplified electrical bus. Either engine generator can support both starters.
    const bool Generator = GeneratorOnline(0) || GeneratorOnline(1) || ApuPower() || GroundPower();
    ApuSpool = FMath::Clamp(ApuSpool+FlightDelta*(ApuStarted && BusPowered() ? .06 : -.1),0.,1.);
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
    // Ground start springs back once the engine is running or the start is abandoned.
    for (int I=0; I<2; ++I)
    {
        const FName Knob = I ? TEXT("START 2") : TEXT("START 1");
        if (Setting(Knob)==0 && (State.running[I] || !Requested[I])) SetSetting(Knob,1);
    }
    const int Starters = int(Requested[0] && !State.running[0])+int(Requested[1] && !State.running[1]);
    if (Battery)
        Charge = FMath::Clamp(Charge+FlightDelta*(Generator ? .45 : -.05-.34*Starters),0.,100.);
    for (int I=0; I<2; ++I)
    {
        const bool Own[2] = {
            SwitchOn(TEXT("FUEL L FWD")) || SwitchOn(TEXT("FUEL L AFT")) || SwitchOn(TEXT("CTR PUMP L")),
            SwitchOn(TEXT("FUEL R FWD")) || SwitchOn(TEXT("FUEL R AFT")) || SwitchOn(TEXT("CTR PUMP R"))};
        // With crossfeed open either tank's pumps supply both engines.
        const bool Fuel = Own[I] || (SwitchOn(TEXT("CROSSFEED")) && Own[1-I]);
        if (!Fuel || State.fuelKg<=0 || Fault[I] || (!State.running[I] && !BusPowered())) Requested[I] = false;
        Controls.engineOn[I] = Requested[I];
    }
    if (!Requested[0] && !Requested[1]) Controls.throttle = Controls.reverse = 0;
}

void AAirliner::DrawSystems(AHUD& Hud,float Width) const
{
    const FLinearColor Background(.005f,.017f,.034f,.94f);
    const FLinearColor Cyan(.15f,.84f,1);
    const float X = Width-363;
    const auto Source = GeneratorOnline(0) && GeneratorOnline(1) ? TEXT("GEN 1 + 2") :
        GeneratorOnline(0) ? TEXT("GEN 1") : GeneratorOnline(1) ? TEXT("GEN 2") :
        ApuPower() ? TEXT("APU") :
        GroundPower() ? TEXT("GROUND") : BusPowered() ? TEXT("BATTERY") : TEXT("BUS OFF");
    Hud.DrawRect(Background,X,107,343,PanelOpen ? 136 : 30);
    Hud.DrawText(FString::Printf(TEXT("M   B738      %s     %s"),Source,
        Fault[0] && Fault[1] ? TEXT("DUAL FAILURE") : Fault[0] ? TEXT("LEFT FAILURE") :
        Fault[1] ? TEXT("RIGHT FAILURE") : Ready() ? TEXT("NORMAL") : TEXT("CHECK ENGINES")),
        Ready() ? Cyan : FLinearColor::Yellow,X+10,115);
    if (!PanelOpen) return;
    Hud.DrawText(FString::Printf(TEXT("I   Battery %s     %.0f%%     Fuel %.0f kg"),
        Battery ? TEXT("ON") : TEXT("OFF"),Charge,State.fuelKg),FLinearColor::White,X+10,133);
    for (int I=0; I<2; ++I)
    {
        const auto Mode = Fault[I] ? TEXT("FAILED") : !Requested[I] ? TEXT("OFF") :
            State.running[I] ? TEXT("RUN") : TEXT("START");
        Hud.DrawText(FString::Printf(TEXT("%d   %s   %s     N2 %.0f%%     Thrust %.0f lbf"),
            I+1,I ? TEXT("R") : TEXT("L"),Mode,State.n2[I],State.thrustLbs[I]),
            Fault[I] ? FLinearColor::Yellow : FLinearColor::White,X+10,151+18*I);
    }
    Hud.DrawText(TEXT("1 / 2   Start or cut engine     7 / 8   Fail L / R"),Cyan,X+10,187);
    Hud.DrawText(TEXT("P   Repair parked with both engines off"),Cyan,X+10,205);
    Hud.DrawText(Fault[0] || Fault[1] ? TEXT("Engine failure    /    Ground service required") :
        !BusPowered() ? TEXT("Switch battery on or service the aircraft") :
        Ready() ? TEXT("Generators online") : TEXT("Start at idle and wait for RUN"),
        Ready() ? Cyan : FLinearColor::Yellow,X+10,223);
}
