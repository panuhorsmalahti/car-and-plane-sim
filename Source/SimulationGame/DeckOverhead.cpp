#include "Airliner.h"
#include "SimGameMode.h"
#include "OverheadLayout.h"
#include "VehicleArt.h"
#include "Lamps.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/TextRenderComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "ProceduralMeshComponent.h"

namespace
{
    // Moving parts are modelled in the overhead panel's frame.
    const FVector OverheadNormal = DeckPanels[0].Normal;

    const FOverheadControl* FindOverhead(FName Key)
    {
        for (const auto& Control : OverheadControls)
            if (Key==Control.Name) return &Control;
        return nullptr;
    }

    // Pointer angle clockwise from panel-up, matching the printed detents.
    float DetentAngle(int32 Index,int32 Count)
    {
        const float Spread = Count==2 ? 45.f : FMath::Min(150.f,50.f*(Count-1));
        return -Spread*.5f+Spread*Index/(Count-1);
    }

    // Sprung switches that put a source on a transfer bus, or take it off.
    struct FGeneratorSwitch { const TCHAR* Name; FJetElectrics::ESource Unit; int32 Side; };
    const FGeneratorSwitch GeneratorSwitches[] = {{TEXT("GEN 1"),FJetElectrics::Idg1,0},{TEXT("GEN 2"),FJetElectrics::Idg2,1},
        {TEXT("APU GEN 1"),FJetElectrics::Apu,0},{TEXT("APU GEN 2"),FJetElectrics::Apu,1},{TEXT("GRD PWR"),FJetElectrics::Ground,0}};

    double AmbientPsi(double Feet)
    {
        return 14.696*FMath::Pow(1.-6.8756e-6*FMath::Clamp(Feet,0.,60000.),5.2559);
    }
}

int32 AAirliner::Setting(FName Key) const
{
    if (Key==TEXT("BATTERY")) return Battery;
    if (Key==TEXT("PANEL LT")) return PanelLights;
    if (const int32* Position = Settings.Find(Key)) return *Position;
    const auto* Control = FindOverhead(Key);
    return Control ? Control->Default : 0;
}

void AAirliner::SetSetting(FName Key,int32 Position)
{
    if (Key==TEXT("BATTERY")) Battery = Position!=0;
    else if (Key==TEXT("PANEL LT")) PanelLights = Position!=0;
    else Settings.Add(Key,Position);
}

namespace
{
    const TMultiMap<FName,const FDeckBreaker*>& Supplies()
    {
        static const TMultiMap<FName,const FDeckBreaker*> Sources = []
        {
            TMultiMap<FName,const FDeckBreaker*> Map;
            for (const auto& Breaker : DeckBreakers)
                for (const TCHAR* Load : Breaker.Feeds) if (Load) Map.Add(Load,&Breaker);
            return Map;
        }();
        return Sources;
    }
}

bool AAirliner::Whole(FName Key) const
{
    for (auto It=Supplies().CreateConstKeyIterator(Key); It; ++It)
        if (const int32* In = Settings.Find(It.Value()->Name); In && !*In) return false;
    return true;
}

bool AAirliner::Fed(FName Key) const
{
    for (auto It=Supplies().CreateConstKeyIterator(Key); It; ++It)
        if (!Power.On(It.Value()->Buses)) return false;
    return Whole(Key);
}

bool AAirliner::SwitchOn(FName Key) const { return Setting(Key)>0 && Fed(Key); }

bool AAirliner::GeneratorOnline(int32 Side) const { return Power.Feed[Side]==FJetElectrics::Idg1+Side; }
bool AAirliner::ApuReady() const { return ApuSpool>.95 && Setting(TEXT("APU START"))>0 && !FirePulled[1]; }
bool AAirliner::ApuPower() const { return Power.Feed[0]==FJetElectrics::Apu || Power.Feed[1]==FJetElectrics::Apu; }
bool AAirliner::GroundPower() const { return Power.Feed[0]==FJetElectrics::Ground || Power.Feed[1]==FJetElectrics::Ground; }

bool AAirliner::HydraulicPower(int32 Side) const
{
    // Electric pump A is fed from the right bus and pump B from the left.
    return (State.running[Side] && !FirePulled[Side*2] && SwitchOn(Side ? TEXT("ENG HYD 2") : TEXT("ENG HYD 1"))) ||
        (SwitchOn(Side ? TEXT("ELEC HYD B") : TEXT("ELEC HYD A")));
}

bool AAirliner::IsolationOpen() const
{
    const int32 Valve = Fed(TEXT("ISOLATION")) ? Setting(TEXT("ISOLATION")) : 0;
    // Automatic opens it as soon as a pack or an engine bleed is switched off.
    return Valve==2 || (Valve==1 && (!SwitchOn(TEXT("PACK L")) || !SwitchOn(TEXT("PACK R")) ||
        !SwitchOn(TEXT("BLEED 1")) || !SwitchOn(TEXT("BLEED 2"))));
}

bool AAirliner::DuctPressure(int32 Side) const
{
    // The APU and the ground air cart both feed the left duct.
    auto Source = [this](int32 Duct)
    {
        const bool Engine = State.running[Duct] && !FirePulled[Duct*2] && SwitchOn(Duct ? TEXT("BLEED 2") : TEXT("BLEED 1"));
        return Engine || (!Duct && ((ApuReady() && SwitchOn(TEXT("APU BLEED"))) || GroundPower()));
    };
    return Source(Side) || (IsolationOpen() && Source(1-Side));
}

bool AAirliner::PackRunning(int32 Side) const
{
    return SwitchOn(Side ? TEXT("PACK R") : TEXT("PACK L")) && DuctPressure(Side);
}

int32 AAirliner::AntiIceCount() const
{
    return int32(SwitchOn(TEXT("ENG ICE 1")) && State.running[0])+
        int32(SwitchOn(TEXT("ENG ICE 2")) && State.running[1])+
        int32(SwitchOn(TEXT("WING ICE")) && DuctPressure(0));
}

bool AAirliner::LampOn(FName Key) const
{
    // The flow indicator on the oxygen box is moved by the gas itself.
    for (int32 I=0;I<2;++I) if (Key==(I ? TEXT("OXY FLOWS R") : TEXT("OXY FLOWS L")))
        return OxygenPsi>0 && (OxygenTest*(I ? 1 : -1)>0 || (MaskOn(I) && (Setting(I ? TEXT("OXY FLOW R") : TEXT("OXY FLOW L"))>0 || FMath::Fmod(FlightSeconds,3.6)<1.5)));
    if (!BusPowered() || !Fed(Key)) return false;
    // The lights test position illuminates every annunciator.
    if (Setting(TEXT("LAMP TEST"))==0 && Fed(TEXT("LAMP TEST"))) return true;
    if (bool Lit; PanelLamp(Key,Lit)) return Lit;
    auto Is = [&Key](const TCHAR* Name) { return Key==Name; };
    if (Is(TEXT("LOW PRESS A"))) return !SwitchOn(TEXT("FLT CTRL A")) || !HydraulicPower(0);
    if (Is(TEXT("LOW PRESS B"))) return !SwitchOn(TEXT("FLT CTRL B")) || !HydraulicPower(1);
    if (Is(TEXT("YAW DAMPER OFF"))) return !SwitchOn(TEXT("YAW DAMPER"));
    if (Is(TEXT("CROSSFEED VALVE"))) return SwitchOn(TEXT("CROSSFEED"));
    for (const TCHAR* Pump : {TEXT("CTR PUMP L"),TEXT("FUEL L AFT"),TEXT("FUEL L FWD"),
        TEXT("CTR PUMP R"),TEXT("FUEL R AFT"),TEXT("FUEL R FWD")})
        if (Key==FName(*(FString(Pump)+TEXT(" LOW"))))
        {
            // Centre pump lights only show while the pump is selected on.
            if (FString(Pump).StartsWith(TEXT("CTR"))) return Setting(Pump) && !Fed(Pump);
            return !SwitchOn(Pump);
        }
    if (Is(TEXT("BAT DISCHARGE"))) return Power.Discharging;
    if (Is(TEXT("STBY PWR OFF"))) return !Power.Live[FJetElectrics::StandbyAc] || !Power.Live[FJetElectrics::StandbyDc] || !Power.Live[FJetElectrics::BatteryBus];
    if (Is(TEXT("GRD POWER AVAIL"))) return Parked;
    if (Is(TEXT("TRANSFER BUS 1"))) return !TransferBus(0);
    if (Is(TEXT("TRANSFER BUS 2"))) return !TransferBus(1);
    if (Is(TEXT("SOURCE OFF 1"))) return Power.Chosen[0]==FJetElectrics::None;
    if (Is(TEXT("SOURCE OFF 2"))) return Power.Chosen[1]==FJetElectrics::None;
    if (Is(TEXT("DRIVE 1"))) return !State.running[0] || DriveGone[0];
    if (Is(TEXT("DRIVE 2"))) return !State.running[1] || DriveGone[1];
    // On the ground any dead rectifier shows; in the air only what leaves one too few.
    if (Is(TEXT("TR UNIT"))) return Power.Ac() && (State.onGround ? !Power.Rectifier[0] || !Power.Rectifier[1] : !Power.Rectifier[0]);
    if (Is(TEXT("ELEC FAULT"))) return State.onGround && Power.Ac() && (!Power.Live[FJetElectrics::Dc1] || Power.Inverting() || !Power.Live[FJetElectrics::StandbyDc]);
    if (Is(TEXT("LE TRANSIT"))) return FlightSeconds<SlatsUntil || FMath::Abs(State.flaps-Controls.flaps)>.02;
    if (Is(TEXT("LE EXT"))) return FlightSeconds<SlatsUntil || (Handling::FlapDegrees(State.flaps)>0 && Handling::FlapDegrees(State.flaps)<10);
    if (Is(TEXT("LE FULL"))) return FlightSeconds<SlatsUntil || Handling::FlapDegrees(State.flaps)>=10;
    if (Is(TEXT("GEAR L")) || Is(TEXT("GEAR N")) || Is(TEXT("GEAR R"))) return State.gear>.99 && Fed(TEXT("GEAR LIGHTS"));
    for (int32 I=0;I<2;++I)
    {
        if (Is(I ? TEXT("EEC 2 ALTN") : TEXT("EEC 1 ALTN"))) return !Setting(I ? TEXT("EEC 2") : TEXT("EEC 1"));
        if (Is(I ? TEXT("REVERSER 2") : TEXT("REVERSER 1"))) return State.running[I] && Restowing>0 && Controls.reverse<=0;
        if (Is(I ? TEXT("ENG CONTROL 2") : TEXT("ENG CONTROL 1"))) return State.onGround && (Fault[I] || FuelCut[I]);
    }
    if (Is(TEXT("PASS OXY ON"))) return PassOxygen;
    if (Is(TEXT("FLT REC OFF"))) return !Setting(TEXT("FLT REC")) && State.onGround && !State.running[0] && !State.running[1];
    if (Is(TEXT("BOTTLE L"))) return BottleUsed[0];
    if (Is(TEXT("BOTTLE APU"))) return BottleUsed[1];
    if (Is(TEXT("BOTTLE R"))) return BottleUsed[2];
    if (Is(TEXT("GEN 1 OFF BUS"))) return !GeneratorOnline(0);
    if (Is(TEXT("GEN 2 OFF BUS"))) return !GeneratorOnline(1);
    if (Is(TEXT("APU GEN OFF BUS"))) return ApuReady() && !ApuPower();
    if (Is(TEXT("WINDOW L ON"))) return SwitchOn(TEXT("WINDOW L"));
    if (Is(TEXT("WINDOW R ON"))) return SwitchOn(TEXT("WINDOW R"));
    if (Is(TEXT("PROBE A OFF"))) return !SwitchOn(TEXT("PROBE A"));
    if (Is(TEXT("PROBE B OFF"))) return !SwitchOn(TEXT("PROBE B"));
    if (Is(TEXT("ENG ICE 1 VALVE"))) return SwitchOn(TEXT("ENG ICE 1")) && State.running[0];
    if (Is(TEXT("ENG ICE 2 VALVE"))) return SwitchOn(TEXT("ENG ICE 2")) && State.running[1];
    if (Is(TEXT("WING ICE VALVE"))) return SwitchOn(TEXT("WING ICE")) && DuctPressure(0);
    if (Is(TEXT("ENG HYD 1 LOW"))) return !State.running[0] || !SwitchOn(TEXT("ENG HYD 1"));
    if (Is(TEXT("ENG HYD 2 LOW"))) return !State.running[1] || !SwitchOn(TEXT("ENG HYD 2"));
    if (Is(TEXT("ELEC HYD A LOW"))) return !SwitchOn(TEXT("ELEC HYD A"));
    if (Is(TEXT("ELEC HYD B LOW"))) return !SwitchOn(TEXT("ELEC HYD B"));
    if (Is(TEXT("EMER NOT ARMED"))) return Setting(TEXT("EMER LT"))!=1;
    if (Is(TEXT("PACK L OFF"))) return !PackRunning(0);
    if (Is(TEXT("PACK R OFF"))) return !PackRunning(1);
    if (Is(TEXT("DUAL BLEED"))) return ApuReady() && SwitchOn(TEXT("APU BLEED")) &&
        ((State.running[0] && SwitchOn(TEXT("BLEED 1"))) ||
         (State.running[1] && SwitchOn(TEXT("BLEED 2")) && IsolationOpen()));
    if (Is(TEXT("BLEED 1 OFF"))) return !SwitchOn(TEXT("BLEED 1"));
    if (Is(TEXT("BLEED 2 OFF"))) return !SwitchOn(TEXT("BLEED 2"));
    if (Is(TEXT("CABIN ALTITUDE"))) return CabinAltitude>10000;
    if (Is(TEXT("AUTO FAIL"))) return Setting(TEXT("PRESS MODE"))!=2 && ((!TransferBus(0) && !TransferBus(1)) || !Fed(TEXT("PRESS AUTO")));
    if (Is(TEXT("OFF SCHED"))) return !State.onGround && State.climbFpm<-500 &&
        HighestAltitude<FlightAltitude-1000 && State.height/.3048<HighestAltitude-300 && (State.height-3.3)/.3048<FlightAltitude*.5 && FlightAltitude>10000 && LandAltitude<1000;
    if (Is(TEXT("ALTN"))) return Setting(TEXT("PRESS MODE"))==1;
    if (Is(TEXT("MANUAL"))) return Setting(TEXT("PRESS MODE"))==2;
    if (Is(TEXT("START VALVE 1"))) return Cranking[0];
    if (Is(TEXT("START VALVE 2"))) return Cranking[1];
    return false;
}

double AAirliner::GaugeValue(FName Key) const
{
    const bool Live = BusPowered() && Fed(Key);
    if (Key==TEXT("OXY PRESS L") || Key==TEXT("OXY PRESS R")) return OxygenPsi/100;
    if (Key==TEXT("FUEL TEMP")) return Live ? FuelTemperature : -50;
    if (Key==TEXT("APU EGT")) return Live ? ApuExhaust : 0;
    if (Key==TEXT("CABIN TEMP")) return Live ? CabinTemperature : 0;
    if (Key==TEXT("DUCT PRESS")) return !Live || (!DuctPressure(0) && !DuctPressure(1)) ? 0 :
        State.running[0] || State.running[1] ? 30+State.n2[0]*.12 : PackRunning(0) || PackRunning(1) ? 22 : Cranking[0] || Cranking[1] ? 30 : 38;
    if (Key==TEXT("CAB ALT")) return CabinAltitude/1000;
    if (Key==TEXT("DIFF PRESS")) return AmbientPsi(CabinAltitude)-AmbientPsi((State.height-3.3)/.3048);
    if (Key==TEXT("OUTFLOW VALVE")) return OutflowValve;
    return 0;
}

FString AAirliner::WindowText(FName Key) const
{
    if (!BusPowered() || !Fed(Key)) return FString();
    if (const FString Panel = PanelWindow(Key); !Panel.IsEmpty()) return Panel;
    if (Key==TEXT("FLT ALT")) return FString::Printf(TEXT("%05.0f"),FlightAltitude);
    if (Key==TEXT("LAND ALT")) return FString::Printf(TEXT("%05.0f"),LandAltitude);
    using E = FJetElectrics;
    if (Key==TEXT("DC METER"))
    {
        const int32 Source = Setting(TEXT("DC SOURCE"));
        const double Cells = Power.BatteryVolts();
        const double Steady = Power.Rectifier[2] ? 27.8 : Cells;
        if (Source>=3) return Power.Rectifier[Source-3] ? FString::Printf(TEXT("%.0f A   %.0f V"),Power.RectifierAmps[Source-3],28.4-Power.RectifierAmps[Source-3]*.02) : FString(TEXT("0 A    0 V"));
        if (Source==2) return FString::Printf(TEXT("%.0f A   %.0f V"),Power.BatteryAmps,Cells);
        return FString::Printf(TEXT("%.0f V"),Power.Live[Source ? E::BatteryBus : E::StandbyDc] ? Steady : 0.);
    }
    if (Key!=TEXT("AC METER")) return FString();
    const int32 Source = Setting(TEXT("AC SOURCE"));
    // A generator shows its voltage before it is put on a bus.
    const auto Meter = [this](bool Turning,E::ESource Unit)
    {
        return Turning ? FString::Printf(TEXT("%.0f A  115 V  400"),Power.Load[Unit]) : FString(TEXT("0 A  0 V  0"));
    };
    switch (Source)
    {
    case 1: return Meter(Parked,E::Ground);
    case 2: return Meter(State.running[0] && !DriveGone[0],E::Idg1);
    case 3: return Meter(ApuReady(),E::Apu);
    case 4: return Meter(State.running[1] && !DriveGone[1],E::Idg2);
    default: return (Source ? Power.Inverting() : Power.Live[E::StandbyAc]) ? TEXT("115 V  400") : TEXT("0 V  0");
    }
}

FString AAirliner::OverheadState(FName Key) const
{
    const auto* Control = FindOverhead(Key);
    if (!Control) return FString();
    if (Key==TEXT("OXY MASK L") || Key==TEXT("OXY MASK R")) return SwitchOn(Key) ? TEXT("On   Click to stow") : TEXT("Stowed   Click to put on");
    if (Control->Kind==EOverheadKind::Push) return TEXT("Press");
    if (Control->Kind==EOverheadKind::Value)
    {
        FString Now = PanelWindow(Key);
        if (Key==TEXT("FLT ALT")) Now = FString::Printf(TEXT("%.0f ft"),FlightAltitude);
        else if (Key==TEXT("LAND ALT")) Now = FString::Printf(TEXT("%.0f ft"),LandAltitude);
        else if (Key==TEXT("N1 SET")) Now = N1Reference>0 ? FString::Printf(TEXT("N1 %.1f%%"),N1Reference) : TEXT("Auto");
        else if (Key==TEXT("SPD REF")) Now = SpeedReference>0 ? FString::Printf(TEXT("%.0f kt"),SpeedReference) : TEXT("Off");
        else if (Key==TEXT("RUDDER TRIM")) Now = FString::Printf(TEXT("%+.1f units"),RudderTrim);
        else if (Key==TEXT("XPDR HI") || Key==TEXT("XPDR LO")) Now = PanelWindow(TEXT("XPDR"));
        else if (FString(Control->Name).EndsWith(TEXT(" TUNE")))
            Now = PanelWindow(*FString(Control->Name).Replace(TEXT(" TUNE"),TEXT(" STBY")));
        return Now+TEXT("   Wheel +/-");
    }
    for (const auto& [Name,Unit,Side] : GeneratorSwitches) if (Key==Name)
        return Power.Chosen[Side]==Unit ? TEXT("On bus   Click for off") : TEXT("Off bus   Click for on");
    const int32 Position = Setting(Key);
    FString Result = Position>=0 && Position<6 ? Control->Labels[Position] : TEXT("");
    if (Result.IsEmpty()) Result = Position==1 && Key==TEXT("TEMP") ? TEXT("COOL") :
        Position==3 && Key==TEXT("TEMP") ? TEXT("WARM") : TEXT("NEUTRAL");
    if (Control->Kind==EOverheadKind::Knob || Control->Kind==EOverheadKind::Toggle3) Result += TEXT("   Wheel +/-");
    if (Control->Kind==EOverheadKind::Guarded && !OpenGuards.Contains(Key)) Result += TEXT("   Guarded");
    return Result;
}

bool AAirliner::OverheadTurns(FName Key) const
{
    const auto* Control = FindOverhead(Key);
    return Control && (Control->Kind==EOverheadKind::Knob || Control->Kind==EOverheadKind::Toggle3 ||
        Control->Kind==EOverheadKind::Value);
}

// As the aircraft stands: with engines running, both generators on their buses.
void AAirliner::ResetPower()
{
    Springs.Reset();
    Power = {};
    for (int32 I=0; I<2; ++I)
    {
        if (Requested[I]) Power.Select(I,I ? FJetElectrics::Idg2 : FJetElectrics::Idg1);
        DriveGone[I] = Cranking[I] = Assisted[I] = FuelCut[I] = Early[I] = false;
        StartHeat[I] = Unlit[I] = 0;
    }
    for (int32 I=0; I<3; ++I) FirePulled[I] = BottleUsed[I] = false;
    PassOxygen = false;
    ApuCooling = ClackUntil = ShakeUntil = SlatsUntil = Restowing = ElectricDue = 0;
    Electrify();
}

void AAirliner::ResetOverhead()
{
    Settings.Reset();
    OpenGuards.Reset();
    ResetPower();
    if (!Requested[0] && !Requested[1])
        for (const TCHAR* Key : {TEXT("FUEL L AFT"),TEXT("FUEL L FWD"),TEXT("FUEL R FWD"),TEXT("FUEL R AFT"),TEXT("IRS L"),TEXT("IRS R"),TEXT("BEACON"),TEXT("POSITION")}) Settings.Add(Key,0);
    ApuStarted = false;
    ApuSpool = CabinAltitude = ApuExhaust = 0;
    CabinTemperature = 21;
    OxygenPsi = 1500;
    Hypoxia = OxygenTest = 0;
    ResetPanels();
    FuelTemperature = 12;
    OutflowValve = 1;
    FlightAltitude = 35000;
    LandAltitude = 200;
}

void AAirliner::OperateOverhead(FName Key,int32 Direction)
{
    const auto* Control = FindOverhead(Key);
    if (!Control) return;
    if (OperatePanel(Key,Direction,Control->Kind==EOverheadKind::Value)) return;
    if (Key==TEXT("AILERON TRIM") && !Fed(Key)) { ClickFeedback = TEXT("No response: no power, or its breaker is pulled"); return; }
    if (Key==TEXT("AILERON TRIM"))
    {
        // Spring loaded: each operation moves the trim one step.
        AileronTrim = FMath::Clamp(AileronTrim+(Direction ? Direction : 1)*.5,-5.,5.);
        ClickFeedback = FString::Printf(TEXT("Aileron trim %+.1f"),AileronTrim);
        return;
    }
    const int32 Count = Control->Positions;
    const int32 Before = Setting(Key);
    int32 Position = Direction ? FMath::Clamp(Before+Direction,0,Count-1) : (Before+1)%Count;

    if (Control->Kind==EOverheadKind::Guarded && !OpenGuards.Contains(Key))
    {
        OpenGuards.Add(Key);
        ClickFeedback = TEXT("Guard open   Click again to operate");
        return;
    }
    for (const auto& [Name,Unit,Side] : GeneratorSwitches)
    {
        if (Key!=Name) continue;
        using E = FJetElectrics;
        const bool On = Direction ? Direction>0 : Power.Chosen[Side]!=Unit;
        SetSetting(Key,On ? 2 : 0);
        Springs.Add(Key,FlightSeconds+.3);
        const E::ESource Before_ = Power.Chosen[Side];
        if (On) { Power.Select(Side,Unit); if (Unit==E::Ground) Power.Select(1,Unit); }
        else if (Unit==E::Ground) Power.Drop(Unit);
        else if (Before_==Unit) Power.Select(Side,E::None);
        Electrify();
        // A source that is not ready leaves the bus as it was.
        if (On && Power.Chosen[Side]!=Unit)
        {
            Power.Select(Side,Before_);
            if (Unit==E::Ground) Power.Select(1,Before_);
            Electrify();
            ClickFeedback = Unit==E::Ground ? TEXT("Ground power requires a parked aircraft") : Unit==E::Apu ? TEXT("The APU is not ready") : TEXT("The generator is not ready");
        }
        else ClickFeedback = On ? TEXT("On bus") : TEXT("Off bus");
        return;
    }
    if (Key==TEXT("START 1") || Key==TEXT("START 2"))
    {
        const int32 I = Key==TEXT("START 1") ? 0 : 1;
        if (Position==0 && Before!=0)
        {
            // Turning to ground start opens the start valve, given air and current. The fuel is the start lever's.
            if (State.running[I]) { ClickFeedback = TEXT("Engine running"); return; }
            if (!Fed(Key)) { ClickFeedback = TEXT("No response: no battery bus, or its breaker is pulled"); return; }
            if (!DuctPressure(I)) { ClickFeedback = TEXT("No duct pressure: APU bleed or ground power, isolation AUTO"); return; }
            if (PackRunning(0) || PackRunning(1)) { ClickFeedback = TEXT("Duct pressure too low: switch both packs off"); return; }
            Assisted[I] = false;
            SetSetting(Key,0);
            ClickFeedback = TEXT("Start valve open   Start lever to IDLE at 25% N2");
            return;
        }
    }
    else if ((Key==TEXT("DRIVE 1") || Key==TEXT("DRIVE 2")) && !Position)
    {
        // The dog clutch opens for good; only a mechanic can close it.
        const int32 I = Key==TEXT("DRIVE 1") ? 0 : 1;
        if (State.running[I] && Power.Live[FJetElectrics::BatteryBus]) DriveGone[I] = true;
    }
    else if (Key==TEXT("TRIM AUTO") && !Position)
    {
        if (OpenGuards.Contains(Key)) Guidance.Disengage();
    }
    else if (Key==TEXT("APU START"))
    {
        if (!Direction && Before==1 && ApuStarted) Position = 0;
        if (Position==2)
        {
            if (!Power.Live[FJetElectrics::BatteryBus]) { ClickFeedback = TEXT("Battery switch required"); return; }
            if (FirePulled[1]) { ClickFeedback = TEXT("The APU fire switch is pulled"); return; }
            if (!Fed(Key)) { ClickFeedback = TEXT("No response: APU CONTROL breaker is pulled, or no battery bus"); return; }
            // Spring loaded from start back to on.
            ApuStarted = true;
            ApuCooling = 0;
            Position = 1;
        }
        if (Position==0) { if (ApuSpool>.95) ApuCooling = 60; else ApuStarted = false; }
        else if (ApuSpool>.95 && ApuStarted) ApuCooling = 0;
    }
    else if (Key==TEXT("OUTFLOW"))
    {
        // Momentary: each operation drives the valve a step while in manual.
        const int32 Step = Direction ? Direction : OutflowValve<.99 ? 1 : -10;
        if (Setting(TEXT("PRESS MODE"))!=2) ClickFeedback = TEXT("Select MAN mode first");
        else if (!Fed(Key)) ClickFeedback = TEXT("No response: PRESS MAN breaker is pulled");
        else
        {
            OutflowValve = FMath::Clamp(OutflowValve+Step*.1,0.,1.);
            ClickFeedback = FString::Printf(TEXT("Outflow valve %.0f%% open"),OutflowValve*100);
        }
        return;
    }
    SetSetting(Key,Position);
    if (Control->Kind==EOverheadKind::Guarded && Position==Control->Default) OpenGuards.Remove(Key);
    Electrify();
    ClickFeedback = OverheadState(Key);
}

void AAirliner::BuildOverhead(const FVehicleArt& Art)
{
    auto* Hull = GetRootComponent();
    for (const auto& Control : OverheadControls)
    {
        const bool Popper = Control.Kind==EOverheadKind::Breaker;
        const bool Lever = Control.Kind!=EOverheadKind::Knob && Control.Kind!=EOverheadKind::Value;
        USceneComponent* Handle = nullptr;
        if (Control.Kind!=EOverheadKind::Push)
            Handle = Art.Mount(Popper ? TEXT("DeckBreaker") : Lever ? TEXT("DeckSwitch") : Control.Kind==EOverheadKind::Knob ?
                TEXT("DeckKnob") : TEXT("DeckValueKnob"),Hull,Control.Position);
        OverheadHandles.Add(Handle);
        auto* Guard = Control.Kind==EOverheadKind::Guarded ?
            Art.Mount(TEXT("DeckGuard"),Hull,Control.Position) : nullptr;
        OverheadGuards.Add(Guard);
    }
    for (int32 I=0;I<UE_ARRAY_COUNT(OverheadLampNames);++I)
    {
        TArray<TPair<FName,UMaterialInstanceDynamic*>> Materials;
        OverheadLamps.Add(Art.Mount(*FString::Printf(TEXT("Lamp%d"),I),Hull,
            FVector::ZeroVector,FRotator::ZeroRotator,&Materials));
        for (const auto& Pair : Materials) LampMaterials.Add(Pair.Value);
    }
    for (const auto& Gauge : OverheadGauges)
    {
        auto* Needle = Art.Mount(TEXT("DeckNeedle"),Hull,Gauge.Position);
        if (Needle) Needle->SetRelativeScale3D(FVector(Gauge.Radius));
        OverheadNeedles.Add(Needle);
    }
    for (const auto& Window : OverheadWindows)
    {
        // Text faces out of the panel with its top toward the panel top.
        const FDeckPanel& Panel = DeckPanels[Window.Panel];
        auto* Text = NewObject<UTextRenderComponent>(this);
        Text->SetupAttachment(Hull);
        Text->SetHorizontalAlignment(EHTA_Center);
        Text->SetVerticalAlignment(EVRTA_TextCenter);
        const bool Meter = FString(Window.Name).EndsWith(TEXT("METER"));
        Text->SetWorldSize(Meter ? 1.15f : 1.9f);
        Text->SetTextRenderColor(FColor(255,190,70));
        Text->SetRelativeLocationAndRotation(Window.Position+Panel.Normal*.1,
            FRotationMatrix::MakeFromXZ(Panel.Normal,Panel.Up).Rotator());
        Text->RegisterComponent();
        OverheadText.Add(Text);
    }
    const FVector Handles[] = {{1384,-10,68},{1384,0,68},{1384,10,68}};
    for (int32 I=0;I<3;++I) FireHandles.Add(Art.Mount(*FString::Printf(TEXT("FireHandle%d"),I),Hull,Handles[I]));
    for (int32 I=0;I<2;++I)
    {
        OxygenMask.Add(Art.Mount(TEXT("OxyMask"),Hull,OxygenMasks[I]));
        for (double Edge : {-1.,1.})
            OxygenDoors.Add(Art.Mount(TEXT("OxyDoor"),Hull,OxygenMasks[I]+FVector(0,Edge*5.3,2.6)));
    }
    Wipers[0] = Art.Mount(TEXT("WiperL"),Hull);
    Wipers[1] = Art.Mount(TEXT("WiperR"),Hull);
    if (!FApp::CanEverRender()) return;
    LampGlow = UGlowCards::Make(Hull,false);
    auto Lamp = [&](FName Key,FVector Position,FLinearColor Color,float Intensity,float Radius,bool Beam=false)
    {
        UPointLightComponent* Light = Beam ? NewObject<USpotLightComponent>(this) : NewObject<UPointLightComponent>(this);
        Light->SetupAttachment(Hull);
        Light->SetRelativeLocation(Position);
        Light->SetRelativeRotation(FRotator(-9,0,0));
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetIntensityUnits(ELightUnits::Candelas);
        Light->SetIntensity(Intensity);
        Light->SetLightColor(Color);
        Light->SetAttenuationRadius(Radius);
        Light->SetCastShadows(false);
        Light->SetVisibility(false);
        // Shadowless beams shine through the hull. Keep the landing lights narrow enough to pass below the flight deck.
        if (auto* Spot = Cast<USpotLightComponent>(Light); Spot && (Key.ToString().StartsWith(TEXT("LAND")) || Key==TEXT("TAXI")))
        {
            // Turned a little outwards, or they light the side of the nose.
            Spot->SetInnerConeAngle(5);
            Spot->SetOuterConeAngle(11);
            Spot->SetRelativeRotation(FRotator(-9,7*FMath::Sign(Position.Y),0));
        }
        Light->RegisterComponent();
        // Seen from outside, the lamp itself.
        const bool Forward = Beam;
        const float Size = Key==TEXT("STROBE") ? 60 : Forward ? 44 : Key==TEXT("BEACON") ? 44 : Key==TEXT("POSITION") ? 26 : 0;
        const float Shine = Key==TEXT("STROBE") ? 9 : Key==TEXT("TURN OFF") ? 2.5f : Forward ? 6 : Key==TEXT("BEACON") ? 5 : 1.6f;
        if (LampGlow && Size>0)
        {
            LampCards.Add(LampGlow->Put(Position,FLinearColor::Black,Size,Light->GetRelativeRotation().Vector(),Forward ? .93f : 0));
            LampColours.Add(Color*Shine);
        }
        else { LampCards.Add(-1); LampColours.Add(FLinearColor::Black); }
        AircraftLights.Add(Light);
        LampPlaces.Add(Position);
        LampPower.Add(Intensity);
        AircraftLightKeys.Add(Key);
    };
    for (double S : {-1.,1.})
    {
        Lamp(TEXT("POSITION"),{-498,S*1698,86},S<0 ? FLinearColor::Red : FLinearColor::Green,5,230);
        Lamp(TEXT("STROBE"),{-560,S*1712,92},FLinearColor::White,80,900);
        Lamp(S<0 ? TEXT("LAND L") : TEXT("LAND R"),{352,S*214,-70},FLinearColor::White,16000,12500,true);
        Lamp(TEXT("WING LT"),{330,S*212,-20},FLinearColor::White,120,930);
        Lamp(TEXT("TURN OFF"),{356,S*208,-72},FLinearColor::White,900,3600,true);
        AircraftLights.Last()->SetRelativeRotation(FRotator(-9,S*38,0));
        if (auto* Side = Cast<USpotLightComponent>(AircraftLights.Last())) { Side->SetInnerConeAngle(8); Side->SetOuterConeAngle(26); }
        Lamp(TEXT("WHEEL LT"),{-240,S*277,-105},FLinearColor::White,35,600);
    }
    Lamp(TEXT("TAXI"),{1378,0,-152},FLinearColor::White,2800,6000,true);
    // The lens itself is what is seen; the light only colours the skin around it, and no longer reaches through the hull.
    Lamp(TEXT("BEACON"),{120,0,296},FLinearColor(1,.03f,.02f),9,330);
    Lamp(TEXT("BEACON"),{120,0,-158},FLinearColor(1,.03f,.02f),9,330);
    for (double S : {-1.,1.}) Lamp(TEXT("LOGO"),{-1640,S*230,262},FLinearColor::White,90,700);
    PedestalLight = NewObject<UPointLightComponent>(this);
    PedestalLight->SetupAttachment(Hull);
    PedestalLight->SetRelativeLocation({1346,0,104});
    PedestalLight->SetMobility(EComponentMobility::Movable);
    PedestalLight->SetIntensityUnits(ELightUnits::Candelas);
    PedestalLight->SetLightColor(FLinearColor(1.f,.8f,.55f));
    PedestalLight->SetAttenuationRadius(75.f);
    PedestalLight->SetCastShadows(false);
    PedestalLight->RegisterComponent();
    for (double S : {-1.,1.})
    {
        auto* Light = NewObject<UPointLightComponent>(this);
        Light->SetupAttachment(Hull);
        Light->SetRelativeLocation({1424,S*66,131});
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetIntensityUnits(ELightUnits::Candelas);
        Light->SetLightColor(FLinearColor(1.f,.84f,.62f));
        Light->SetAttenuationRadius(78.f);
        Light->SetCastShadows(false);
        Light->SetVisibility(false);
        Light->RegisterComponent();
        MapLights.Add(Light);
    }
    Lamp(TEXT("DOME LT"),{1380,0,181},FLinearColor(.92f,.86f,.72f),1.6f,260);
    Lamp(TEXT("EMER LT"),{1340,-65,169},FLinearColor(1,.52f,.18f),.7f,200);
    Lamp(TEXT("CABIN LT"),{1315,0,165},FLinearColor(.86f,.82f,.72f),1.1f,230);
}

void AAirliner::UpdateOverhead()
{
    UpdatePanels();
    // Handles are modelled in the overhead's frame.
    auto Frame = [](int32 Panel)
    {
        auto Basis = [](int32 I) { return FRotationMatrix::MakeFromYZ(DeckPanels[I].Right,DeckPanels[I].Normal).ToQuat(); };
        return Basis(Panel)*Basis(0).Inverse();
    };
    for (int32 I=0;I<OverheadHandles.Num();++I)
    {
        const auto& Control = OverheadControls[I];
        const FName Key(Control.Name);
        if (!OverheadHandles[I]) continue;
        const FQuat Base = Frame(Control.Panel);
        if (Control.Kind==EOverheadKind::Breaker)
        {
            // Pulled, a breaker stands out of the panel on its white collar.
            OverheadHandles[I]->SetRelativeRotation(Base);
            OverheadHandles[I]->SetRelativeLocation(Control.Position+DeckPanels[Control.Panel].Normal*(Setting(Key) ? 0. : 1.05));
        }
        else if (Control.Kind==EOverheadKind::Knob)
            OverheadHandles[I]->SetRelativeRotation(Base*FQuat(OverheadNormal,
                FMath::DegreesToRadians(DetentAngle(Setting(Key),Control.Positions))));
        else if (Control.Kind==EOverheadKind::Value)
            OverheadHandles[I]->SetRelativeRotation(Base*FQuat(OverheadNormal,Setting(Key)*.35));
        else
        {
            const float Along = Control.Positions==3 ? Setting(Key)*.5f : float(Setting(Key)>0);
            OverheadHandles[I]->SetRelativeRotation(Base*FRotator(FMath::Lerp(5.f,-51.f,Along),0,0).Quaternion());
        }
        if (OverheadGuards[I]) OverheadGuards[I]->SetRelativeRotation(Base*
            FQuat(FVector::RightVector,OpenGuards.Contains(Key) ? FMath::DegreesToRadians(105.f) : 0.f));
    }
    for (int32 I=0;I<FireHandles.Num();++I)
        if (FireHandles[I]) FireHandles[I]->SetRelativeLocation({1384,(I-1)*10.,FirePulled[I] ? 70.4 : 68.});
    for (int32 I=0;I<OverheadLamps.Num();++I)
        if (OverheadLamps[I]) OverheadLamps[I]->SetVisibility(LampOn(OverheadLampNames[I].Name));
    for (int32 I=0;I<OverheadNeedles.Num();++I)
    {
        const auto& Gauge = OverheadGauges[I];
        if (!OverheadNeedles[I]) continue;
        const double Along = FMath::Clamp((GaugeValue(Gauge.Name)-Gauge.Low)/(Gauge.High-Gauge.Low),0.,1.);
        OverheadNeedles[I]->SetRelativeRotation(Frame(Gauge.Panel)*FQuat(OverheadNormal,FMath::DegreesToRadians(-135+270*Along)));
    }
    for (int32 I=0;I<OverheadText.Num();++I)
        OverheadText[I]->SetText(FText::FromString(WindowText(OverheadWindows[I].Name)));
    const float WiperDt = GetWorld()->GetDeltaSeconds();
    DeckGlass.SetFog(float(WindowFog[0]),float(WindowFog[1]));
    if (const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>())
        DeckGlass.Update(WiperStrokes,float(FMath::Max(double(State.knots),0.)*.514444),Game->Falling().Covered(GetActorLocation()) ? 0.f : Game->Weather.Rain,WiperDt);
    for (int32 Side=0;Side<2;++Side)
    {
        if (!Wipers[Side]) continue;
        const int32 Speed = Fed(TEXT("WIPERS")) ? Setting(Side ? TEXT("WIPER R") : TEXT("WIPER L")) : 0;
        // Intermittent sweeps once every five seconds; low and high run continuously.
        WiperStrokes[Side].Step(Speed,WiperDt);
        const double Sweep = WiperStrokes[Side].Sweep()*52;
        const FVector Hub(1539,Side ? 69 : -69,145);
        const FQuat Turn(FVector(.786,0,.618).GetSafeNormal(),FMath::DegreesToRadians(Side ? -Sweep : Sweep));
        Wipers[Side]->SetRelativeLocationAndRotation(Hub-Turn.RotateVector(Hub),Turn);
    }
    const float Real = GetWorld()->GetAuthGameMode<ASimGameMode>()->Sight.Lamp;
    for (int32 I=0;I<AircraftLights.Num();++I)
    {
        const FName Key = AircraftLightKeys[I];
        bool Lit = BusPowered() && SwitchOn(Key);
        if (Key==TEXT("STROBE")) Lit &= FMath::Fmod(FlightSeconds,1.)<.08;
        if (Key==TEXT("BEACON"))
        {
            Lit &= FMath::Fmod(FlightSeconds,1.25)<.13;
            if (BeaconLens) BeaconLens->SetVisibility(Lit);
        }
        if (Key==TEXT("TAXI")) Lit &= State.gear>.9;
        // Armed emergency lighting comes on by itself when the aircraft loses power.
        if (Key==TEXT("EMER LT")) Lit = Fed(Key) && (Setting(Key)==2 || (Setting(Key)==1 && !Power.Live[FJetElectrics::Dc1]));
        if (Key==TEXT("DOME LT") || Key==TEXT("CABIN LT") || Key==TEXT("EMER LT")) Lit &= Inside();
        AircraftLights[I]->SetVisibility(Lit);
        if (Lit) AircraftLights[I]->SetIntensity(LampPower[I]*Real);
        if (LampCards[I]>=0) LampGlow->Shine(LampCards[I],Lit ? LampColours[I] : FLinearColor::Black);
    }
}

// Above 10,000 ft of cabin the pilot has only so long without a mask: half an hour at 15,000, under a minute at 35,000.
void AAirliner::UpdateOxygen(double Seconds)
{
    static const double Heights[] = {15000,18000,22000,25000,28000,30000,35000,40000}, Useful[] = {1800,1200,420,240,165,90,45,17};
    OxygenTest = FMath::Sign(OxygenTest)*FMath::Max(0.,FMath::Abs(OxygenTest)-Seconds);
    double Drawn = OxygenTest!=0 ? 2.5 : 0;
    for (int32 I=0;I<2;++I)
        if (MaskOn(I)) Drawn += Setting(I ? TEXT("OXY FLOW R") : TEXT("OXY FLOW L")) ? .16 : .05;
    OxygenPsi = FMath::Max(0.,OxygenPsi-Drawn*Seconds);
    const bool Breathing = MaskOn(0) && OxygenPsi>0;
    if (Breathing || CabinAltitude<12000) Hypoxia = FMath::Max(0.,Hypoxia-Seconds/12);
    else
    {
        double Time = 3600;
        if (CabinAltitude>=Heights[7]) Time = Useful[7];
        else for (int32 I=0;I<7;++I)
            if (CabinAltitude>=Heights[I] && CabinAltitude<Heights[I+1])
                Time = FMath::Lerp(Useful[I],Useful[I+1],(CabinAltitude-Heights[I])/(Heights[I+1]-Heights[I]));
        Hypoxia = FMath::Min(1.,Hypoxia+Seconds/Time);
    }
    for (int32 I=0;I<OxygenDoors.Num();++I)
    {
        const bool Open = MaskOn(I/2);
        if (OxygenMask.IsValidIndex(I/2) && OxygenMask[I/2]) OxygenMask[I/2]->SetVisibility(!Open);
        if (OxygenDoors[I]) OxygenDoors[I]->SetRelativeRotation(FRotator(0,I%2 ? 180 : 0,Open ? -115 : 0));
    }
}

void AAirliner::UpdatePedestal()
{
    const double Flaps = Controls.flaps;
    FlapHandle->SetRelativeLocation({1437.-Flaps*28,11.4,64.95-Flaps*1.66});
    SpoilerHandle->SetRelativeLocation({1437.-Controls.spoilers*28,-11.4,64.95-Controls.spoilers*1.66});
    for (int I=0;I<2;++I)
    {
        FuelHandles[I]->SetRelativeRotation(FRotator(Requested[I] ? 0 : 53,0,0));
        TrimWheels[I]->SetRelativeRotation(FRotator(Controls.trim*540,0,0));
    }
}
