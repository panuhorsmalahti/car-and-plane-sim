// Radio navigation, radio messages, inertial reference and flight deck audio.
#include "Airliner.h"
#include "Navaids.h"
#include "HelsinkiTraffic.h"
#include "SynthSound.h"
#include "SimGameMode.h"
#include "Helsinki.h"
#include "CanvasItem.h"
#include "RenderUtils.h"
#include "GameFramework/PlayerController.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"

namespace
{
    const FNavaid* Tuned(int32 Frequency)
    {
        for (const auto& Station : Navaids)
            if (Station.Frequency==Frequency) return &Station;
        return nullptr;
    }

    // Dots are one unit, dashes three; one unit between marks and three between letters.
    uint64 Keyed(const TCHAR* Morse,int32& Units)
    {
        uint64 Code = 0;
        Units = 0;
        for (const TCHAR* C=Morse;*C;++C)
        {
            if (*C==TEXT(' ')) { Units += 2; continue; }
            const int32 Length = *C==TEXT('-') ? 3 : 1;
            for (int32 I=0;I<Length && Units<64;++I) Code |= 1ull<<Units++;
            ++Units;
        }
        return Code;
    }
}

const FRunwayEnd* AAirliner::Beam(int32 Side) const
{
    const auto* Station = BusPowered() && Fed(Side ? TEXT("NAV2") : TEXT("NAV1")) ? Tuned(Frequencies[4+Side*2]) : nullptr;
    return Station && Station->Beam && Station->Beam->Covers(State.north,State.east) ? Station->Beam : nullptr;
}

bool AAirliner::Listening(const TCHAR* Source) const
{
    return BusPowered() && Fed(Source) && ((Fed(TEXT("CAPT MIC")) && SwitchOn(*FString::Printf(TEXT("CAPT MIC %s"),Source))) ||
        (Fed(TEXT("FO MIC")) && SwitchOn(*FString::Printf(TEXT("FO MIC %s"),Source))));
}

bool AAirliner::AttitudeValid(int32 Side) const
{
    const int32 Mode = Setting(Side ? TEXT("IRS R") : TEXT("IRS L"));
    return Mode==3 ? IrsAlign[Side]>.25 : Mode>0 && IrsAlign[Side]>=1;
}

bool AAirliner::NavigationValid(int32 Side) const
{
    return Setting(Side ? TEXT("IRS R") : TEXT("IRS L"))==2 && IrsAlign[Side]>=1;
}

// Rain freezes nothing here, but water in an unheated probe spoils the airspeed.
bool AAirliner::AirspeedUnreliable(int32 Side) const
{
    return Raining && State.knots>40 && !SwitchOn(Side ? TEXT("PROBE B") : TEXT("PROBE A"));
}

FString AAirliner::RadioMessage(int32 Radio) const
{
    if (!Fed(Radio ? TEXT("COM2") : TEXT("COM1"))) return FString();
    const int32 Frequency = Frequencies[Radio*2];
    const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
    const FRunwayEnd& Field_ = EndAt(State.north,State.east);
    if (Frequency==Field_.Atis && Game)
    {
        const FVector Wind = Game->Weather.Wind(10);
        const auto& Sky = Game->Weather;
        const FWeatherState Field = Sky.At(FVector2D(Field_.North*100,Helsinki::Runway+Field_.East*100));
        const TCHAR* Surface = Sky.Frozen() ? (Field.Road>.6f ? TEXT(" Runway covered with dry snow, braking action poor.") : TEXT(" Runway swept, patches of ice, braking action medium.")) :
            Field.Pools>.35f ? TEXT(" Runway wet, water patches.") : Field.Wetness>.2f ? TEXT(" Runway wet.") : TEXT("");
        const int32 From = (FMath::RoundToInt32(FMath::RadiansToDegrees(FMath::Atan2(-Wind.Y,-Wind.X))/10)*10+360)%360;
        return FString::Printf(TEXT("%s ATIS: %s in use. Wind %03d at %.0f knots. %s.%s Temperature %s%.0f. QNH %.0f."),
            Field_.Town,Field_.Spoken,From ? From : 360,Wind.Size2D()*1.944,Field.Mist>.3 ? TEXT("Visibility 800 metres in fog") :
            Field.Rain>.3 ? (Sky.Frozen() ? TEXT("Visibility 1500 metres in snow") : TEXT("Visibility 4000 metres in rain")) : TEXT("CAVOK"),Surface,
            Sky.TemperatureC(Field)<-.5 ? TEXT("minus ") : TEXT(""),FMath::Abs(Sky.TemperatureC(Field)),Game->Weather.PressureHpa());
    }
    const int32 Code = (SquawkHigh/8)*1000+(SquawkHigh%8)*100+(SquawkLow/8)*10+SquawkLow%8;
    const auto Says = [&Field_](const TCHAR* Words) { return FString(Field_.Town)+TEXT(" ")+Words; };
    if (Frequency==Field_.Tower)
    {
        if (Setting(TEXT("XPDR MODE"))==0 || !Fed(TEXT("XPDR"))) return Says(TEXT("Tower: we have no transponder, squawk mode charlie."));
        if (Code==7700) return Says(*FString::Printf(TEXT("Tower: roger your mayday, %s is yours."),Field_.Spoken));
        if (Code==7600) return Says(TEXT("Tower: radio failure observed, watch for light signals."));
        if (Code==7500) return Says(TEXT("Tower: squawk 7500 received."));
        const FString Ident = FlightSeconds<IdentUntil ? TEXT(" Ident observed.") : TEXT("");
        return FString::Printf(TEXT("%s Tower: squawk %04d observed, %s.%s"),Field_.Town,Code,
            State.onGround ? TEXT("call ready for departure") : TEXT("radar contact"),*Ident);
    }
    if (Frequency==Field_.Taxi) return Says(*(State.onGround ? FString::Printf(TEXT("Ground: taxi to holding point %s."),Field_.Spoken) :
        FString::Printf(TEXT("Ground: you are airborne, contact tower on %.3f."),Field_.Tower/1000.)));
    return FString();
}

// Crew and ground staff answer on whichever interphone channel is open.
FString AAirliner::Interphone() const
{
    if (!Fed(TEXT("INTERPHONE"))) return FString();
    if (Listening(TEXT("FLT")))
    {
        // The first officer reads out what still needs attention.
        TArray<FString> Items;
        if (!SwitchOn(TEXT("YAW DAMPER"))) Items.Add(TEXT("yaw damper off"));
        if (!SwitchOn(TEXT("WINDOW L")) || !SwitchOn(TEXT("WINDOW R"))) Items.Add(TEXT("window heat off"));
        if (!SwitchOn(TEXT("PROBE A")) || !SwitchOn(TEXT("PROBE B"))) Items.Add(TEXT("probe heat off"));
        if (!SwitchOn(TEXT("SEAT BELTS"))) Items.Add(TEXT("seat belt sign off"));
        if (!SwitchOn(TEXT("POSITION"))) Items.Add(TEXT("position lights off"));
        if (State.onGround && Controls.flaps<.01) Items.Add(TEXT("flaps up"));
        return TEXT("First officer: ")+(Items.IsEmpty() ? FString(TEXT("checklist complete.")) :
            FString::Join(Items,TEXT(", "))+TEXT("."));
    }
    if (Listening(TEXT("CAB")))
        return FString::Printf(TEXT("Cabin crew: cabin is %.0f degrees, %s."),CabinTemperature,
            CabinAltitude>10000 ? TEXT("oxygen masks have dropped") : SwitchOn(TEXT("SEAT BELTS")) ?
            TEXT("secure") : TEXT("passengers are moving about"));
    if (Listening(TEXT("PA")))
        return State.onGround ? TEXT("PA: welcome aboard, please fasten your seat belts.") :
            State.climbFpm<-500 ? TEXT("PA: we are descending, cabin crew prepare for landing.") :
            TEXT("PA: this is your captain, we are airborne.");
    if (Listening(TEXT("SVC")))
        return !Parked ? TEXT("Ground crew: no answer, you are moving.") : SwitchOn(TEXT("PARK BRAKE")) ?
            TEXT("Ground crew: brakes set, ground power and air available.") :
            TEXT("Ground crew: chocks in, please set the parking brake.");
    return FString();
}

void AAirliner::DrawWindowFog(AHUD& Hud,UCanvas& Canvas) const
{
    auto* PC = Cast<APlayerController>(GetController());
    if (!PC || !Inside()) return;
    // Without oxygen the sight goes grey and narrow, then dark.
    if (Hypoxia>.35)
        Hud.DrawRect(FLinearColor(0,0,0,float(FMath::Square(FMath::Min(1.,(Hypoxia-.35)/.6))*.985)),0,0,Canvas.SizeX,Canvas.SizeY);
    for (int32 Side=0;Side<2;++Side)
    {
        if (WindowFog[Side]<.02) continue;
        const double S = Side ? 1 : -1;
        const FVector Corners[] = {{1539,S*3,144},{1539,S*68,144},{1501,S*64,180},{1507,S*3,182}};
        FVector2D P[4];
        bool Visible = true;
        for (int32 I=0;I<4;++I)
            Visible &= PC->ProjectWorldLocationToScreen(GetActorTransform().TransformPosition(Corners[I]),P[I],true);
        if (!Visible) continue;
        const FLinearColor Mist(.72f,.76f,.8f,float(WindowFog[Side]*.7));
        for (int32 Half=0;Half<2;++Half)
        {
            FCanvasTriangleItem Item(P[0],P[Half+1],P[Half+2],GWhiteTexture);
            Item.SetColor(Mist);
            Item.BlendMode = SE_BLEND_Translucent;
            Canvas.DrawItem(Item);
        }
    }
}

bool AAirliner::Hears(int32 Frequency) const
{
    for (int32 Radio=0;Radio<2;++Radio)
        if (Frequencies[Radio*2]==Frequency && Fed(Radio ? TEXT("COM2") : TEXT("COM1")) && Listening(Radio ? TEXT("VHF2") : TEXT("VHF1"))) return true;
    return false;
}

void AAirliner::Call()
{
    const int32 Radio = Listening(TEXT("VHF1")) ? 0 : Listening(TEXT("VHF2")) ? 1 : INDEX_NONE;
    auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
    const int32 Tuned_ = Radio==INDEX_NONE ? 0 : Frequencies[Radio*2];
    const bool Emergency = SquawkHigh/8==7 && SquawkLow==0 && SquawkHigh%8>=5;
    // The tower and ground answer what is asked; the rest have one thing to say.
    if (BusPowered() && Game && Game->Traffic && (Tuned_==EndAt(State.north,State.east).Tower || Tuned_==EndAt(State.north,State.east).Taxi) && !Emergency && Setting(TEXT("XPDR MODE")))
    {
        Game->Traffic->Tower.Request(*this,*Game->Traffic);
        SquelchUntil = FlightSeconds+1;
        ClickFeedback = TEXT("Transmitting");
        return;
    }
    FString Reply = Radio==INDEX_NONE ? Interphone() : RadioMessage(Radio);
    if (!BusPowered()) Reply.Reset();
    else if (Reply.IsEmpty()) Reply = TEXT("No reply on this frequency.");
    LastMessage = Reply;
    MessageUntil = FlightSeconds+9;
    MessageRepeat = FlightSeconds+45;
    SquelchUntil = FlightSeconds+1;
    ClickFeedback = BusPowered() ? TEXT("Transmitting") : TEXT("Bus off");
}

void AAirliner::OperateExtra(const FDeckHit& Hit,int32 Direction)
{
    const FString& Key = Hit.Key;
    if (Key==TEXT("STBY BARO"))
    {
        StandbyBaro = Direction ? FMath::Clamp(StandbyBaro+Direction,950,1050) : 1013;
        ClickFeedback = FString::Printf(TEXT("Standby %d hPa"),StandbyBaro);
    }
    else if (Direction) return;
    else if (Key==TEXT("CHRONO"))
    {
        // One button: start, then stop, then back to zero.
        if (ChronoState==0) ChronoStart = FlightSeconds;
        if (ChronoState==1) ChronoHeld = FlightSeconds-ChronoStart;
        ChronoState = (ChronoState+1)%3;
        if (ChronoState==0) ChronoHeld = 0;
        ClickFeedback = ChronoState==1 ? TEXT("Chronometer running") : ChronoState==2 ?
            TEXT("Chronometer stopped") : TEXT("Chronometer reset");
    }
    else if (Key==TEXT("AP"))
    {
        if (Guided) ToggleCircuit();
        Guidance.Disengage();
        ClickFeedback = TEXT("Autopilot disengaged");
    }
    else if (Key==TEXT("PTT"))
    {
        Call();
    }
    else if (!BusPowered() || !SwitchOn(TEXT("TRIM ELEC"))) ClickFeedback = TEXT("Electric trim is cut out");
    else
    {
        Controls.trim = FMath::Clamp(Controls.trim+(Key==TEXT("TRIM UP") ? .025 : -.025),-1.,1.);
        ClickFeedback = FString::Printf(TEXT("Trim %.1f"),Controls.trim*10);
    }
}

void AAirliner::UpdateAvionics(float Seconds)
{
    UpdateOxygen(Seconds);
    const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
    if (Game && Game->Traffic && Seconds>0)
    {
        const TArray<FTransform> Places = Game->Traffic->FlightPlaces();
        for (int32 I=0;I<Places.Num();++I)
        {
            const double Z = Places[I].GetLocation().Z/100;
            FVector2D& Rate = Climbing.FindOrAdd(I,FVector2D(Z,0));
            Rate = {Z,FMath::Lerp(Rate.Y,FMath::Clamp((Z-Rate.X)/Seconds,-30.,30.),FMath::Min(1.f,Seconds))};
        }
    }
    Raining = Game && Game->Weather.Rain>.5;
    // Cold or wet air clouds an unheated window; heat clears it quickly.
    const bool Damp = State.totalAirC<0 || (Game && (Game->Weather.Rain>.3 || Game->Weather.Mist>.3));
    for (int32 I=0;I<2;++I)
    {
        const bool Heated = SwitchOn(I ? TEXT("WINDOW R") : TEXT("WINDOW L"));
        WindowFog[I] = FMath::Clamp(WindowFog[I]+Seconds*(Heated ? -.2 : SwitchOn(I ? TEXT("WSHLD AIR R") : TEXT("WSHLD AIR L")) && PackRunning(I) ? -.07 : Damp ? .06 : -.03),0.,1.);
    }
    for (int32 I=0;I<2;++I)
    {
        const FName Unit = I ? TEXT("IRS R") : TEXT("IRS L");
        const int32 Mode = Fed(Unit) ? Setting(Unit) : 0;
        if (Mode==0) { IrsAlign[I] = 0; IrsFault[I] = false; }
        else if (IrsAlign[I]<1 && !IrsFault[I])
        {
            // Alignment needs a stationary aircraft; time is shortened from the real ten minutes.
            if (Mode!=3 && !Parked) { IrsFault[I] = true; IrsAlign[I] = 0; }
            else IrsAlign[I] = FMath::Min(1.,IrsAlign[I]+Seconds/20.);
        }
    }

    // Messages appear when what is being heard changes, and repeat now and then.
    FString Heard;
    for (int32 Radio=0;Radio<2 && Heard.IsEmpty();++Radio)
        if (Listening(Radio ? TEXT("VHF2") : TEXT("VHF1"))) Heard = RadioMessage(Radio);
    if (Game && Game->Traffic)
        for (int32 Frequency : {int32(FTower::Tower),int32(FTower::Ground)})
            if (const FString Said = Hears(Frequency) ? Game->Traffic->Tower.Heard(Frequency) : FString(); !Said.IsEmpty()) Heard = Said;
    if (const FString Crew = Interphone(); !Crew.IsEmpty()) Heard = Crew;
    if (Heard!=LastMessage || FlightSeconds>MessageRepeat)
    {
        LastMessage = Heard;
        MessageUntil = FlightSeconds+9;
        MessageRepeat = FlightSeconds+45;
    }

    const bool Caution = LampOn(TEXT("CAUTION L"));
    const int32 Signs = SwitchOn(TEXT("SEAT BELTS"))+2*SwitchOn(TEXT("NO SMOKING"));
    if (!DeckAudio) return;
    if ((Caution && !CautionSounding) || Signs!=CabinSigns) { if (Fed(TEXT("CHIME"))) ++DeckAudio->Chimes; }
    CautionSounding = Caution;
    CabinSigns = Signs;
    const bool Occupied = Inside() && IsPlayerControlled();
    DeckAudio->Gain.Store(Occupied ? 1.f : 0.f);
    DeckAudio->Power.Store(Power.Ac());
    DeckAudio->Air.Store(float(FMath::Max(double(State.knots),0.)*.514444));
    const auto* World = GetWorld()->GetAuthGameMode<ASimGameMode>();
    DeckAudio->Rain.Store(World && !World->Falling().Covered(GetActorLocation()) ? World->Weather.Liquid() : 0.f);
    float Stroke = 0;
    for (const FWiper& Blade : WiperStrokes)
        if (Blade.Into<Blade.Beat) Stroke = FMath::Max(Stroke,float(FMath::Abs(FMath::Sin(UE_DOUBLE_TWO_PI*Blade.Into/Blade.Beat))));
    DeckAudio->Wipe.Store(Stroke);
    DeckAudio->Bell.Store(Occupied && FireAlarm() && !Silenced && BusPowered() && Fed(TEXT("FIRE BELL")));
    DeckAudio->Breath.Store(!Occupied || OxygenPsi<=0 ? 0.f : OxygenTest!=0 ? 2.f : MaskOn(0) ? 1.f : 0.f);
    DeckAudio->Horn.Store(Occupied && GearHorn() && !HornSilenced && Fed(TEXT("GEAR HORN")));
    DeckAudio->Shaker.Store(Occupied && StickShaker());
    // The clacker warns from 340 knots or Mach 0.82.
    DeckAudio->Clack.Store(Occupied && (FlightSeconds<ClackUntil || (!State.onGround && Power.Ac() && (State.knots>340 || State.trueKnots>.82*661.5*FMath::Sqrt(FMath::Max(.7,(Controls.temperatureC-State.height*.0065+273.15)/288.15))))));
    float Static = 0;
    for (const TCHAR* Source : {TEXT("VHF1"),TEXT("VHF2"),TEXT("FLT"),TEXT("CAB"),TEXT("PA"),TEXT("SVC")})
        if (Listening(Source)) Static = .25f;
    if (!Heard.IsEmpty() && FlightSeconds<MessageUntil) Static = .8f;
    if (FlightSeconds<SquelchUntil) Static = 1.5f;
    DeckAudio->Hiss.Store(Occupied ? Static : 0.f);
    // The selected igniters tick while a starter is turning.
    const bool Starting = (Requested[0] && Cranking[0]) || (Requested[1] && Cranking[1]);
    IgniterClock += Seconds;
    const double Spacing = Setting(TEXT("IGNITION"))==1 ? .14 : .28;
    if (Starting && Occupied && IgniterClock>Spacing)
    {
        IgniterClock = 0;
        ++DeckAudio->Clicks;
    }
    const FNavaid* Ident = nullptr;
    for (int32 I=0;I<2;++I)
        if (Listening(I ? TEXT("NAV2") : TEXT("NAV1")))
            if (const auto* Station = Tuned(Frequencies[4+I*2])) Ident = Station;
    int32 Units = 0;
    const uint64 Code = Ident && Occupied ? Keyed(Ident->Morse,Units) : 0;
    DeckAudio->Morse.Store(Code);
    DeckAudio->MorseUnits.Store(Units);
}

void AAirliner::DrawRadio(AHUD& Hud,float Width) const
{
    if (LastMessage.IsEmpty() || FlightSeconds>=MessageUntil) return;
    float W,H;
    Hud.GetTextSize(LastMessage,W,H);
    Hud.DrawRect(FLinearColor(0,0,0,.6f),(Width-W)/2-10,18,W+20,H+8);
    Hud.DrawText(LastMessage,FLinearColor(.75f,.9f,1.f),(Width-W)/2,22);
}

// Aircraft that answer the transponder: open far away, filled within six miles, amber when they come close, with their
// height above or below in hundreds of feet and an arrow while they climb or descend.
void AAirliner::DrawTraffic(UCanvas* Canvas,int32 Side,const FVector2D& Centre,double Radius) const
{
    const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
    if (!Game || !Game->Traffic) return;
    UFont* Font = GEngine->GetSmallFont();
    const FVector Here = GetActorLocation();
    const double Rad = FMath::DegreesToRadians(State.track), Scale = Radius/(MapRange[Side]*1852.);
    const TArray<FTransform> Places = Game->Traffic->FlightPlaces();
    for (int32 I=0;I<Places.Num();++I)
    {
        const FVector Apart = (Places[I].GetLocation()-Here)/100;
        // Those on the ground do not answer.
        if (Places[I].GetLocation().Z/100-Game->Land.Top(FVector2D(Places[I].GetLocation()))/100<120) continue;
        const FVector2D P = Centre+FVector2D(Apart.Y*FMath::Cos(Rad)-Apart.X*FMath::Sin(Rad),-Apart.X*FMath::Cos(Rad)-Apart.Y*FMath::Sin(Rad))*Scale;
        if (P.X<20 || P.X>748 || P.Y<110 || P.Y>705) continue;
        const double Miles = Apart.Size2D()/1852, Feet = Apart.Z/.3048;
        if (FMath::Abs(Feet)>9000) continue;
        const bool Close = !State.onGround && Miles<3.3 && FMath::Abs(Feet)<850, Near = Miles<6 && FMath::Abs(Feet)<1200;
        const FLinearColor Ink = Close ? FLinearColor(.36f,.168f,.016f) : FLinearColor(.33f,.34f,.35f);
        if (Close) for (int32 A=0;A<18;++A)
        {
            const double T = A*UE_DOUBLE_PI/9;
            Canvas->K2_DrawLine(P,P+FVector2D(FMath::Cos(T),FMath::Sin(T))*10,4,Ink);
        }
        else for (int32 A=0;A<(Near ? 6 : 1);++A)
        {
            const double R = 11-A*2;
            const FVector2D C[] = {P-FVector2D(0,R),P+FVector2D(R,0),P+FVector2D(0,R),P-FVector2D(R,0)};
            for (int32 K=0;K<4;++K) Canvas->K2_DrawLine(C[K],C[(K+1)%4],3,Ink);
        }
        const float Size = 22.f/FMath::Max(1.f,Font->GetMaxCharHeight());
        Canvas->K2_DrawText(Font,FString::Printf(TEXT("%+03d"),FMath::RoundToInt32(Feet/100)),P+FVector2D(0,Feet>=0 ? -25 : 25),{Size,Size},Ink,0,FLinearColor::Transparent,FVector2D::ZeroVector,true,true);
        const FVector2D* Rate = Climbing.Find(I);
        if (Rate && FMath::Abs(Rate->Y)>2.5)
        {
            const double Up = Rate->Y>0 ? -1 : 1;
            const FVector2D Tip = P+FVector2D(20,12*Up);
            Canvas->K2_DrawLine(P+FVector2D(20,-12*Up),Tip,3,Ink);
            for (double S : {-1.,1.}) Canvas->K2_DrawLine(Tip,Tip+FVector2D(6*S,-8*Up),3,Ink);
        }
    }
}

// Drawn over the finished primary flight or navigation display.
void AAirliner::DrawRadioAids(UCanvas* Canvas,int32 Side,bool Primary)
{
    if (!Canvas) return;
    UFont* Font = GEngine->GetSmallFont();
    auto Text = [&](double X,double Y,const FString& Value,float Height,FLinearColor Color)
    {
        const float Scale = Height/FMath::Max(1.f,Font->GetMaxCharHeight());
        Canvas->K2_DrawText(Font,Value,{X,Y},{Scale,Scale},Color,0,FLinearColor::Transparent,
            FVector2D::ZeroVector,true,true);
    };
    auto Cover = [&](double X,double Y,double W,double H)
    {
        Canvas->K2_DrawTexture(nullptr,{X,Y},{W,H},FVector2D::ZeroVector,FVector2D::UnitVector,
            FLinearColor(.001f,.002f,.004f),BLEND_Opaque);
    };
    auto Diamond = [&](double X,double Y)
    {
        const FVector2D C(X,Y), Across(11,0), Down(0,11);
        const FLinearColor Magenta(.41f,.028f,.32f);
        Canvas->K2_DrawLine(C-Down,C+Across,4,Magenta);
        Canvas->K2_DrawLine(C+Across,C+Down,4,Magenta);
        Canvas->K2_DrawLine(C+Down,C-Across,4,Magenta);
        Canvas->K2_DrawLine(C-Across,C-Down,4,Magenta);
    };
    const FLinearColor White(.38f,.4f,.42f), Amber(.42f,.18f,.008f), Green(.025f,.38f,.105f);
    const auto* Station = BusPowered() && Fed(Side ? TEXT("NAV2") : TEXT("NAV1")) ? Tuned(Frequencies[4+Side*2]) : nullptr;
    const double North = State.north, East = State.east;
    const double Distance = Station ? FVector2D(Station->North-North,Station->East-East).Size()/1852. : 0;
    if (Primary)
    {
        if (!AttitudeValid(Side))
        {
            Cover(178,96,412,498);
            Text(384,338,TEXT("ATT"),56,Amber);
        }
        if (AirspeedUnreliable(Side))
        {
            Cover(20,120,140,440);
            Text(90,340,TEXT("IAS DISAGREE"),26,Amber);
        }
        if (FlightPath[Side] && AttitudeValid(Side))
        {
            const bool Moving = State.groundKnots>30;
            const double Path = Moving ? FMath::RadiansToDegrees(FMath::Atan2(State.climbFpm*.00508,State.groundKnots*.5144)) : State.pitch;
            const double Drift = Moving ? FRotator::NormalizeAxis(State.track-State.heading) : 0;
            const FVector2D C(384+FMath::Clamp(Drift*11,-150.,150.),338+FMath::Clamp((State.pitch-Path)*11,-190.,190.));
            for (int32 I=0;I<12;++I)
            {
                const auto At = [&](int32 K) { return C+FVector2D(FMath::Cos(K*UE_PI/6),FMath::Sin(K*UE_PI/6))*13; };
                Canvas->K2_DrawLine(At(I),At(I+1),4,White);
            }
            Canvas->K2_DrawLine(C+FVector2D(-34,0),C+FVector2D(-13,0),4,White);
            Canvas->K2_DrawLine(C+FVector2D(13,0),C+FVector2D(34,0),4,White);
            Canvas->K2_DrawLine(C+FVector2D(0,-13),C+FVector2D(0,-26),4,White);
        }
        if (!Station || !Station->Beam) return;
        const FRunwayEnd& End = *Station->Beam;
        const bool Heard = End.Covers(North,East);
        Text(268,116,FString::Printf(TEXT("%s/%03.0f   DME %.1f"),Station->Ident,End.Track<.5 ? 360. : End.Track,Distance),24,White);
        for (int32 Dot=-2;Dot<=2;++Dot)
        {
            Text(384+Dot*62,570,Dot ? TEXT("o") : TEXT("|"),24,White);
            Text(566,338+Dot*62,Dot ? TEXT("o") : TEXT("-"),24,White);
        }
        if (Heard) Diamond(384+FMath::Clamp(End.Localizer(North,East)/1.25,-2.,2.)*62,570);
        if (Heard && End.Along(North,East)<End.Touch-10) Diamond(566,338+FMath::Clamp(End.Glide(North,East,State.height)/.35,-2.,2.)*62);
        return;
    }
    if (!NavigationValid(Side))
    {
        Cover(60,160,648,540);
        Text(384,420,IrsFault[Side] ? TEXT("IRS FAULT") : TEXT("MAP"),48,Amber);
        return;
    }
    if (Setting(TEXT("XPDR MODE"))!=2 || !Fed(TEXT("XPDR"))) Text(92,690,TEXT("TCAS OFF"),26,Amber);
    else DrawTraffic(Canvas,Side,FVector2D(384,Centered[Side] ? 389 : 632),Centered[Side] ? 262 : 505);
    // One bearing pointer for each VOR selector that is up.
    const FVector2D Centre(384,Centered[Side] ? 389 : 632);
    for (int32 Radio=0;Radio<2;++Radio)
    {
        const auto* Selected = BusPowered() && Fed(Radio ? TEXT("NAV2") : TEXT("NAV1")) && VorPointer[Side][Radio] ? Tuned(Frequencies[4+Radio*2]) : nullptr;
        if (!Selected) continue;
        const double Bearing = FMath::RadiansToDegrees(FMath::Atan2(Selected->East-East,Selected->North-North));
        const double X = Radio ? 560 : 92;
        Text(X,632,FString::Printf(TEXT("VOR%d %s"),Radio+1,Selected->Ident),24,Green);
        Text(X,662,FString::Printf(TEXT("%03d  %.1f NM"),(FMath::RoundToInt32(Bearing)+360)%360,
            FVector2D(Selected->North-North,Selected->East-East).Size()/1852.),24,Green);
        const double Relative = FMath::DegreesToRadians(Bearing-State.track);
        const FVector2D Along(FMath::Sin(Relative),-FMath::Cos(Relative)), Wing(-Along.Y,Along.X);
        const FVector2D Tip = Centre+Along*(Radio ? 165 : 190);
        Canvas->K2_DrawLine(Centre+Along*70,Tip,Radio ? 7 : 4,Green);
        Canvas->K2_DrawLine(Tip,Tip-Along*22+Wing*12,4,Green);
        Canvas->K2_DrawLine(Tip,Tip-Along*22-Wing*12,4,Green);
    }
}
