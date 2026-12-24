#include "Airliner.h"
#include "OverheadLayout.h"
#include "VehicleArt.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/World.h"
#include "ProceduralMeshComponent.h"

bool AAirliner::SwitchOn(FName Key) const
{
    if (Key==TEXT("BATTERY")) return Battery;
    if (Key==TEXT("PANEL LT")) return PanelLights;
    if (Key==TEXT("START 1")) return Requested[0] && !State.running[0];
    if (Key==TEXT("START 2")) return Requested[1] && !State.running[1];
    return Switches.Contains(Key);
}

bool AAirliner::GeneratorOnline(int32 Side) const
{
    return State.running[Side] && SwitchOn(Side ? TEXT("GEN 2") : TEXT("GEN 1"));
}

bool AAirliner::HydraulicPower(int32 Side) const
{
    return (State.running[Side] && SwitchOn(Side ? TEXT("ENG HYD 2") : TEXT("ENG HYD 1"))) ||
        (BusPowered() && SwitchOn(Side ? TEXT("ELEC HYD B") : TEXT("ELEC HYD A")));
}

void AAirliner::ResetOverhead()
{
    Switches.Reset();
    for (const TCHAR* Key : {TEXT("FLT CTRL A"),TEXT("FLT CTRL B"),TEXT("SPOILER A"),TEXT("SPOILER B"),
        TEXT("FUEL L FWD"),TEXT("FUEL R FWD"),TEXT("FUEL L AFT"),TEXT("FUEL R AFT"),
        TEXT("STBY PWR"),TEXT("GEN 1"),TEXT("GEN 2"),TEXT("BUS TIE"),TEXT("ENG HYD 1"),TEXT("ENG HYD 2"),
        TEXT("PACK L"),TEXT("PACK R"),TEXT("BLEED 1"),TEXT("BLEED 2"),TEXT("PRESS AUTO"),
        TEXT("RECIRC L"),TEXT("RECIRC R"),TEXT("POSITION"),TEXT("BEACON")})
        Switches.Add(Key);
    ApuSpool = CabinAltitude = 0;
    CabinTemperature = 21;
    Frequencies[0] = Frequencies[2] = 118600;
    Frequencies[1] = Frequencies[3] = 121700;
}

void AAirliner::OperateOverhead(FName Key)
{
    if (Key==TEXT("BATTERY")) Battery = !Battery;
    else if (Key==TEXT("PANEL LT")) PanelLights = !PanelLights;
    else if (Key==TEXT("START 1") || Key==TEXT("START 2"))
    {
        const int32 I = Key==TEXT("START 1") ? 0 : 1;
        if (State.running[I]) ClickFeedback = TEXT("Engine running");
        else
        {
            const bool Open = PanelOpen;
            ToggleEngine(I);
            PanelOpen = Open;
            ClickFeedback = Requested[I] ? TEXT("Starter engaged") : TEXT("Check power, idle and fuel");
        }
        return;
    }
    else if (Key==TEXT("GRD PWR") && !Parked)
    {
        ClickFeedback = TEXT("Ground power requires a parked aircraft");
        return;
    }
    else if (Key==TEXT("APU START") && !BusPowered())
    {
        ClickFeedback = TEXT("Battery required");
        return;
    }
    else if (SwitchOn(Key)) Switches.Remove(Key);
    else Switches.Add(Key);
    ClickFeedback = SwitchOn(Key) ? TEXT("ON") : TEXT("OFF");
}

void AAirliner::BuildOverhead(const FVehicleArt& Art)
{
    auto* Hull = GetRootComponent();
    const FVector Normal(-.4,0,-.916515);
    for (const auto& Control : OverheadControls)
    {
        OverheadHandles.Add(Art.Mount(TEXT("DeckSwitch"),Hull,Control.Position));
        OverheadLamps.Add(Art.Mount(TEXT("SwitchLamp"),Hull,Control.Position+FVector(0,-2.95,0)-Normal*.38));
    }
    if (!FApp::CanEverRender()) return;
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
        Light->RegisterComponent();
        AircraftLights.Add(Light);
        AircraftLightKeys.Add(Key);
    };
    for (double S : {-1.,1.})
    {
        Lamp(TEXT("POSITION"),{-540,S*1700,89},S<0 ? FLinearColor::Red : FLinearColor::Green,12,510);
        Lamp(TEXT("STROBE"),{-632,S*1700,90},FLinearColor::White,80,900);
        Lamp(S<0 ? TEXT("LAND L") : TEXT("LAND R"),{290,S*247,-45},FLinearColor::White,16000,12500,true);
        Lamp(TEXT("WING LT"),{350,S*208,5},FLinearColor::White,120,930);
        Lamp(TEXT("TURN OFF"),{1340,S*70,-188},FLinearColor::White,650,2900,true);
        Lamp(TEXT("WHEEL LT"),{-240,S*277,-105},FLinearColor::White,35,600);
    }
    Lamp(TEXT("TAXI"),{1380,0,-220},FLinearColor::White,2800,6000,true);
    Lamp(TEXT("BEACON"),{0,0,287},FLinearColor::Red,70,1200);
    Lamp(TEXT("BEACON"),{0,0,-114},FLinearColor::Red,70,1200);
    Lamp(TEXT("LOGO"),{-1570,0,304},FLinearColor::White,100,800);
    Lamp(TEXT("DOME LT"),{1380,0,181},FLinearColor(.92f,.86f,.72f),1.6f,260);
    Lamp(TEXT("EMER LT"),{1340,-65,169},FLinearColor(1,.52f,.18f),.7f,200);
    Lamp(TEXT("CABIN LT"),{1315,0,165},FLinearColor(.86f,.82f,.72f),1.1f,230);
}

void AAirliner::UpdateOverhead()
{
    const bool Power = BusPowered();
    for (int32 I=0;I<OverheadHandles.Num();++I)
    {
        const FName Key(OverheadControls[I].Name);
        const bool On = SwitchOn(Key);
        OverheadHandles[I]->SetRelativeRotation(FRotator(On ? -51 : 5,0,0));
        OverheadLamps[I]->SetVisibility(Power && On);
    }
    for (int32 I=0;I<AircraftLights.Num();++I)
    {
        const FName Key = AircraftLightKeys[I];
        bool Lit = Power && SwitchOn(Key);
        if (Key==TEXT("STROBE")) Lit &= FMath::Fmod(FlightSeconds,1.)<.08;
        if (Key==TEXT("BEACON")) Lit &= FMath::Fmod(FlightSeconds,1.3)<.24;
        if (Key==TEXT("TAXI")) Lit &= State.gear>.9;
        if (Key==TEXT("DOME LT") || Key==TEXT("CABIN LT") || Key==TEXT("EMER LT")) Lit &= Inside();
        AircraftLights[I]->SetVisibility(Lit);
    }
}

void AAirliner::UpdatePedestal()
{
    const double Flaps = Controls.flaps;
    FlapHandle->SetRelativeLocation({1436.-Flaps*45,16.86,64.9-Flaps*2.7});
    SpoilerHandle->SetRelativeLocation({1438.46-Controls.spoilers*34,-16.86,65.04-Controls.spoilers*2.02});
    for (int I=0;I<2;++I)
    {
        FuelHandles[I]->SetRelativeRotation(FRotator(Requested[I] ? 0 : 53,0,0));
        TrimWheels[I]->SetRelativeRotation(FRotator(Controls.trim*540,0,0));
    }
    for (int I=0;I<4;++I)
        Radios[I]->SetText(FText::FromString(FString::Printf(TEXT("%.3f"),Frequencies[I]/1000.)));
}

void AAirliner::OperateRadio(int32 Index,int32 Direction)
{
    if (Direction)
        Frequencies[Index] = FMath::Clamp(Frequencies[Index]+Direction*25,118000,136975);
    else Swap(Frequencies[Index],Frequencies[Index^1]);
    ClickFeedback = FString::Printf(TEXT("COM %d   %.3f MHz"),Index/2+1,Frequencies[Index]/1000.);
}
