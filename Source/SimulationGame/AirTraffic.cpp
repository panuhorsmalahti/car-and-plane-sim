#include "HelsinkiTraffic.h"
#include "Helsinki.h"
#include "VehicleArt.h"
#include "Airliner.h"
#include "SummerWeather.h"
#include "TurbofanSound.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "ProceduralMeshComponent.h"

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
            Flight.Gear = Art.Mount(TEXT("Gear"),Flight.Root);
        }
        Flight.Engines = NewObject<UTurbofanSound>(this);
        JetSounds.Add(Flight.Engines);
        UGameplayStatics::SpawnSoundAttached(Flight.Engines,Flight.Root,NAME_None,FVector::ZeroVector,EAttachLocation::KeepRelativeOffset,true);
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
        for (FFlight& Flight : Flights) if (Flight.Engines) Flight.Engines->Gain.Store(0.f);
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
            FMath::Clamp(3.3+FMath::Max((300-X)*.052,(X-1550)*.09),3.3,CircuitHeight);
        const double Old = Flight.Height;
        Flight.Height = FMath::FInterpConstantTo(Old,Target,Dt,9.);
        const double Pitch = Flight.Height<=3.31 ? 0 : FMath::RadiansToDegrees(FMath::Atan2(Flight.Height-Old,Dt*GroundSpeed))+2;
        const bool Turning = (D>=StraightM && D<StraightM+TurnM) || D>=2*StraightM+TurnM;
        Flight.Bank = FMath::FInterpConstantTo(Flight.Bank,Turning ? 25. : 0.,Dt,8.);
        FVector Pos = CircuitPoint(D);
        Pos.Z = Flight.Height;
        Flight.Root->SetWorldLocationAndRotation(Pos*100+FVector(0,Runway,0),
            FRotator(Pitch,Course.Rotation().Yaw,Flight.Bank));
        if (Flight.Gear) Flight.Gear->SetVisibility(Flight.Height<145);
        const FTransform Pose = Flight.Root->GetComponentTransform();
        if (FVector::DistSquared(Pose.GetLocation(),Ear)<FMath::Square(250000.))
            Trace->Roll(Flight.Bogies,Pose,GroundSpeed,Flight.Height<=3.35,0,Dt);
        else Flight.Bogies = {{},{},{},true};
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
