#pragma once
#include "CoreMinimal.h"

// The 737 NG's electrical network. Two engine generators, the auxiliary power unit and ground power feed two transfer
// buses, never two of them on one bus. Rectifiers make direct current from those, and the battery keeps the standby,
// battery and hot buses alive without them.
struct FJetElectrics
{
    enum ESource : uint8 { None, Idg1, Idg2, Apu, Ground, Sources };
    // The order of BUSES in overhead_layout.py.
    enum EBus : uint8 { Transfer1, Transfer2, Main, Galley, StandbyAc, Dc1, Dc2, StandbyDc, BatteryBus, SwitchedHot, Hot, Buses };
    enum EStandby : uint8 { FromBattery, Off, Auto };
    struct FInput
    {
        bool Ready[Sources] = {};       // at speed and connected to its breaker
        bool Air = false, Battery = false, Tie = true, Utility = true;
        int32 Standby = Auto;
        double Amps[Buses] = {};        // what the consumers ask for
        double Cranking = 0;            // amperes the auxiliary power unit's starter takes from the battery
    };
    static constexpr double Capacity = 48;      // ampere hours

    ESource Chosen[2] = {None,None};    // last selected by hand
    ESource Feed[2] = {None,None};
    bool Live[Buses] = {}, Rectifier[3] = {}, Weak = false, Discharging = false;
    double Load[Sources] = {}, RectifierAmps[3] = {}, BatteryAmps = 0, Charge = 100;

    bool Ac() const { return Live[Transfer1] || Live[Transfer2]; }
    bool Any() const { return Ac() || Live[BatteryBus] || Live[StandbyDc]; }
    bool Inverting() const { return Live[StandbyAc] && Inverter; }
    bool On(uint32 Mask) const
    {
        if (!Mask) return true;
        for (int32 I=0; I<Buses; ++I) if (Mask>>I & 1 && Live[I]) return true;
        return false;
    }
    double BatteryVolts() const
    {
        return Charge<=0 ? 0 : BatteryAmps>0 ? 27.6+FMath::Min(1.4,BatteryAmps*.03) : 22.6+Charge*.030+BatteryAmps*.007;
    }
    // Selecting a source takes the bus from whatever fed it.
    void Select(int32 Side,ESource Source) { Chosen[Side] = Source; }
    void Drop(ESource Source) { for (ESource& C : Chosen) if (C==Source) C = None; }

    void Step(const FInput& In,double Seconds)
    {
        const bool WasApu = In.Air && Chosen[0]==Apu && Chosen[1]==Apu && !In.Ready[Apu];
        for (ESource& C : Chosen) if (!In.Ready[C]) C = None;
        // An aircraft that took off on its auxiliary power unit gets its own generators when that stops.
        if (WasApu) for (int32 I=0; I<2; ++I) if (In.Ready[Idg1+I]) Chosen[I] = ESource(Idg1+I);
        for (int32 I=0; I<2; ++I)
        {
            Feed[I] = Chosen[I]!=None ? Chosen[I] : In.Tie ? Chosen[1-I] : None;
            Live[Transfer1+I] = Feed[I]!=None;
        }
        // One generator cannot carry the galleys as well.
        const bool Alone = Feed[0]==Feed[1] || Feed[0]==None || Feed[1]==None;
        Weak = Ac() && Alone && Feed[0]!=Ground && Feed[1]!=Ground;
        Live[Main] = Ac() && !(Weak && In.Air);
        Live[Galley] = Ac() && !Weak && In.Utility;
        Rectifier[0] = Live[Transfer1];
        Rectifier[1] = Live[Transfer2];
        Rectifier[2] = Ac();
        Live[Dc1] = Rectifier[0] || (In.Tie && Rectifier[2]);
        Live[Dc2] = Rectifier[1] || Rectifier[2];
        const bool Cell = Charge>0;
        const bool Forced = In.Standby==FromBattery;
        Live[Hot] = Cell;
        Live[SwitchedHot] = In.Battery && Cell;
        Live[BatteryBus] = Forced ? Cell : In.Battery && (Rectifier[2] || Cell);
        const bool Reserve = Cell && (Forced || In.Battery);
        const bool DcReserve = Forced || !Live[Dc1];
        Live[StandbyDc] = In.Standby!=Off && (DcReserve ? Reserve : true);
        Inverter = Forced || !Live[Transfer1];
        Live[StandbyAc] = In.Standby!=Off && (Inverter ? Reserve : true);

        auto Draw = [&](EBus Bus) { return Live[Bus] ? In.Amps[Bus] : 0; };
        double Cells = Draw(Hot)+Draw(SwitchedHot)+In.Cranking;
        double Dc[3] = {Draw(Dc1),Draw(Dc2),0};
        (Rectifier[2] && !Forced ? Dc[2] : Cells) += Draw(BatteryBus);
        (DcReserve ? Cells : Dc[0]) += Draw(StandbyDc);
        double Side[2] = {Draw(Transfer1)+.5*(Draw(Main)+Draw(Galley)),Draw(Transfer2)+.5*(Draw(Main)+Draw(Galley))};
        // 115 volts in, 28 volts out, with a little lost on the way.
        if (Inverter) Cells += Draw(StandbyAc)*115/28/.85; else Side[0] += Draw(StandbyAc);
        // The charger gives fifty amperes, then tapers as the battery fills.
        const double Charging = Rectifier[2] ? FMath::Min(50.,(100-Charge)*4+.6) : 0;
        // It also carries the hot buses; only a starter still draws on the battery itself.
        if (Rectifier[2] && !Forced && !(DcReserve || Inverter)) { Dc[2] += Cells-In.Cranking; Cells = In.Cranking; }
        BatteryAmps = Charging-Cells;
        if (!Cell && BatteryAmps<0) BatteryAmps = 0;
        Charge = FMath::Clamp(Charge+BatteryAmps*Seconds/36/Capacity,0.,100.);
        if (!Rectifier[0]) { Dc[2] += Dc[0]; Dc[0] = 0; }
        if (!Rectifier[1]) { Dc[2] += Dc[1]; Dc[1] = 0; }
        Dc[2] += Charging;
        for (int32 I=0; I<3; ++I) RectifierAmps[I] = Rectifier[I] ? Dc[I] : 0;
        const double Turn = 28./115/.85/3;
        Side[0] += RectifierAmps[0]*Turn;
        Side[1] += RectifierAmps[1]*Turn;
        Side[Live[Transfer2] ? 1 : 0] += RectifierAmps[2]*Turn;
        for (double& L : Load) L = 0;
        for (int32 I=0; I<2; ++I) if (Feed[I]!=None) Load[Feed[I]] += Side[I];

        // The caution waits longer the smaller the drain is.
        const double Drain = -BatteryAmps;
        const double Limits[3] = {5,15,100}, Waits[3] = {95,25,1.2};
        Discharging = false;
        for (int32 I=0; I<3; ++I)
        {
            Drained[I] = Drain>Limits[I] ? Drained[I]+Seconds : 0;
            Discharging |= Drained[I]>Waits[I];
        }
    }
private:
    bool Inverter = false;
    double Drained[3] = {};
};
