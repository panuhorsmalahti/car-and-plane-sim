// Glareshield, main panel, throttle quadrant and aft electronic panel controls.
#include "Airliner.h"
#include "SimGameMode.h"
#include "Algo/Find.h"
#include "OverheadLayout.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
    // Amber overhead annunciators that each system light on the glareshield reports.
    struct FCautionGroup { const TCHAR* Name; TArray<FName> Lamps; };
    const TArray<FCautionGroup>& CautionGroups()
    {
        static const TArray<FCautionGroup> Groups =
        {
            {TEXT("FLT CONT"),{"LOW PRESS A","LOW PRESS B","YAW DAMPER OFF"}},
            {TEXT("ELEC"),{"STBY PWR OFF","TRANSFER BUS 1","TRANSFER BUS 2","SOURCE OFF 1","SOURCE OFF 2","DRIVE 1","DRIVE 2","BAT DISCHARGE","TR UNIT","ELEC FAULT"}},
            {TEXT("APU"),{"BOTTLE APU"}},
            {TEXT("FUEL"),{"CTR PUMP L LOW","CTR PUMP R LOW","FUEL L AFT LOW","FUEL L FWD LOW","FUEL R FWD LOW","FUEL R AFT LOW"}},
            {TEXT("OVHT DET"),{"ENG1 FIRE","ENG2 FIRE"}},
            {TEXT("IRS"),{"IRS FAULT L","IRS FAULT R","IRS ON DC"}},
            {TEXT("DOORS"),{}},
            {TEXT("AIR COND"),{"PACK L OFF","PACK R OFF","DUAL BLEED","BLEED 1 OFF","BLEED 2 OFF","AUTO FAIL","OFF SCHED"}},
            {TEXT("ANTI ICE"),{"PROBE A OFF","PROBE B OFF"}},
            {TEXT("HYD"),{"ENG HYD 1 LOW","ENG HYD 2 LOW","ELEC HYD A LOW","ELEC HYD B LOW"}},
            {TEXT("ENG"),{"REVERSER 1","REVERSER 2","EEC 1 ALTN","EEC 2 ALTN","ENG CONTROL 1","ENG CONTROL 2"}},
            {TEXT("OVERHEAD"),{"EMER NOT ARMED","PASS OXY ON","FLT REC OFF"}},
        };
        return Groups;
    }

    const TCHAR* Radios[] = {TEXT("COM1"),TEXT("COM2"),TEXT("NAV1"),TEXT("NAV2")};
    double Level(int32 Detent) { const double Values[] = {.35,.65,1,1.3}; return Values[FMath::Clamp(Detent,0,3)]; }
}

void AAirliner::ResetPanels()
{
    for (int32 I=0;I<2;++I)
    {
        Frequencies[I*2] = 118600;
        Frequencies[I*2+1] = 121700;
        Frequencies[4+I*2] = 110300;
        Frequencies[5+I*2] = 114200;
        Burning[I] = IrsFault[I] = false;
        IrsAlign[I] = 1;
    }
    Acknowledged.Reset();
    Settings.Add(TEXT("CAPT MIC VHF1"),1);
    LastMessage.Reset();
    ChronoState = 0;
    ChronoHeld = 0;
    StandbyBaro = 1013;
    WindowFog[0] = WindowFog[1] = SquelchUntil = 0;
    MessageUntil = MessageRepeat = 0;
    Silenced = HornSilenced = false;
    SquawkHigh = 020;
    SquawkLow = 0;
    N1Reference = SpeedReference = AileronTrim = RudderTrim = 0;
    FuelAtReset = 0;
    IdentUntil = 0;
}

bool AAirliner::FireAlarm() const { return Fed(TEXT("FIRE TEST")) && (Burning[0] || Burning[1] || Setting(TEXT("FIRE TEST"))==2); }

// Momentary buttons and endless knobs. Returns false for ordinary switches.
bool AAirliner::OperatePanel(FName Key,int32 Direction,bool Value)
{
    const FString Name = Key.ToString();
    if (Value)
    {
        const int32 Step = Direction ? Direction : 1;
        if (Key==TEXT("RUDDER TRIM") && !Fed(Key)) { ClickFeedback = TEXT("No response: no power, or its breaker is pulled"); return true; }
        // Remembered only to turn the knob on screen.
        Settings.FindOrAdd(Key) += Step;
        for (int32 I=0;I<4;++I)
            if (Name==FString(Radios[I])+TEXT(" TUNE"))
            {
                const bool Nav = I>=2;
                int32& Standby = Frequencies[I*2+1];
                Standby = FMath::Clamp(Standby+Step*(Nav ? 50 : 25),Nav ? 108000 : 118000,Nav ? 117950 : 136975);
                ClickFeedback = FString::Printf(TEXT("%s standby %.3f MHz"),Radios[I],Standby/1000.);
                return true;
            }
        if (Key==TEXT("FLT ALT")) FlightAltitude = FMath::Clamp(FlightAltitude+Step*500,0.,42000.);
        else if (Key==TEXT("LAND ALT")) LandAltitude = FMath::Clamp(LandAltitude+Step*50,-1000.,14000.);
        else if (Key==TEXT("XPDR HI")) SquawkHigh = (SquawkHigh+Step+64)%64;
        else if (Key==TEXT("XPDR LO")) SquawkLow = (SquawkLow+Step+64)%64;
        else if (Key==TEXT("N1 SET")) N1Reference = FMath::Clamp((N1Reference>0 ? N1Reference : 90)+Step*.5,60.,104.);
        else if (Key==TEXT("SPD REF")) SpeedReference = FMath::Clamp((SpeedReference>0 ? SpeedReference : 140)+Step,100.,220.);
        else if (Key==TEXT("RUDDER TRIM")) RudderTrim = FMath::Clamp(RudderTrim+Step*.5,-15.,15.);
        ClickFeedback = OverheadState(Key);
        return true;
    }

    const auto Control = Algo::FindByPredicate(OverheadControls,[Key](const auto& C) { return Key==C.Name; });
    if (!Control || Control->Kind!=EOverheadKind::Push) return false;
    ClickFeedback = Name;
    for (int32 I=0;I<4;++I)
    {
        if (Name==FString(Radios[I])+TEXT(" SWAP")) Swap(Frequencies[I*2],Frequencies[I*2+1]);
        if (Name==FString(Radios[I])+TEXT(" TEST")) {
            SquelchUntil = FlightSeconds+2;
            ClickFeedback = FString::Printf(TEXT("%s squelch open"),Radios[I]);
        }
    }
    if (Name.StartsWith(TEXT("MASTER CAUT")))
    {
        for (const auto& Group : CautionGroups())
            for (const FName Lamp : Group.Lamps)
                if (LampOn(Lamp)) Acknowledged.Add(Lamp);
        ClickFeedback = TEXT("Cautions acknowledged");
    }
    if (Name.StartsWith(TEXT("RECALL ")))
    {
        for (const auto& Group : CautionGroups())
            if (Name.RightChop(7)==Group.Name)
                for (const FName Lamp : Group.Lamps) Acknowledged.Remove(Lamp);
        ClickFeedback = TEXT("Recall");
    }
    if (Name.StartsWith(TEXT("FIRE WARN")) || Key==TEXT("BELL CUTOUT"))
    {
        Silenced = true;
        ClickFeedback = FireAlarm() ? TEXT("Fire warning silenced") : TEXT("No fire warning");
    }
    for (int32 I=0;I<2;++I)
    {
        if (Key==(I ? TEXT("OXY MASK R") : TEXT("OXY MASK L")))
        {
            Settings.Add(Key,MaskOn(I) ? 0 : 1);
            ClickFeedback = !MaskOn(I) ? TEXT("Mask stowed") : OxygenPsi>0 ? TEXT("Mask on, oxygen flowing") : TEXT("Mask on, but the bottle is empty");
        }
        if (Key==(I ? TEXT("OXY TEST R") : TEXT("OXY TEST L")))
        {
            OxygenTest = I ? 2 : -2;
            ClickFeedback = OxygenPsi>0 ? FString::Printf(TEXT("Oxygen flows   %.0f psi"),OxygenPsi) : TEXT("No flow: bottle empty");
        }
    }
    if (Key==TEXT("HORN CUTOUT")) HornSilenced = true;
    if (Key==TEXT("LE TEST")) { SlatsUntil = FlightSeconds+2; ClickFeedback = TEXT("All slat lights on"); }
    // The warning tests only answer on the ground.
    const bool Mach = Name.StartsWith(TEXT("MACH TEST")), Stall = Name.StartsWith(TEXT("STALL TEST"));
    if (Mach || Stall)
    {
        const bool Powered = Power.Live[Name.EndsWith(TEXT("1")) ? FJetElectrics::Transfer1 : FJetElectrics::Transfer2];
        if (!State.onGround || !Powered) ClickFeedback = Powered ? TEXT("Inhibited in the air") : TEXT("No response: transfer bus off");
        else { (Mach ? ClackUntil : ShakeUntil) = FlightSeconds+2; ClickFeedback = Mach ? TEXT("Overspeed clacker") : TEXT("Stick shaker"); }
    }
    if (Key==TEXT("IDENT")) IdentUntil = FlightSeconds+18;
    if (Key==TEXT("TRIM RESET"))
    {
        AileronTrim = RudderTrim = 0;
        ClickFeedback = TEXT("Aileron and rudder trim centred");
    }
    // Audio selectors latch: each adds or removes a source from the headset.
    if (Name.Contains(TEXT(" MIC "))) Settings.Add(Key,Setting(Key) ? 0 : 1);
    return true;
}

FString AAirliner::Cautions() const
{
    TArray<FString> Lit;
    for (const auto& Group : CautionGroups())
        for (const FName Lamp : Group.Lamps)
            if (LampOn(Lamp) && !Acknowledged.Contains(Lamp)) Lit.Add(Lamp.ToString());
    return FString::Join(Lit,TEXT(", "));
}

bool AAirliner::PanelLamp(FName Key,bool& Lit) const
{
    const FString Name = Key.ToString();
    Lit = false;
    if (Name.StartsWith(TEXT("SA ")))
    {
        for (const auto& Group : CautionGroups())
            if (Name.RightChop(3)==Group.Name)
                for (const FName Lamp : Group.Lamps) Lit |= LampOn(Lamp) && !Acknowledged.Contains(Lamp);
        return true;
    }
    if (Name.StartsWith(TEXT("CAUTION ")))
    {
        for (const auto& Group : CautionGroups())
            for (const FName Lamp : Group.Lamps) Lit |= LampOn(Lamp) && !Acknowledged.Contains(Lamp);
        return true;
    }
    if (Key==TEXT("FIRE L") || Key==TEXT("FIRE R")) Lit = FireAlarm() && !Silenced;
    else if (Key==TEXT("ENG1 FIRE")) Lit = FireAlarm() && (Burning[0] || Setting(TEXT("FIRE TEST"))==2);
    else if (Key==TEXT("ENG2 FIRE")) Lit = FireAlarm() && (Burning[1] || Setting(TEXT("FIRE TEST"))==2);
    else if (Key==TEXT("APU FIRE")) Lit = FireAlarm() && Setting(TEXT("FIRE TEST"))==2;
    else if (Key==TEXT("PARK BRAKE")) Lit = SwitchOn(TEXT("PARK BRAKE"));
    else if (Key==TEXT("GEAR HORN")) Lit = GearHorn() && !HornSilenced;
    else if (Key==TEXT("IDENT")) Lit = FlightSeconds<IdentUntil;
    else if (Name.Contains(TEXT(" MIC "))) Lit = SwitchOn(*Name.LeftChop(3));
    else if (Key==TEXT("IRS ALIGN L") || Key==TEXT("IRS ALIGN R"))
    {
        const int32 I = Name.EndsWith(TEXT("R"));
        Lit = Setting(I ? TEXT("IRS R") : TEXT("IRS L"))>0 && IrsAlign[I]<1 && !IrsFault[I];
    }
    else if (Key==TEXT("IRS FAULT L") || Key==TEXT("IRS FAULT R")) Lit = IrsFault[Name.EndsWith(TEXT("R"))];
    else if (Key==TEXT("IRS ON DC")) Lit = !TransferBus(0) && !TransferBus(1) &&
        (SwitchOn(TEXT("IRS L")) || SwitchOn(TEXT("IRS R")));
    else return false;
    return true;
}

bool AAirliner::GearHorn() const
{
    return !State.onGround && State.flaps>.6 && State.gear<.5 && State.aboveGround<300;
}

FString AAirliner::PanelWindow(FName Key) const
{
    const FString Name = Key.ToString();
    for (int32 I=0;I<4;++I)
    {
        if (Name==FString(Radios[I])+TEXT(" ACT")) return FString::Printf(TEXT("%.3f"),Frequencies[I*2]/1000.);
        if (Name==FString(Radios[I])+TEXT(" STBY")) return FString::Printf(TEXT("%.3f"),Frequencies[I*2+1]/1000.);
    }
    if (Key==TEXT("XPDR")) return FString::Printf(TEXT("%d%d%d%d"),SquawkHigh/8,SquawkHigh%8,SquawkLow/8,SquawkLow%8);
    if (Key==TEXT("AIL UNITS")) return FString::Printf(TEXT("%+.1f"),AileronTrim);
    if (Key==TEXT("RUD UNITS")) return FString::Printf(TEXT("%+.1f"),RudderTrim);
    return FString();
}

// Autobrake, parking brake and the trim panel act on what the flight model receives.
void AAirliner::ApplyPanelControls(FlightInput& Sent) const
{
    Sent.roll = FMath::Clamp(Sent.roll+AileronTrim*.012,-1.,1.);
    Sent.yaw = FMath::Clamp(Sent.yaw+RudderTrim*.008,-1.,1.);
    if (Setting(TEXT("PARK BRAKE"))) Sent.brake = 1;
    // In the alternate mode the engine control allows a little too much thrust.
    if (!Setting(TEXT("EEC 1")) || !Setting(TEXT("EEC 2"))) Sent.throttle = FMath::Min(1.,Sent.throttle*1.03);
    const int32 Selected = Setting(TEXT("AUTOBRAKE"));
    if (State.onGround && Sent.throttle<.02 && Fed(TEXT("AUTOBRAKE")))
    {
        const double Braking[] = {1,0,.35,.5,.75,1};
        // Rejected take-off brakes only above 80 knots; landing settings from 30.
        if (State.groundKnots>(Selected==0 ? 80 : 30))
            Sent.brake = FMath::Max(Sent.brake,Braking[FMath::Clamp(Selected,0,5)]);
    }
    if (State.groundKnots>1) Sent.brake *= BrakeShare;
}

void AAirliner::UpdatePanels()
{
    // A caution that goes away must be annunciated afresh if it returns.
    for (auto It=Acknowledged.CreateIterator();It;++It)
        if (!LampOn(*It)) It.RemoveCurrent();
    if (!FireAlarm()) Silenced = false;
    if (!GearHorn()) HornSilenced = false;
    if (Setting(TEXT("FUEL FLOW"))==0)
    {
        FuelAtReset = State.fuelKg;
        SetSetting(TEXT("FUEL FLOW"),1);
    }
    if (FuelAtReset<=0) FuelAtReset = State.fuelKg;

    const double Panel = Level(Setting(TEXT("MAIN PANEL BRT")));
    const float Real = GetWorld()->GetAuthGameMode<ASimGameMode>()->Sight.Lamp;
    for (auto& Lamp : DeckLights) Lamp->SetIntensity(.38f*Panel*Real);
    for (int32 I=0;I<MapLights.Num();++I)
    {
        const FName Key = I ? TEXT("MAP LT R") : TEXT("MAP LT L");
        MapLights[I]->SetIntensity(Setting(Key)*.42f*Real);
        MapLights[I]->SetVisibility(Inside() && SwitchOn(Key) && Shows(*MapLights[I]));
    }
    // What stops at once when its breaker is pulled.
    if (!Whole(TEXT("APU START"))) ApuStarted = false;
    if (!Fed(TEXT("A/T"))) { Guidance.AutoThrottle = false; Guidance.Thrust = FDeckGuidance::EThrust::Manual; }
    if (!Fed(TEXT("FD"))) Guidance.Director[0] = Guidance.Director[1] = false;
    if (Guidance.Engaged() && (!Fed(TEXT("TRIM AUTO")) || (!Fed(TEXT("CMD A")) && !Fed(TEXT("CMD B"))))) Guidance.Disengage();
    if (PedestalLight)
    {
        PedestalLight->SetIntensity(Setting(TEXT("FLOOD"))*.45f*Real);
        PedestalLight->SetVisibility(Inside() && SwitchOn(TEXT("FLOOD")) && Shows(*PedestalLight));
    }
    for (const auto& Pair : DeckMaterials)
    {
        const FName Finish = Pair.Key;
        if (auto* Material = Pair.Value)
        {
            // Screen gain follows the display knobs; printed panels their backlight.
            const FString Text = Finish.ToString();
            if (Text.StartsWith(TEXT("scr:PFD")))
                Material->SetScalarParameterValue(TEXT("Gain"),2.8*Level(Setting(TEXT("OUTBD DU BRT"))));
            else if (Text.StartsWith(TEXT("scr:ND")))
                Material->SetScalarParameterValue(TEXT("Gain"),2.8*Level(Setting(TEXT("INBD DU BRT"))));
            else if (Finish==TEXT("scr:EICAS"))
                Material->SetScalarParameterValue(TEXT("Gain"),2.8*Level(Setting(TEXT("CAPT UPPER BRT"))));
            else if (Finish==TEXT("scr:AUX"))
                Material->SetScalarParameterValue(TEXT("Gain"),2.8*Level(Setting(TEXT("FO UPPER BRT"))));
            else
                Material->SetScalarParameterValue(TEXT("Glow"),
                    (Text==TEXT("tex:OVERHEAD") || Text==TEXT("tex:IRS") ? .55 : .35)*Level(Setting(TEXT("BACKGROUND BRT")))*(PanelLights && Fed(TEXT("BACKGROUND BRT"))));
        }
    }
    // Annunciators dim with the lights switch.
    const float Glow = Setting(TEXT("LAMP TEST"))==2 ? .5f : 1.6f;
    for (const auto& Material : LampMaterials)
        if (Material) Material->SetScalarParameterValue(TEXT("Glow"),Glow);
}
