#include "AirframeHinges.h"
#include "SimGameMode.h"
#include "HelsinkiTraffic.h"
#include "Helsinki.h"
#include "VehicleArt.h"
#include "Lamps.h"
#include "Components/SpotLightComponent.h"
#include "Airliner.h"
#include "Algo/BinarySearch.h"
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
    // Metres on the runway's own axes: x north from its south end, y east. Traffic uses the other side of the field from the
    // player's guided circuit.
    constexpr double PatternM = 450, RestM = 2.65, LaneM = -58, HoldX = 400, TouchX = 300, ExitX = 1465, FinalM = 11850, WideM = 5500;
    const double GateX[] = {599,743,887,1031};

    struct FCorner { FVector2D Key; double Value; };
    // Straight legs joined by arcs.
    void Course(const TArray<FCorner>& Corners,TArray<FVector2D>& Way,TArray<double>& Arc)
    {
        Way = {Corners[0].Key};
        Arc = {0};
        auto Add = [&](FVector2D P) { const double L = FVector2D::Distance(Way.Last(),P); if (L>.01) { Arc.Add(Arc.Last()+L); Way.Add(P); } };
        for (int32 I=1; I+1<Corners.Num(); ++I)
        {
            const FVector2D C = Corners[I].Key, A = (C-Corners[I-1].Key).GetSafeNormal(), B = (Corners[I+1].Key-C).GetSafeNormal();
            const double Turn = FMath::Acos(FMath::Clamp(A|B,-1.,1.)), R = Corners[I].Value, Cut = R*FMath::Tan(Turn/2);
            const FVector2D In = C-A*Cut, Middle = In+(B-A*(A|B)).GetSafeNormal()*R;
            const double Side = FVector2D::CrossProduct(A,B)>0 ? 1 : -1;
            const int32 Steps = FMath::Clamp(FMath::CeilToInt32(Turn*(R>500 ? 40 : 12)),4,64);
            for (int32 K=0; K<=Steps; ++K) Add(Middle+(In-Middle).GetRotated(FMath::RadiansToDegrees(Turn)*Side*K/Steps));
        }
        Add(Corners.Last().Key);
    }
}

FVector2D AHelsinkiTraffic::FFlight::At(double D) const
{
    if (Way.Num()<2) return FVector2D::ZeroVector;
    const int32 I = FMath::Clamp(int32(Algo::UpperBound(Arc,D)),1,Arc.Num()-1);
    return FMath::Lerp(Way[I-1],Way[I],(D-Arc[I-1])/(Arc[I]-Arc[I-1]));
}

double AHelsinkiTraffic::FFlight::To(FVector2D P) const
{
    double Best = 1e30, Where = 0;
    for (int32 I=1; I<Way.Num(); ++I)
    {
        const FVector2D Leg = Way[I]-Way[I-1];
        const double T = FMath::Clamp(((P-Way[I-1])|Leg)/Leg.SizeSquared(),0.,1.), Off = FVector2D::DistSquared(Way[I-1]+Leg*T,P);
        // The last of equals: after a missed approach the way passes the runway twice.
        if (Off<=Best+1e-6) { Best = Off; Where = FMath::Lerp(Arc[I-1],Arc[I],T); }
    }
    return Where;
}

void AHelsinkiTraffic::Approach(FFlight& F,double Left)
{
    const FVector2D Gate(GateX[F.Gate],LaneM);
    Course({{{16000,WideM},0},{{-FinalM,WideM},1850},{{-FinalM,0},1850},{{ExitX,0},45},{{ExitX,LaneM},28},{Gate,28},{{Gate.X,-105},0}},F.Way,F.Arc);
    F.Touch = F.To({TouchX,0});
    F.Phase = FFlight::Inbound;
    F.Distance = FMath::Max(0.,F.Touch-Left);
    F.Height = FMath::Min(PatternM,RestM+Left*.0524);
    F.Speed = Left>9000 ? 108 : Left>5000 ? 90 : 72;
    F.Cleared = F.Called = false;
    F.Clock = 0;
    F.Number = 811+(F.Number+37)%180;
}

void AHelsinkiTraffic::Depart(FFlight& F)
{
    const double X = GateX[F.Gate];
    Course({{{X,-105},0},{{X,LaneM},26},{{X+70,LaneM},0}},F.Way,F.Arc);
    F.Phase = FFlight::Push;
    F.Distance = F.Speed = 0;
    F.Cleared = F.Called = false;
}

// Whoever still has to land, ahead of this place on the approach.
int32 AHelsinkiTraffic::Arrivals(const FVector& P) const
{
    const double Mine = P.X<Helsinki::Taxi(TouchX,0).X ? FMath::Max(0.,TouchX-P.X/100) : 1e9;
    int32 Count = 0;
    for (const FFlight& F : Flights) Count += F.Phase==FFlight::Inbound && F.Height>RestM+1 && F.Touch-F.Distance<FMath::Min(Mine,22000.);
    return Count;
}

bool AHelsinkiTraffic::Free(const AActor* But,double Away,double Theirs) const
{
    auto OnStrip = [](const FVector& P) { return FMath::Abs(P.Y-Helsinki::Runway)<3800 && P.X>-30000 && P.X<335000 && P.Z<4500; };
    for (const FFlight& F : Flights)
    {
        if (F.Phase==FFlight::Away || F.Phase==FFlight::AtGate) continue;
        if (F.Root!=nullptr && &F!=Asking && OnStrip(F.Root->GetComponentLocation())) return false;
        if (&F==Asking) continue;
        const double Left = F.Touch-F.Distance;
        // Someone on final, unless the one asking lands well before them.
        if (F.Phase==FFlight::Inbound && F.Height>RestM+1 && !F.Missed && Left>-200 && (Theirs>0 ? Left<Theirs : Left<Away)) return false;
        if (F.Phase==FFlight::Out && F.Cleared && (F.Height<40 || F.At(F.Distance).X<2700)) return false;
    }
    for (const FVector& P : Strip) if (OnStrip(P)) return false;
    for (TActorIterator<AAirliner> It(GetWorld()); It; ++It)
    {
        if (*It==But) continue;
        const FVector P = It->GetActorLocation();
        if (OnStrip(P)) return false;
        // The player on final.
        const double X = P.X/100;
        if (!But && It->IsPlayerControlled() && !It->Readings().onGround && FMath::Abs(P.Y-Helsinki::Runway)<45000 && X<400 && X>-FMath::Max(Away,1.) &&
            FMath::Cos(FMath::DegreesToRadians(It->Readings().heading))>.8) return false;
    }
    return But || !Tower.Promised();
}

bool AHelsinkiTraffic::Conflict(const AAirliner& Jet,FString& Text) const
{
    const FVector P = Jet.GetActorLocation();
    for (const FFlight& F : Flights)
    {
        if (F.Height<120 || F.Phase==FFlight::Away) continue;
        const FVector Off = F.Root->GetComponentLocation()-P;
        const double Far = Off.Size2D()/185200;
        if (Far>3.2 || FMath::Abs(Off.Z)>45000) continue;
        int32 Hour = FMath::RoundToInt32(FRotator::ClampAxis(FMath::RadiansToDegrees(FMath::Atan2(Off.Y,Off.X))-Jet.Readings().heading)/30);
        if (!Hour) Hour = 12;
        Text = FString::Printf(TEXT("traffic, %d o'clock, %.0f mile%s, a Boeing 737, %.0f feet"),Hour,FMath::Max(1.,Far),Far<1.5 ? TEXT("") : TEXT("s"),
            FMath::RoundToDouble((F.Height-3.3)/.3048/100)*100);
        return true;
    }
    return false;
}

void AHelsinkiTraffic::BuildFlights()
{
    FVehicleArt Art;
    if (FApp::CanEverRender() && !ensure(Art.Read(TEXT("Airliner")))) return;
    Trace = NewObject<UTyreTrace>(this);
    Trace->RegisterComponent();
    for (int I=0; I<4; ++I)
    {
        FFlight& Flight = Flights.AddDefaulted_GetRef();
        Flight.Gate = I;
        Flight.Number = 811+I*46;
        if (I==0) Approach(Flight,4600);
        else if (I==1) { Depart(Flight); Flight.Phase = FFlight::AtGate; Flight.Clock = -35; Flight.Height = RestM; }
        else if (I==2) Approach(Flight,26000);
        else { Depart(Flight); Flight.Phase = FFlight::AtGate; Flight.Clock = -190; Flight.Height = RestM; }
        Flight.GearDown = 1;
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
    Strip = Players;
    const auto* PC = GetWorld()->GetFirstPlayerController();
    const FVector Ear = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector(0,0,1e7);
    if (Dt<=0)
    {
        for (FFlight& Flight : Flights) { Flight.Engines->Gain.Store(0.f); Flight.Airframe->Gain.Store(0.f); }
        return;
    }
    const AAirliner* Jet = nullptr;
    for (TActorIterator<AAirliner> It(GetWorld()); It; ++It) Jet = *It;
    for (FFlight& Flight : Flights)
    {
        FFlight& F = Flight;
        const FString Name = FString::Printf(TEXT("United %d"),F.Number);
        const int32 Pilot = 2+F.Gate;
        F.Clock += Dt;
        double Want = 0, Gain = 1, Brake = 1.6, Target = RestM, Rate = 9;
        const FVector2D Here = F.At(F.Distance), Next = F.At(F.Distance+(F.Height>10 ? 25 : 6));
        const double Length = F.Arc.Num() ? F.Arc.Last() : 0, Left = F.Touch-F.Distance;
        const bool Aground = F.Height<=RestM+.01;
        // On the ground: keep behind whoever is ahead, on wheels or feet.
        auto Blocked = [&](double Reach)
        {
            const FVector2D Ahead = (Next-Here).GetSafeNormal();
            auto Near = [&](const FVector& P,double Side)
            {
                const FVector2D Off = FVector2D(P.X/100,(P.Y-Runway)/100)-Here;
                const double Along = Off|Ahead;
                return P.Z<1500 && Along>3 && Along<Reach && FMath::Abs(FVector2D::CrossProduct(Ahead,Off))<Side;
            };
            for (const FFlight& Other : Flights)
                if (&Other!=&F && Other.Phase!=FFlight::Away && Other.Phase!=FFlight::AtGate && Near(Other.Root->GetComponentLocation(),30)) return true;
            if (Jet && Near(Jet->GetActorLocation(),34)) return true;
            for (const FVector& P : Players) if (Near(P,22)) return true;
            return false;
        };
        // Slower round the corners of the taxiways.
        auto Rolling = [&](double Fast)
        {
            const FVector2D A = (Next-Here).GetSafeNormal(), B = (F.At(F.Distance+32)-F.At(F.Distance+26)).GetSafeNormal();
            return (A|B)<.97 ? FMath::Min(Fast,5.) : Fast;
        };
        switch (F.Phase)
        {
        case FFlight::Away:
        {
            // Back in from another city when the approach has room.
            bool Room = F.Clock>50;
            for (const FFlight& Other : Flights) Room &= &Other==&F || Other.Phase!=FFlight::Inbound || Other.Distance>9000;
            if (Room) Approach(F,1e9);
            break;
        }
        case FFlight::Inbound:
        {
            if (!Aground)
            {
                Want = Left>9000 ? 108 : Left>5000 ? 90 : 72;
                // Three nautical miles behind the one ahead.
                double Gap = 1e9;
                for (const FFlight& Other : Flights)
                    if (&Other!=&F && Other.Phase==FFlight::Inbound && Other.Touch-Other.Distance<Left) Gap = FMath::Min(Gap,Left-(Other.Touch-Other.Distance));
                Trailing = FMath::Min(Trailing,Gap);
                if (Gap<6500) Want *= .84;
                if (Gap<4500) Want *= .82;
                Want = FMath::Max(Want,63.);
                Brake = Gain = .9;
                if (!F.Called && Left<11000 && !F.Missed)
                {
                    F.Called = true;
                    Tower.Say(FTower::Tower,TEXT("Helsinki Tower, ")+Name+TEXT(", final runway 36"),Pilot);
                }
                Asking = &F;
                if (!F.Cleared && !F.Missed && Left<8000 && Free(nullptr,0,Left))
                {
                    F.Cleared = true;
                    Tower.Say(FTower::Tower,Name+TEXT(", ")+FTower::Winds(GetWorld())+TEXT(", runway 36, cleared to land"),0);
                }
                // Nobody lands on an occupied runway.
                if (!F.Missed && Left<1700 && Left>0 && !Free(nullptr,0,Left))
                {
                    F.Missed = true;
                    F.Cleared = false;
                    ++GoneAround;
                    // Round again, in turn.
                    const FVector2D Gate(GateX[F.Gate],LaneM);
                    Course({{Here,0},{{6500,0},1850},{{6500,WideM},1850},{{-FinalM,WideM},1850},{{-FinalM,0},1850},
                        {{ExitX,0},45},{{ExitX,LaneM},28},{Gate,28},{{Gate.X,-105},0}},F.Way,F.Arc);
                    F.Touch = F.To({TouchX,0});
                    F.Distance = 0;
                    Tower.Say(FTower::Tower,Name+TEXT(", go around, runway occupied"),0);
                    Tower.Say(FTower::Tower,TEXT("Going around, ")+Name,Pilot);
                }
                Asking = nullptr;
                Target = F.Missed ? PatternM : FMath::Clamp(RestM+Left*.0524,RestM,PatternM);
                Rate = F.Missed ? 11 : F.Height<14 ? FMath::Max(.7,F.Height*.24) : 7;
                if (F.Missed && Here.X>2500 && F.Height>PatternM-150) F.Missed = F.Called = false;
                // Away from the player, up or down, with room below for neither.
                if (Jet && !Jet->Readings().onGround && F.Height>260)
                {
                    const FVector Off = Jet->GetActorLocation()/100-FVector(Here.X,Runway/100+Here.Y,F.Height);
                    const bool Close = Off.Size2D()<2900 && FMath::Abs(Off.Z)<240;
                    if (Close && !F.Evading) { ++Avoided; Tower.Say(FTower::Tower,Name+TEXT(", TCAS RA"),Pilot); }
                    F.Evading = Close || (F.Evading && Off.Size2D()<3600);
                    if (F.Evading) { Target = Jet->GetActorLocation().Z/100+(Off.Z>0 ? -300 : 300); Target = FMath::Max(Target,230.); Rate = 11; }
                }
                else F.Evading = false;
            }
            else if (Here.X<ExitX-30 && FMath::Abs(Here.Y)<1)
            {
                // Down: brake for the exit.
                Want = FMath::Sqrt(81+2*2.35*FMath::Max(0.,F.To({ExitX-50,0})-F.Distance));
                Want = FMath::Min(Want,F.Speed);
                Brake = 3.4;
            }
            else
            {
                const double Rest = Length-F.Distance;
                Want = FMath::Min(Rolling(9),FMath::Sqrt(.5*Rest)+.25);
                if (F.Cleared && Here.Y<-40)
                {
                    F.Cleared = false;
                    Tower.Say(FTower::Ground,Name+FString::Printf(TEXT(", runway vacated, taxi to gate %d"),21+F.Gate*2),1);
                }
                if (Blocked(62) && Rest>45) Want = 0;
                if (Rest<.6) { F.Phase = FFlight::AtGate; F.Clock = -(110+F.Number%4*30); F.Speed = 0; }
            }
            break;
        }
        case FFlight::AtGate:
            if (F.Clock>0)
            {
                // Pushed out onto the taxiway once nobody is on it.
                bool Lane_ = true;
                const double X = GateX[F.Gate];
                auto Close = [&](const FVector& P) { return P.X/100>X-60 && P.X/100<X+260 && FMath::Abs((P.Y-Runway)/100-LaneM)<34 && P.Z<1500; };
                for (const FFlight& Other : Flights) Lane_ &= &Other==&F || Other.Phase==FFlight::Away || Other.Phase==FFlight::AtGate ||
                    !(Close(Other.Root->GetComponentLocation()) || (Other.Phase==FFlight::Inbound && Other.Height<60 && Other.At(Other.Distance).X>X-60));
                if (Jet) Lane_ &= !Close(Jet->GetActorLocation());
                for (const FVector& P : Players) Lane_ &= !Close(P);
                if (Lane_)
                {
                    Depart(F);
                    Tower.Say(FTower::Ground,TEXT("Helsinki Ground, ")+Name+TEXT(", request push and start"),Pilot);
                    Tower.Say(FTower::Ground,Name+TEXT(", push and start approved, facing south"),1);
                }
            }
            break;
        case FFlight::Push:
            Want = FMath::Min(1.8,FMath::Sqrt(.3*FMath::Max(0.,Length-F.Distance))+.1);
            Gain = .3;
            if (Length-F.Distance<.4)
            {
                Want = F.Speed = 0;
                if (!F.Called) { F.Called = true; F.Clock = 0; }
                // The tug lets go and the second engine comes up.
                if (F.Clock>22)
                {
                    const double X = GateX[F.Gate]+70;
                    Course({{{X,LaneM},0},{{360,LaneM},27},{{360,0},27},{{26000,0},0}},F.Way,F.Arc);
                    F.Distance = 0;
                    F.Phase = FFlight::Out;
                    F.Cleared = F.Called = false;
                    Tower.Say(FTower::Ground,Name+TEXT(", taxi to holding point runway 36"),1);
                }
            }
            break;
        case FFlight::Out:
        {
            const double Hold = F.To({HoldX,LaneM})-F.Distance, Start = F.To({430,0});
            if (!F.Cleared)
            {
                Want = FMath::Min(Rolling(9),FMath::Sqrt(1.1*FMath::Max(0.,Hold-1)));
                if (Blocked(75)) Want = 0;
                if (Hold<4 && F.Speed<.4)
                {
                    if (!F.Called) { F.Called = true; Tower.Say(FTower::Tower,TEXT("Helsinki Tower, ")+Name+TEXT(", ready for departure"),Pilot); }
                    Asking = &F;
                    if (Free(nullptr,7200)) { F.Cleared = true; Tower.Say(FTower::Tower,Name+TEXT(", ")+FTower::Winds(GetWorld())+TEXT(", runway 36, cleared for take-off"),0); }
                    Asking = nullptr;
                }
            }
            else if (F.Distance<Start) Want = Rolling(8);
            else { Want = 82; Gain = 2.35; }
            if (F.Speed>74 || !Aground) { Target = FMath::Min(1500.,RestM+FMath::Max(0.,Here.X-1650)*.13); Rate = 11; Want = Here.X>5000 ? 118 : 86; Gain = Aground ? 2.35 : 1; }
            if (F.Distance>Length-60) { F.Phase = FFlight::Away; F.Clock = 0; F.Speed = 0; F.Cleared = false; }
            break;
        }
        }
        const bool Seen = F.Phase!=FFlight::Away;
        if (F.Root->IsVisible()!=Seen) F.Root->SetVisibility(Seen,true);
        if (!Seen)
        {
            F.Engines->Gain.Store(0.f); F.Airframe->Gain.Store(0.f);
            if (F.Beam) F.Beam->SetVisibility(false);
            F.Root->SetWorldLocation(FVector(2.6e6,Runway,150000));
            continue;
        }
        F.Speed = FMath::Clamp(Want,F.Speed-Brake*Dt,F.Speed+Gain*Dt);
        const double Speed = F.Speed, D = F.Distance;
        FVector2D Heading = (F.At(D+FMath::Min(9.,Length-D))-F.At(D-9)).GetSafeNormal();
        if (Heading.IsNearlyZero()) Heading = {0,-1};
        const FVector Course3(Heading,0);
        const double GroundSpeed = FMath::Max(0.,Speed+(Aground ? 0. : FVector::DotProduct(Course3,Weather.Wind(F.Height))));
        const double Old = F.Height, X = Here.X;
        F.Height = FMath::FInterpConstantTo(Old,Target,Dt,Rate);
        const double Aloft_ = F.Height<=RestM+.01 ? 0. : FMath::RadiansToDegrees(FMath::Atan2((F.Height-Old)/Dt,FMath::Max(GroundSpeed,30.)))+(F.Height<14 ? 4.5 : 2.5);
        F.Pitch = FMath::FInterpConstantTo(F.Pitch,Aloft_,Dt,3.2);
        const double Pitch = F.Pitch;
        const double Turn = FVector2D::CrossProduct(Heading,(F.At(D+130)-F.At(D+100)).GetSafeNormal());
        const bool Turning = F.Height>30 && FMath::Abs(Turn)>.02;
        F.Bank = FMath::FInterpConstantTo(F.Bank,Turning ? 25.*FMath::Sign(Turn) : 0.,Dt,6.);
        F.Root->SetWorldLocationAndRotation(FVector(Here.X*100,Runway+Here.Y*100,F.Height*100),
            FRotator(Pitch,Course3.Rotation().Yaw+(F.Phase==FFlight::Push || (F.Phase==FFlight::AtGate && F.Distance<1) ? 180 : 0),F.Bank));
        const bool Landing_ = F.Phase==FFlight::Inbound;
        const double Gear = FMath::FInterpConstantTo(Flight.GearDown,Flight.Height<(Landing_ && !F.Missed ? 330. : 30.) ? 1. : 0.,Dt,.13);
        Flight.Airframe->Gear.Store(Gear!=Flight.GearDown ? 1.f : 0.f);
        if (Gear!=Flight.GearDown) Flight.Gear.Pose(Flight.GearDown = Gear);
        // Full flaps on the approach, some for the climb out, and none around the circuit.
        const bool Rolls = Flight.Height<=2.7;
        const double Set = Flight.Flaps;
        Flight.Flaps = FMath::FInterpConstantTo(Flight.Flaps,Landing_ ? (Aground && F.Speed<20 ? 0. : F.Missed ? .3 : Left<8500 ? .75 : Left<16000 ? .25 : 0.) : F.Height<250 && F.Phase==FFlight::Out ? .25 : 0.,Dt,.03);
        Flight.Airframe->Flaps.Store(Flight.Flaps!=Set ? 1.f : 0.f);
        Flight.Surfaces.Pose({Flight.Flaps,Rolls && Landing_ && F.Speed>20 ? 1. : 0.,FMath::Clamp(Pitch*.03,-.3,.4),FMath::Clamp(((Turning ? 25.*FMath::Sign(Turn) : 0.)-Flight.Bank)*.05,-.3,.3),0,Rolls},Dt);
        // Lift comes on with speed during the run and goes with it; the turn adds to the load.
        const double Load = 1/FMath::Cos(FMath::DegreesToRadians(Flight.Bank)), Lift = Rolls ? FMath::Square(F.Speed/80)*.75 : Load;
        const bool Touched = Rolls && Old>2.7;
        Flight.Surfaces.Flex({Lift,Touched ? 2.6 : Load,0,GroundSpeed*1.94,Rolls ? .3*FMath::Min(1.,F.Speed/40) : .12+.7*Weather.Rain},Dt);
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
            Flight.Blink += Dt;
            const bool Live = F.Phase!=FFlight::AtGate, OnRunway = FMath::Abs(Here.Y)<30 || !Aground;
            const float Strobe = OnRunway && FMath::Fmod(Flight.Blink,1.1)<.07 ? 9.f : 0.f, Beacon = Live && FMath::Fmod(Flight.Blink+.4,1.25)<.13 ? 5.f : 0.f;
            const bool Landing = Flight.Height<900 && OnRunway && Live;
            Flight.Glow->Shine(0,FLinearColor(1.f,.04f,.03f)*1.6f);
            Flight.Glow->Shine(1,FLinearColor(.05f,1.f,.30f)*1.6f);
            for (int32 I : {2,3}) Flight.Glow->Shine(I,FLinearColor(1.f,1.f,1.f)*Strobe);
            for (int32 I : {4,5}) Flight.Glow->Shine(I,FLinearColor(1.f,.05f,.03f)*Beacon);
            for (int32 I : {6,7}) Flight.Glow->Shine(I,FLinearColor(1.f,.96f,.88f)*(Landing ? 6.f : 0.f));
            Flight.Beam->SetIntensity(22000*GetWorld()->GetAuthGameMode<ASimGameMode>()->Sight.Lamp);
            Flight.Beam->SetVisibility(Live && F.Phase!=FFlight::Push && Flight.Height<60);
        }
        Flight.Airframe->Hear(Pose,Ear,false);
        for (int32 I=0; I<3; ++I) Flight.Airframe->Slip[I].Store(Flight.Bogies.Slip[I]);
        Flight.Airframe->Bump.Store(Flight.Bogies.Hard);
        Flight.Airframe->Bumps.Store(Flight.Bogies.Touches);
        // Climb power, a little on the approach and in the turns, idle over the threshold.
        const double Wanted = F.Phase==FFlight::AtGate ? 0. : F.Phase==FFlight::Push ? (F.Called ? FMath::Min(.21,F.Clock*.012) : 0.) :
            Aground ? (F.Phase==FFlight::Out && F.Cleared && F.Speed>9 ? .94 : Landing_ && F.Speed>32 ? .62 : F.Speed<1 ? .21 : .25) :
            Flight.Height>Old+.01 ? .9 : Flight.Height<8 ? .34 : Left<9000 && Landing_ ? .56 : .66;
        Flight.Power = FMath::FInterpTo(Flight.Power,Wanted,Dt,.7);
        if (auto* Engines = Flight.Engines)
        {
            Engines->Hear(Pose,Ear,false);
            for (int32 I=0; I<2; ++I) { Engines->N1[I].Store(Flight.Power); Engines->N2[I].Store(Flight.Power<.02 ? 0. : .55+.45*Flight.Power); }
            Engines->Airspeed.Store(Speed/180);
        }
        Flight.Distance = FMath::Min(D+GroundSpeed*Dt,Length);
    }
    Tower.Update(*this,Dt);
}

FString AHelsinkiTraffic::ArrivalStatus() const
{
    const FFlight* Best = nullptr;
    double Nearest = 1e30;
    // The next to land, else whoever is moving on the ground.
    for (const FFlight& F : Flights)
    {
        double Rank = 1e29;
        if (F.Phase==FFlight::Inbound) Rank = F.Height>RestM+1 ? FMath::Abs(F.Touch-F.Distance) : 500;
        else if (F.Phase==FFlight::Out) Rank = F.Cleared ? 800+F.Height*20 : 9000;
        else if (F.Phase==FFlight::Push) Rank = 12000;
        if (Rank<Nearest) { Nearest = Rank; Best = &F; }
    }
    if (!Best || Nearest>1e28) return TEXT("HEL     No traffic");
    const FFlight& F = *Best;
    const double Left = F.Touch-F.Distance;
    const TCHAR* Phase = F.Phase==FFlight::Push ? TEXT("Pushback") : F.Phase==FFlight::Out ? (F.Height>RestM+1 ? TEXT("Climbing") : !F.Cleared ? TEXT("Taxiing out") : TEXT("Taking off")) :
        F.Missed ? TEXT("Go-around") : F.Height<=RestM+1 ? (FMath::Abs(F.At(F.Distance).Y)<30 ? TEXT("Landed") : TEXT("Taxiing in")) : Left<11000 ? TEXT("Final approach") : TEXT("Inbound");
    return F.Height>RestM+1 ? FString::Printf(TEXT("HEL     UA %d     %s     %.1f km     %.0f ft"),F.Number,Phase,FMath::Abs(Left)/1000,(F.Height-3.3)/.3048) :
        FString::Printf(TEXT("HEL     UA %d     %s"),F.Number,Phase);
}
