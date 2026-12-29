#include "AirframeHinges.h"
#include "SimGameMode.h"
#include "HelsinkiTraffic.h"
#include "Helsinki.h"
#include "VehicleArt.h"
#include "Lamps.h"
#include "Components/SpotLightComponent.h"
#include "Airliner.h"
#include "SummerWeather.h"
#include "AirframeSound.h"
#include "SynthSound.h"
#include "TurbofanSound.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "Components/MeshComponent.h"

namespace
{
    // Metres. Fly the opposite side of the runway from the player's guided circuit.
    constexpr double RadiusM = 1850;
    constexpr double StraightM = 11000;
    constexpr double TurnM = UE_DOUBLE_PI*RadiusM;
    constexpr double LapM = 2*(StraightM+TurnM);
    constexpr double CircuitHeight = 288;

    FVector CircuitPoint(double D)
    {
        if (D<StraightM) return {D-5400,0,0};
        D -= StraightM;
        if (D<TurnM) return {5600+RadiusM*FMath::Sin(D/RadiusM),RadiusM*(1-FMath::Cos(D/RadiusM)),0};
        D -= TurnM;
        if (D<StraightM) return {5600-D,2*RadiusM,0};
        D -= StraightM;
        return {-5400-RadiusM*FMath::Sin(D/RadiusM),RadiusM*(1+FMath::Cos(D/RadiusM)),0};
    }
}

void AHelsinkiTraffic::BuildFlights()
{
    FVehicleArt Art;
    if (FApp::CanEverRender() && !ensure(Art.Read(TEXT("Airliner")))) return;
    Trace = NewObject<UTyreTrace>(this);
    Trace->RegisterComponent();
    for (int I=0; I<2; ++I)
    {
        FFlight& Flight = Flights.AddDefaulted_GetRef();
        Flight.Distance = 3250+I*LapM*.5;
        Flight.Height = I ? CircuitHeight : 128;
        Flight.Root = NewObject<USceneComponent>(this);
        Flight.Root->SetupAttachment(GetRootComponent());
        Flight.Root->RegisterComponent();
        if (FApp::CanEverRender())
        {
            Art.Mount(TEXT("Body"),Flight.Root);
            Art.Mount(TEXT("Windshield"),Flight.Root);
            Flight.Gear.Build(Art,Flight.Root);
            Flight.Surfaces.Build(Art,Flight.Root);
            // Red and green position lamps, two strobes, two beacons and two landing lamps, in this order.
            Flight.Glow = UGlowCards::Make(Flight.Root,false);
            for (double S : {-1.,1.}) Flight.Glow->Put({-490,S*1700,88},FLinearColor::Black,26);
            for (double S : {-1.,1.}) Flight.Glow->Put({-560,S*1714,94},FLinearColor::Black,60);
            for (double Z : {300.,-162.}) Flight.Glow->Put({120,0,Z},FLinearColor::Black,44);
            for (double S : {-1.,1.}) Flight.Glow->Put({362,S*214,-70},FLinearColor::Black,60,FVector(1,0,-.05),.93f);
            Flight.Beam = NewObject<USpotLightComponent>(this);
            Flight.Beam->SetupAttachment(Flight.Root);
            Flight.Beam->SetRelativeLocationAndRotation(FVector(1500,0,-120),FRotator(-7,0,0));
            Flight.Beam->SetMobility(EComponentMobility::Movable);
            Flight.Beam->SetIntensityUnits(ELightUnits::Candelas);
            Flight.Beam->SetIntensity(22000);
            Flight.Beam->SetOuterConeAngle(15);
            Flight.Beam->SetInnerConeAngle(3);
            Flight.Beam->SetAttenuationRadius(15000);
            Flight.Beam->SetCastShadows(false);
            Flight.Beam->RegisterComponent();
            for (double Side : {-1.,1.}) Flight.Fans.Add(Art.Mount(TEXT("Fan"),Flight.Root,AirframeHinge::Fan*FVector(1,Side,1)));
        }
        Flight.Engines = NewObject<UTurbofanSound>(this);
        JetSounds.Add(Flight.Engines);
        Flight.Airframe = NewObject<UAirframeSound>(this);
        JetSounds.Add(Flight.Airframe);
        USynthSound::Place(Flight.Airframe,Flight.Root,1500);
        USynthSound::Place(Flight.Engines,Flight.Root,1500);
    }
}

void AHelsinkiTraffic::Fly(double Dt,const FSummerWeather& Weather,const TArray<FVector>& Players)
{
    using namespace Helsinki;
    auto OnStrip = [](const FVector& P)
    {
        return FMath::Abs(P.Y-Helsinki::Runway)<6000 && P.X>-30000 && P.X<335000;
    };
    bool Busy = Weather.Mist>.6f;
    for (const FVector& P : Players) Busy |= OnStrip(P);
    for (TActorIterator<AAirliner> It(GetWorld()); It; ++It)
        Busy |= It->IsPlayerControlled() || OnStrip(It->GetActorLocation());

    const auto* PC = GetWorld()->GetFirstPlayerController();
    const FVector Ear = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector(0,0,1e7);
    if (Dt<=0)
    {
        for (FFlight& Flight : Flights) { Flight.Engines->Gain.Store(0.f); Flight.Airframe->Gain.Store(0.f); }
        return;
    }
    for (FFlight& Flight : Flights)
    {
        const double D = Flight.Distance;
        const double X = D-5400;
        const FVector Course = (CircuitPoint(FMath::Fmod(D+1,LapM))-CircuitPoint(D)).GetSafeNormal();
        const FVector Wind = Weather.Wind(Flight.Height);
        const double Speed = D<StraightM ? 79 : 92;
        const double GroundSpeed = Speed+FVector::DotProduct(Course,Wind);
        if (D<StraightM && X<1800 && Busy) Flight.Abort = true;

        // Follow a three-degree approach, roll through, and climb back to pattern height.
        // Once a go-around starts it stays latched through the entire approach.
        const double Target = Flight.Abort || D>=StraightM ? CircuitHeight :
            FMath::Clamp(2.65+FMath::Max((300-X)*.052,(X-1550)*.09),2.65,CircuitHeight);
        const double Old = Flight.Height;
        Flight.Height = FMath::FInterpConstantTo(Old,Target,Dt,9.);
        const double Pitch = Flight.Height<=2.66 ? 0 : FMath::RadiansToDegrees(FMath::Atan2(Flight.Height-Old,Dt*GroundSpeed))+2;
        const bool Turning = (D>=StraightM && D<StraightM+TurnM) || D>=2*StraightM+TurnM;
        Flight.Bank = FMath::FInterpConstantTo(Flight.Bank,Turning ? 25. : 0.,Dt,8.);
        FVector Pos = CircuitPoint(D);
        Pos.Z = Flight.Height;
        Flight.Root->SetWorldLocationAndRotation(Pos*100+FVector(0,Runway,0),
            FRotator(Pitch,Course.Rotation().Yaw,Flight.Bank));
        const double Gear = FMath::FInterpConstantTo(Flight.GearDown,Flight.Height<145 ? 1. : 0.,Dt,.16);
        Flight.Airframe->Gear.Store(Gear!=Flight.GearDown ? 1.f : 0.f);
        if (Gear!=Flight.GearDown) Flight.Gear.Pose(Flight.GearDown = Gear);
        // Full flaps on the approach, some for the climb out, and none around the circuit.
        const bool Rolling = Flight.Height<=2.7;
        const double Set = Flight.Flaps;
        Flight.Flaps = FMath::FInterpConstantTo(Flight.Flaps,D<StraightM ? (X<1500 ? .75 : .25) : Flight.Height<200 ? .25 : .1,Dt,.03);
        Flight.Airframe->Flaps.Store(Flight.Flaps!=Set ? 1.f : 0.f);
        Flight.Surfaces.Pose({Flight.Flaps,Rolling && X<1100 ? 1. : 0.,FMath::Clamp(Pitch*.03,-.3,.4),FMath::Clamp(((Turning ? 25. : 0.)-Flight.Bank)*.05,-.3,.3),0,Rolling},Dt);
        // Lift comes on with speed during the run and goes with it; the turn adds to the load.
        const double Load = 1/FMath::Cos(FMath::DegreesToRadians(Flight.Bank)), Lift = Rolling ? (X<1550 ? .25 : .75) : Load;
        const bool Touched = Rolling && Old>2.7;
        Flight.Surfaces.Flex({Lift,Touched ? 2.6 : Load,0,GroundSpeed*1.94,Rolling ? .3 : .12+.7*Weather.Rain},Dt);
        const FWingFlex& Wings = Flight.Surfaces.Wings();
        for (int32 I=0; I<Flight.Fans.Num(); ++I)
            if (Flight.Fans[I].IsValid()) { const FVector At = AirframeHinge::Fan*FVector(1,I ? 1 : -1,1); Flight.Fans[I]->SetRelativeLocation(At+FVector(0,0,Wings.At(At.Y))); }
        if (Flight.Glow)
            for (int32 I=0; I<4; ++I) { const FVector At = I<2 ? FVector(-490,I ? 1700 : -1700,88) : FVector(-560,I==3 ? 1714 : -1714,94); Flight.Glow->Move(I,At+FVector(0,0,Wings.At(At.Y))); }
        for (const auto& Fan : Flight.Fans) if (Fan.IsValid()) Fan->AddLocalRotation(FRotator(0,0,Flight.Power*100*Dt*18));
        const FTransform Pose = Flight.Root->GetComponentTransform();
        if (FVector::DistSquared(Pose.GetLocation(),Ear)<FMath::Square(250000.))
            Trace->Roll(Flight.Bogies,Pose,GroundSpeed,Flight.Height<=2.7,0,Dt);
        else
        {
            const int32 Touches = Flight.Bogies.Touches;
            Flight.Bogies = {{},{},{},true};
            Flight.Bogies.Touches = Touches;
        }
        if (Flight.Glow)
        {
            Flight.Clock += Dt;
            const float Strobe = FMath::Fmod(Flight.Clock,1.1)<.07 ? 9.f : 0.f, Beacon = FMath::Fmod(Flight.Clock+.4,1.25)<.13 ? 5.f : 0.f;
            const bool Landing = Flight.Height<250;
            Flight.Glow->Shine(0,FLinearColor(1.f,.04f,.03f)*1.6f);
            Flight.Glow->Shine(1,FLinearColor(.05f,1.f,.30f)*1.6f);
            for (int32 I : {2,3}) Flight.Glow->Shine(I,FLinearColor(1.f,1.f,1.f)*Strobe);
            for (int32 I : {4,5}) Flight.Glow->Shine(I,FLinearColor(1.f,.05f,.03f)*Beacon);
            for (int32 I : {6,7}) Flight.Glow->Shine(I,FLinearColor(1.f,.96f,.88f)*(Landing ? 6.f : 0.f));
            Flight.Beam->SetIntensity(22000*GetWorld()->GetAuthGameMode<ASimGameMode>()->Sight.Lamp);
            Flight.Beam->SetVisibility(Landing && Flight.Height<60);
        }
        Flight.Airframe->Hear(Pose,Ear,false);
        for (int32 I=0; I<3; ++I) Flight.Airframe->Slip[I].Store(Flight.Bogies.Slip[I]);
        Flight.Airframe->Bump.Store(Flight.Bogies.Hard);
        Flight.Airframe->Bumps.Store(Flight.Bogies.Touches);
        // Climb power, a little on the approach and in the turns, idle over the threshold.
        const double Wanted = Flight.Height>Old+.01 ? .9 : Flight.Height<8 ? .34 : D<StraightM ? .56 : .66;
        Flight.Power = FMath::FInterpTo(Flight.Power,Wanted,Dt,.7);
        if (auto* Engines = Flight.Engines)
        {
            Engines->Hear(Pose,Ear,false);
            for (int32 I=0; I<2; ++I) { Engines->N1[I].Store(Flight.Power); Engines->N2[I].Store(.55+.45*Flight.Power); }
            Engines->Airspeed.Store(Speed/180);
        }
        Flight.Distance = FMath::Fmod(D+GroundSpeed*Dt,LapM);
        if (Flight.Distance<D) Flight.Abort = false;
    }
}

FString AHelsinkiTraffic::ArrivalStatus() const
{
    for (int I=0; I<Flights.Num(); ++I)
    {
        const auto& Flight = Flights[I];
        if (Flight.Distance>StraightM) continue;
        const TCHAR* Phase = Flight.Abort ? TEXT("Go-around") :
            Flight.Distance<5700 ? TEXT("Final approach") :
            Flight.Distance<6950 ? TEXT("Touch and go") : TEXT("Climbing");
        return FString::Printf(TEXT("HEL     UA %d     %s     %.0f m AGL"),811+I,Phase,Flight.Height);
    }
    return TEXT("HEL     Traffic on circuit");
}
