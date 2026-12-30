#include "DeckComputer.h"
#include "Handling.h"

double FDeckComputer::Distance(const FlightState& State,int32 Index) const
{
    const auto& Fix = Fixes[Index];
    return FVector2D(Fix.North-State.north,Fix.East-State.east).Size()/1852.;
}

double FDeckComputer::Bearing(const FlightState& State,int32 Index) const
{
    const auto& Fix = Fixes[Index];
    const double Angle = FMath::RadiansToDegrees(FMath::Atan2(Fix.East-State.east,Fix.North-State.north));
    return Angle<0 ? Angle+360 : Angle;
}

TArray<int32> FDeckComputer::Ways(int32 Kind)
{
    switch (Kind)
    {
    case ToTampere: return {2,11,12,13};
    case ToHelsinki: return {14,15,16,17,18,19};
    case Arrive24: return {11,12,13};
    case Arrive36: return {17,18,19};
    case Circuits: return {1,2,3,4,5,6,0};
    default: return {6,0};
    }
}

void FDeckComputer::Plan(int32 Kind,int32 Feet,int32 Knots)
{
    Active.Legs = Ways(Kind);
    Active.CruiseFeet = Feet;
    Active.CruiseKnots = Knots;
    Editing = Tracking = false;
    Leg = 0;
}

double FDeckComputer::Remaining(const FlightState& State,int32 Until) const
{
    if (!Active.Legs.IsValidIndex(Leg)) return 0;
    if (Until==INDEX_NONE) Until = Active.Legs.Num()-1;
    double Sum = Distance(State,Active.Legs[Leg]);
    for (int32 I=Leg+1; I<=Until; ++I)
    {
        const auto& A = Fixes[Active.Legs[I-1]];
        const auto& B = Fixes[Active.Legs[I]];
        Sum += FVector2D(B.North-A.North,B.East-A.East).Size()/1852;
    }
    return Sum;
}

double FDeckComputer::Course(const FlightState& State) const
{
    const auto& To = Fixes[Active.Legs[Leg]];
    const FVector2D Way = FVector2D(To.North,To.East)-From;
    if (!Tracking || Way.Size()<500) return Bearing(State,Active.Legs[Leg]);
    const FVector2D U = Way.GetSafeNormal();
    const double Off = FVector2D::CrossProduct(U,FVector2D(State.north,State.east)-From);
    const double Back = FMath::RadiansToDegrees(FMath::Atan2(Off,FMath::Max(900.,State.groundKnots*.5144*12)));
    return FMath::RadiansToDegrees(FMath::Atan2(U.Y,U.X))-FMath::Clamp(Back,-45.,45.);
}

double FDeckComputer::PathFeet(const FlightState& State) const
{
    double Feet = Active.CruiseFeet;
    for (int32 I=Leg; I<Active.Legs.Num(); ++I)
        if (const auto& Fix = Fixes[Active.Legs[I]]; Fix.Feet) Feet = FMath::Min(Feet,Fix.Feet+Remaining(State,I)*318.4);
    return Feet;
}

double FDeckComputer::ToDescent(const FlightState& State) const
{
    double Soonest = 1e9;
    for (int32 I=Leg; I<Active.Legs.Num(); ++I)
        if (const auto& Fix = Fixes[Active.Legs[I]]; Fix.Feet) Soonest = FMath::Min(Soonest,Remaining(State,I)-(Active.CruiseFeet-Fix.Feet)/318.4);
    return Soonest<1e8 ? Soonest : 0;
}

double FDeckComputer::PathKnots(const FlightState& State) const
{
    double Knots = Active.CruiseKnots;
    // 250 knots below ten thousand feet, slowing down in good time.
    const double Feet = (State.height-3.3)/.3048;
    if (Feet<10000 || PathFeet(State)<Active.CruiseFeet-50) Knots = FMath::Min(Knots,250+FMath::Max(0.,Feet-10300)/70);
    for (int32 I=Leg; I<Active.Legs.Num(); ++I)
        if (const auto& Fix = Fixes[Active.Legs[I]]; Fix.Knots) Knots = FMath::Min(Knots,Fix.Knots+FMath::Max(0.,Remaining(State,I)-1)*9);
    return FMath::Max(Knots,FMath::Min(double(Active.CruiseKnots),Handling::Manoeuvre(State.flaps,State.massKg)));
}

void FDeckComputer::Update(const FlightState& State)
{
    if (State.onGround || !Active.Legs.IsValidIndex(Leg)) { Tracking = false; return; }
    if (!Tracking) { From = {State.north,State.east}; Tracking = true; }
    const auto& To = Fixes[Active.Legs[Leg]];
    // Turns begin before the fix, so that they end on the next leg.
    double Lead = 0;
    if (Active.Legs.IsValidIndex(Leg+1))
    {
        const auto& Next = Fixes[Active.Legs[Leg+1]];
        const double Turn = FMath::Abs(FRotator::NormalizeAxis(FMath::RadiansToDegrees(FMath::Atan2(Next.East-To.East,Next.North-To.North))-State.track));
        const double Speed = State.groundKnots*.5144;
        Lead = FMath::Min(4.,(Speed*Speed/(9.81*FMath::Tan(FMath::DegreesToRadians(22.)))*FMath::Tan(FMath::DegreesToRadians(FMath::Min(Turn,140.)/2))+Speed*3)/1852);
    }
    if (Distance(State,Active.Legs[Leg])<FMath::Max(.35,Lead))
    {
        From = {To.North,To.East};
        ++Leg;
    }
}

void FDeckComputer::Press(int32 Side,const FString& Key)
{
    FDeckCdu& Unit = Cdu[Side];
    const bool HadMessage = !Unit.Message.IsEmpty();
    Unit.Message.Reset();
    if (Key==TEXT("SP")) { Unit.Scratch+=TEXT(" "); return; }
    if (Key==TEXT("+/-"))
    {
        if (Unit.Scratch.StartsWith(TEXT("-"))) Unit.Scratch.RightChopInline(1);
        else Unit.Scratch = TEXT("-")+Unit.Scratch;
        return;
    }
    if (Key.Len()==1)
    {
        if (Unit.Scratch.Len()<20) Unit.Scratch+=Key;
        return;
    }
    if (Key==TEXT("CLR"))
    {
        if (!HadMessage) Unit.Scratch.LeftChopInline(1);
        return;
    }
    if (Key==TEXT("DEL"))
    {
        Unit.Scratch = TEXT("DELETE");
        return;
    }
    if (Key==TEXT("EXEC"))
    {
        if (!Editing) return;
        if (Modified.Legs.IsEmpty() && !Active.Legs.IsEmpty())
        {
            Unit.Message = TEXT("ROUTE EMPTY");
            return;
        }
        Active = Modified;
        Tracking = false;
        Leg = 0;
        Editing = false;
        return;
    }
    if (Key==TEXT("BRT+") || Key==TEXT("BRT-"))
    {
        Unit.Brightness = FMath::Clamp(Unit.Brightness+(Key==TEXT("BRT+") ? .1f : -.1f),.2f,1.5f);
        return;
    }
    if (Key==TEXT("PREV PAGE") || Key==TEXT("NEXT PAGE"))
    {
        const auto& Route = Editing ? Modified : Active;
        const int32 LastPage = Unit.Page==TEXT("FIX") ? (UE_ARRAY_COUNT(Fixes)-1)/5 : Route.Legs.Num()/5;
        Unit.Offset = FMath::Clamp(Unit.Offset+(Key==TEXT("NEXT PAGE") ? 1 : -1),0,LastPage);
        return;
    }
    if ((!Key.StartsWith(TEXT("L")) && !Key.StartsWith(TEXT("R"))) ||
        Key.Len()!=2 || !FChar::IsDigit(Key[1]))
    {
        Unit.Page = Key;
        Unit.Offset = 0;
        return;
    }
    const int32 Row = Key[1]-'1';
    const bool Left = Key[0]=='L';
    const auto& Route = Editing ? Modified : Active;
    const int32 Index = Unit.Offset*5+Row;
    if (Row==5)
    {
        if (!Left && Editing) { Press(Side,TEXT("EXEC")); return; }
        if (Left && Editing) Editing = false;
        else Unit.Page = Left ? TEXT("MENU") : TEXT("LEGS");
        Unit.Offset = 0;
        return;
    }
    if (Unit.Page==TEXT("MENU"))
    {
        const TCHAR* Pages[][2] = {{TEXT("INIT REF"),TEXT("PROG")},{TEXT("RTE"),TEXT("LEGS")},
            {TEXT("CLB"),TEXT("CRZ")},{TEXT("DES"),TEXT("FIX")},{TEXT("DEP ARR"),TEXT("HOLD")}};
        Unit.Page = Pages[Row][Left ? 0 : 1];
        Unit.Offset = 0;
        return;
    }
    if (Unit.Page==TEXT("FIX"))
    {
        if (Index<UE_ARRAY_COUNT(Fixes)) Unit.Scratch = Fixes[Index].Name;
        return;
    }
    if (Unit.Page==TEXT("DEP ARR"))
    {
        if (Row<3)
        {
            Modified = Route;
            static const int32 Offered[3][2] = {{Circuits,Straight},{ToTampere,ToHelsinki},{Arrive24,Arrive36}};
            Modified.Legs = Ways(Offered[Row][Left ? 0 : 1]);
            Editing = true;
            Unit.Page = TEXT("LEGS");
            Unit.Offset = 0;
        }
        return;
    }
    if (Unit.Page==TEXT("INIT REF") || Unit.Page==TEXT("CRZ") || Unit.Page==TEXT("CLB") || Unit.Page==TEXT("DES"))
    {
        if (Row>0) return;
        if (Unit.Scratch.IsEmpty())
        {
            Unit.Scratch = FString::FromInt(Left ? Route.CruiseFeet : Route.CruiseKnots);
            return;
        }
        const int32 Value = FCString::Atoi(*Unit.Scratch);
        if (!Unit.Scratch.IsNumeric() || (Left ? Value<500 || Value>35000 : Value<150 || Value>330))
        {
            Unit.Message = TEXT("INVALID ENTRY");
            return;
        }
        Modified = Route;
        if (Left) Modified.CruiseFeet = Value;
        else Modified.CruiseKnots = Value;
        Editing = true;
        Unit.Scratch.Reset();
        return;
    }
    if (Unit.Page!=TEXT("RTE") && Unit.Page!=TEXT("LEGS")) return;
    if (Index>Route.Legs.Num()) return;
    if (Unit.Scratch.IsEmpty())
    {
        if (Route.Legs.IsValidIndex(Index)) Unit.Scratch = Fixes[Route.Legs[Index]].Name;
        return;
    }
    Modified = Route;
    if (Unit.Scratch==TEXT("DELETE"))
    {
        if (!Modified.Legs.IsValidIndex(Index)) return;
        Modified.Legs.RemoveAt(Index);
    }
    else
    {
        int32 Fix = INDEX_NONE;
        for (int32 I=0;I<UE_ARRAY_COUNT(Fixes);++I)
            if (Unit.Scratch==Fixes[I].Name) Fix = I;
        if (Fix==INDEX_NONE)
        {
            Unit.Message = TEXT("NOT IN DATABASE");
            return;
        }
        if (Left) Modified.Legs.Insert(Fix,Index);
        else if (Modified.Legs.IsValidIndex(Index)) Modified.Legs[Index] = Fix;
        else Modified.Legs.Add(Fix);
    }
    Unit.Scratch.Reset();
    Editing = true;
}

void FDeckComputer::Page(int32 Side,const FlightState& State,TArray<FString>& Rows) const
{
    const auto& Unit = Cdu[Side];
    const auto& Route = Editing ? Modified : Active;
    Rows.SetNum(8);
    Rows[0] = (Editing ? TEXT("MOD  ") : TEXT("ACT  "))+Unit.Page;
    Rows[6] = Editing ? TEXT("<ERASE        EXEC>") : TEXT("<MENU         LEGS>");
    Rows[7] = Unit.Message.IsEmpty() ? Unit.Scratch : Unit.Message;
    if (Unit.Page==TEXT("MENU"))
    {
        Rows[1]=TEXT("<INIT REF     PROG>");
        Rows[2]=TEXT("<RTE          LEGS>");
        Rows[3]=TEXT("<CLB           CRZ>");
        Rows[4]=TEXT("<DES           FIX>");
        Rows[5]=TEXT("<DEP ARR      HOLD>");
    }
    else if (Unit.Page==TEXT("FIX") || Unit.Page==TEXT("LEGS") || Unit.Page==TEXT("RTE"))
    {
        const bool Database = Unit.Page==TEXT("FIX");
        Rows[0]+=FString::Printf(TEXT("  %d"),Unit.Offset+1);
        for (int Row=0; Row<5; ++Row)
        {
            const int32 Index = Unit.Offset*5+Row;
            if (Database && Index>=UE_ARRAY_COUNT(Fixes)) break;
            if (!Database && !Route.Legs.IsValidIndex(Index))
            {
                Rows[Row+1] = TEXT("<-----");
                break;
            }
            const int32 Fix = Database ? Index : Route.Legs[Index];
            Rows[Row+1] = FString::Printf(TEXT("<%-6s %03d  %4.1fNM"),Fixes[Fix].Name,
                FMath::RoundToInt32(Bearing(State,Fix))%360,Distance(State,Fix));
        }
    }
    else if (Unit.Page==TEXT("DEP ARR"))
    {
        Rows[1]=TEXT("<CIRCUIT   FINAL>");
        Rows[2]=TEXT("<TO EFTP  TO EFHK>");
        Rows[3]=TEXT("<EFTP 24  EFHK 36>");
        Rows[4]=TEXT("ILS 110.10  110.30");
    }
    else if (Unit.Page==TEXT("PROG"))
    {
        Rows[1] = Active.Legs.IsValidIndex(Leg) ?
            FString::Printf(TEXT("%s  %.1f NM"),Fixes[Active.Legs[Leg]].Name,Distance(State,Active.Legs[Leg])) :
            TEXT("NO ACTIVE LEG");
        const double Down = ToDescent(State);
        Rows[2] = !Active.Legs.IsValidIndex(Leg) ? FString::Printf(TEXT("GS %.0f   TAS %.0f"),State.groundKnots,State.trueKnots) :
            FString::Printf(TEXT("DEST %.0f  %s"),Remaining(State),Down>.5 ? *FString::Printf(TEXT("T/D %.0fNM"),Down) : TEXT("DESCEND"));
        Rows[3] = FString::Printf(TEXT("FUEL %.0f KG"),State.fuelKg);
        Rows[4] = FString::Printf(TEXT("FLOW %.0f KG/H"),State.flowKgHour[0]+State.flowKgHour[1]);
        Rows[5] = FString::Printf(TEXT("ALT %.0f FT"),(State.height-3.3)/.3048);
    }
    else if (Unit.Page==TEXT("HOLD"))
    {
        Rows[1]=TEXT("HOLD AT CURRENT FIX");
        Rows[2]=TEXT("MANUAL FLIGHT");
        Rows[3]=FString::Printf(TEXT("TRK %03d TRUE"),FMath::RoundToInt32(State.track)%360);
    }
    else
    {
        Rows[1] = FString::Printf(TEXT("<%d FT   %d KT>"),Route.CruiseFeet,Route.CruiseKnots);
        Rows[2] = FString::Printf(TEXT("FUEL %.0f KG"),State.fuelKg);
        Rows[3] = FString::Printf(TEXT("TAT %+.0f C"),State.totalAirC);
        Rows[4] = FString::Printf(TEXT("FLAPS %d"),Handling::FlapDegrees(State.flaps));
        Rows[5] = FString::Printf(TEXT("GS %.0f KT"),State.groundKnots);
    }
}
