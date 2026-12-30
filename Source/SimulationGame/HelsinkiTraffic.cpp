#include "HelsinkiTraffic.h"
#include "Components/AudioComponent.h"
#include "SynthSound.h"
#include "Helsinki.h"
#include "Land.h"
#include "SimGameMode.h"
#include "Skyline.h"
#include "Walker.h"
#include "VehicleArt.h"
#include "Lamps.h"
#include "Components/SpotLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/MeshComponent.h"
#include "Algo/BinarySearch.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

AHelsinkiTraffic::AHelsinkiTraffic()
{
    PrimaryActorTick.bCanEverTick = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Traffic")));
}

namespace
{
    // Bodies from Tools/Art/traffic.py, with the axles they were drawn around.
    struct FModel { const TCHAR* Name; double Rear, Front, Track, Length; FVector Lamp, Tail; };
    const FModel CarModels[] = {{TEXT("Hatch"),-128,131,77,212,{208,63,71},{-206,72,86}},{TEXT("Saloon"),-138,141,79,236,{222,64,73},{-233,65,87}},
        {TEXT("Estate"),-138,141,79,236,{222,64,73},{-233,76,88}},{TEXT("Van"),-152,152,84,245,{238,71,87},{-246,87,98}}};
    const int32 CarMix[] = {1,0,2,3,0,2,1,0,2};
    const FLinearColor CarPaints[] = {{.72f,.73f,.72f},{.30f,.32f,.34f},{.012f,.013f,.016f},{.055f,.062f,.072f},
        {.30f,.012f,.012f},{.016f,.045f,.16f},{.62f,.63f,.62f},{.045f,.09f,.075f},{.28f,.25f,.20f}};
}

void AHelsinkiTraffic::Configure(const TArray<FVector>& Road, UMaterialInterface* Surface,const FLand* InLand)
{
    Land = InLand && InLand->Ready() ? InLand : nullptr;
    // One closed right-hand route, with low-speed semicircles at the two ends.
    auto Add = [&](FVector P)
    {
        P.Z = 72;
        Arc.Add(Lane.IsEmpty() ? 0. : Arc.Last()+FVector::Dist(Lane.Last(),P));
        Lane.Add(P);
    };
    for (int Sign : {1,-1})
    {
        const int Start = Sign>0 ? 1 : Road.Num()-2;
        const int End = Sign>0 ? Road.Num()-2 : 1;
        for (int I=Start; I!=End+Sign; I+=Sign)
        {
            const FVector T = (Road[I+Sign]-Road[I-Sign]).GetSafeNormal();
            Add(Road[I]+(FVector::UpVector^T)*265);
        }
        if (Sign==1) Airport = Arc.Last();
        const FVector Offset = Lane.Last()-Road[End]-FVector(0,0,72);
        for (int K=1; K<18; ++K) Add(Road[End]+Offset.RotateAngleAxis(-10*K,FVector::UpVector));
    }
    Add(Lane[0]);
    BuildPeople(Surface);
    BuildFlights();
    FVehicleArt Art;
    if (FApp::CanEverRender() && !ensure(Art.Read(TEXT("Traffic")))) return;
    for (int I=0; I<Loop+(Land ? Roaming : 0); ++I)
    {
        FCar& Car = Cars.AddDefaulted_GetRef();
        Car.Distance = Wrap(Airport-7400+(I%Loop)*Arc.Last()/Loop);
        // Stagger the first distant updates across frames.
        Car.Accumulated = -0.1*I/36.;
        Car.Cruise = 1300+(I*7%9)*85;
        Car.Speed = 420;
        Car.Body = NewObject<UBoxComponent>(this);
        Car.Body->SetupAttachment(GetRootComponent());
        const FModel& Model = CarModels[CarMix[I%UE_ARRAY_COUNT(CarMix)]];
        Car.Body->InitBoxExtent({Model.Length,90,64});
        Car.Body->SetCollisionProfileName(TEXT("BlockAllDynamic"));
        if (I<Loop) Place(Car);
        else Car.Body->SetWorldLocation(FVector(I*1000.,3e6,-90000));
        Car.Body->RegisterComponent();
        if (!FApp::CanEverRender()) continue;
        TArray<TPair<FName,UMaterialInstanceDynamic*>> Finishes;
        Art.Mount(Model.Name,Car.Body,{0,0,-71},FRotator::ZeroRotator,&Finishes)->SetCullDistance(125000);
        for (const auto& Pair : Finishes)
        {
            if (Pair.Key==FName(TEXT("r34:paint"))) Pair.Value->SetVectorParameterValue(TEXT("Tint"),CarPaints[(I*5+I/9)%UE_ARRAY_COUNT(CarPaints)]);
            if (Pair.Key==FName(TEXT("car_bulb"))) Car.Bulbs.Add(Pair.Value);
            if (Pair.Key==FName(TEXT("car_tail"))) Car.Tails.Add(Pair.Value);
        }
        // Two headlamps, then two tail lamps.
        Car.Nose = Model.Length+12;
        Car.Glow = UGlowCards::Make(Car.Body,false);
        for (double S : {-1.,1.}) Car.Glow->Put(Model.Lamp*FVector(1,S,1)-FVector(0,0,71),FLinearColor::Black,24,FVector::ForwardVector,.9f);
        for (double S : {-1.,1.}) Car.Glow->Put(Model.Tail*FVector(1,S,1)-FVector(0,0,71),FLinearColor::Black,18,-FVector::ForwardVector,.8f);
        // Indicators, left and right, front and rear.
        for (double S : {-1.,1.}) for (const FVector& At : {Model.Lamp,Model.Tail}) Car.Glow->Put(At*FVector(1,S*1.1,1)-FVector(0,0,83),FLinearColor::Black,15);
        for (int32 W=0; W<4; ++W)
        {
            const double Side = W%2 ? 1 : -1;
            // The hub turns; the wheel on it faces outwards.
            auto* Hub = NewObject<USceneComponent>(this);
            Hub->SetupAttachment(Car.Body);
            Hub->SetRelativeLocation({W<2 ? Model.Front : Model.Rear,Side*Model.Track,-71+31.6});
            Hub->RegisterComponent();
            Art.Mount(TEXT("Wheel"),Hub,FVector::ZeroVector,FRotator(0,Side<0 ? 180 : 0,0))->SetCullDistance(40000);
            Car.Wheels[W] = Hub;
        }
    }
}

double AHelsinkiTraffic::Wrap(double D) const
{
    const double Length = Arc.Last();
    return D-Length*FMath::FloorToDouble(D/Length);
}

FVector AHelsinkiTraffic::Point(double D) const
{
    D = Wrap(D);
    const int I = FMath::Clamp(Algo::UpperBound(Arc,D),1,Arc.Num()-1);
    return FMath::Lerp(Lane[I-1],Lane[I],(D-Arc[I-1])/(Arc[I]-Arc[I-1]));
}

FVector AHelsinkiTraffic::Left(double D) const
{
    return ((Point(D+90)-Point(D-90)).GetSafeNormal2D())^FVector::UpVector;
}

void AHelsinkiTraffic::Place(FCar& Car)
{
    Car.Body->SetWorldLocationAndRotation(Point(Car.Distance)+Left(Car.Distance)*Car.Side,
        (Point(Car.Distance+90)-Point(Car.Distance-90)).Rotation()+FRotator(0,Car.Turned,0));
}

FVector AHelsinkiTraffic::CarPosition(int32 Index) const
{
    return Cars[Index].Body->GetComponentLocation();
}

TArray<FTransform> AHelsinkiTraffic::FlightPlaces() const
{
    TArray<FTransform> Places;
    for (const FFlight& Flight : Flights) if (Flight.Root) Places.Add(Flight.Root->GetComponentTransform());
    return Places;
}

void AHelsinkiTraffic::AdvanceCars(double FrameTime,double Wetness,const TArray<FVector>& Obstacles)
{
    TArray<int32> Order;
    for (int32 I=0; I<FMath::Min<int32>(Loop,Cars.Num()); ++I) Order.Add(I);
    Order.Sort([this](int32 A,int32 B) { return Cars[A].Distance<Cars[B].Distance; });
    for (int32 Rank=0; Rank<Order.Num(); ++Rank)
    {
        const int32 I = Order[Rank];
        FCar& Car = Cars[I];
        const FVector Position = CarPosition(I);
        Car.Accumulated += FrameTime;
        const bool Distant = FVector::DistSquared(Viewer,Position)>FMath::Square(20000.);
        if (Distant && Car.Accumulated<.1) continue;
        const double Dt = Distant ? .1 : FMath::Max(FrameTime,Car.Accumulated);
        Car.Accumulated = Distant ? Car.Accumulated-Dt : 0.;
        ++RoadUpdates;
        const double D = Car.Distance;
        const double ToTurn = FMath::Min(Wrap(Airport-D+900),Wrap(900-D));
        const double Braking = FMath::Max(290.,410-155*Wetness);
        double Target = FMath::Min(Car.Cruise*(1-.28*Wetness),
            FMath::Sqrt(220.*220+2*Braking*FMath::Max(0.,ToTurn-1200)));
        if (FMath::Abs(D-Airport)<10000) Target = FMath::Min(Target,540.);
        // The next car in the same lane, or in the one it is moving to.
        const FCar* Leader = nullptr;
        double Gap = 1e9;
        for (int32 K=1; K<Order.Num(); ++K)
        {
            const FCar& Other = Cars[Order[(Rank+K)%Order.Num()]];
            const double Off = Wrap(Other.Distance-D)-650;
            if (Off>30000) break;
            if (FMath::Abs(Other.Side-Car.Side)>230 && FMath::Abs(Other.Side-Car.Aim)>230) continue;
            // One alongside is not in the way of moving back in behind it.
            Leader = &Other;
            Gap = Off;
            break;
        }
        const double Open = Gap;
        bool Stuck = false;
        for (const FVector& P : Obstacles)
        {
            if (P.Z>300 || FVector::DistSquared2D(P,Position)>FMath::Square(9000.)) continue;
            // Sample the lane ahead rather than a straight ray through a bend.
            for (double Ahead=0; Ahead<=8500 && Ahead<Gap+500; Ahead+=130)
                if (FVector::DistSquared2D(Point(D+Ahead)+Left(D+Ahead)*Car.Side,P)<FMath::Square(270.))
                {
                    Stuck |= Ahead<2200;
                    Gap = FMath::Min(Gap,Ahead-415);
                    break;
                }
        }
        // Pass on a clear straight, well away from the slow stretches at the ends.
        const double Ends = FMath::Min3(ToTurn,Wrap(Airport-D-10000),Wrap(-D));
        Car.Blocked = Stuck && Car.Speed<30 ? Car.Blocked+Dt : 0;
        Car.Itch = Car.Itch<0 || (Leader && Open<3500 && Car.Cruise>Leader->Speed+140) ? Car.Itch+Dt : 0;
        if (Car.Aim==0 && Car.Side<20)
        {
            const bool Parked = Car.Blocked>5 && !Afoot;
            const double Ahead = Parked ? 0. : Leader ? Leader->Speed : 1e9, Fast = FMath::Max(700.,Car.Cruise*1.12);
            if (Parked || (Car.Itch>4+I%5*3 && Open<3200 && Open>300 && Car.Speed>700 && Car.Cruise>Ahead+140))
            {
                const double Time = (Gap+650+1400)/FMath::Max(150.,Fast-Ahead), Reach = Time*Fast;
                const FVector A = Point(D+300)-Point(D), B = Point(D+Reach)-Point(D+Reach-300);
                if (Reach<Ends && (A.GetSafeNormal()|B.GetSafeNormal())>.985 && Clear(Car,Reach,Time,Obstacles)) { Car.Aim = 530; Car.Itch = -75; ++Passes; }
            }
        }
        else if (Car.Aim>0)
        {
            Target = FMath::Min(Car.Cruise*1.12*(1-.28*Wetness),FMath::Max(Target,Car.Cruise));
            // Back in once past, or behind if somebody comes after all.
            bool Room = true;
            for (int32 J : Order)
            {
                const double Off = Wrap(Cars[J].Distance-D+20000)-20000;
                if (J!=I && FMath::Abs(Cars[J].Side)<230 && Off>-1000 && Off<900) Room = false;
            }
            for (const FVector& P : Obstacles) if (FVector::DistSquared2D(P,Position-Left(D)*Car.Side)<FMath::Square(1000.)) Room = false;
            if (Room && (Car.Side>400 || !Clear(Car,3000,2,Obstacles))) Car.Aim = 0;
        }
        const double Across = FMath::Clamp(Car.Speed*.16,60.,230.);
        const double Slid = FMath::FInterpConstantTo(Car.Side,Car.Aim,Dt,Across)-Car.Side;
        Car.Side += Slid;
        Car.Blink = Car.Aim>Car.Side+40 ? -1.f : Car.Aim<Car.Side-40 ? 1.f : 0.f;
        Car.Turned = Car.Speed>50 ? FMath::RadiansToDegrees(FMath::Atan2(-Slid/Dt,Car.Speed)) : 0;
        Target = FMath::Min(Target,FMath::Sqrt(2*Braking*FMath::Max(0.,Gap)));
        if (Target<Car.Speed-Braking*Dt*.3) Car.Slowing = .35; else Car.Slowing -= Dt;
        Car.Speed = FMath::Clamp(Target,Car.Speed-Braking*Dt,Car.Speed+195*Dt);
        const double Travel = FMath::Clamp(Car.Speed*Dt,0.,FMath::Max(0.,Gap));
        if (Travel<Car.Speed*Dt) Car.Speed = 0;
        Car.Distance = Wrap(D+Travel);
        Place(Car);
        if (!Distant && Wetness>.02f && Trace && FVector::DistSquared(Viewer,CarPosition(I))<FMath::Square(16000.))
            for (int32 W=0; W<2; ++W)
                if (const USceneComponent* Hub = Car.Wheels[2+W])
                    Trace->Fling(Hub->GetComponentLocation()-FVector(0,0,30),Car.Body->GetForwardVector()*Car.Speed,float(Car.Speed),Wetness,0,.95f,Car.Spray[W],float(Dt));
        // Tracks in a street the plough has not reached.
        if (const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>(); Trace && Game && Game->Weather.Road>.7f && !Distant && FVector::DistSquared(Viewer,CarPosition(I))<FMath::Square(12000.))
        {
            for (int32 W=0; W<2; ++W)
                if (const USceneComponent* Hub = Car.Wheels[2+W])
                {
                    const FVector At = Hub->GetComponentLocation()-FVector(0,0,29.6);
                    const double Gone = FVector::Dist2D(Car.Rut[W],At);
                    if (Gone<240) continue;
                    if (Gone<700) Trace->Furrow(Car.Rut[W],At,22,.45f,UTyreTrace::RoadSnow);
                    Car.Rut[W] = At;
                }
        }
        if (!Distant)
        {
            Car.Turn = FMath::Fmod(Car.Turn+FMath::RadiansToDegrees(Travel/31.6),360.);
            for (USceneComponent* Hub : Car.Wheels) if (Hub) Hub->SetRelativeRotation(FRotator(-Car.Turn,0,0));
        }
    }
}

void AHelsinkiTraffic::Tick(float Seconds)
{
    Super::Tick(Seconds);
    if (Cars.IsEmpty()) return;
    const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
    if (const auto* PC = GetWorld()->GetFirstPlayerController())
        if (PC->PlayerCameraManager && PC->GetPawn())
        {
            // The eye, except for a camera that only trails behind.
            const FVector Eye = PC->PlayerCameraManager->GetCameraLocation(), Own = PC->GetPawn()->GetActorLocation();
            Viewer = FVector::DistSquared(Eye,Own)>FMath::Square(8000.) && !Eye.IsNearlyZero() ? Eye : Own;
        }
    TArray<FVector> Obstacles;
    for (TActorIterator<ASkyline> It(GetWorld()); It; ++It) Obstacles.Add(It->GetActorLocation());
    for (TActorIterator<AWalker> It(GetWorld()); It; ++It)
        if (!It->IsHidden()) Obstacles.Add(It->GetActorLocation());
    Fly(FMath::Min(Seconds,.1f),Game->Weather,Obstacles);
    Walk(FMath::Min(Seconds,.1f),Game->Weather.Liquid(),Obstacles);
    Afoot = false;
    if (const auto* PC = GetWorld()->GetFirstPlayerController()) Afoot = Cast<AWalker>(PC->GetPawn())!=nullptr;
    AdvanceCars(FMath::Min(Seconds,.1f),Game->Weather.Slippery(),Obstacles);
    if (Land) Roam(FMath::Min(Seconds,.1f),Game->Weather.Slippery(),Obstacles);
    if (FApp::CanEverRender()) LightCars(Game->LampsLit());
    HearCars(Seconds,Game->Weather.Wetness);
}

void AHelsinkiTraffic::HearCars(float Dt,float Wetness)
{
    const auto* PC = GetWorld()->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager || Dt<=0) return;
    if (Voices.IsEmpty())
        for (int32 I=0; I<5; ++I)
        {
            auto& Voice = Voices.AddDefaulted_GetRef();
            Voice.Sound = NewObject<UPasserSound>(this);
            JetSounds.Add(Voice.Sound);
            Voice.Player = USynthSound::Place(Voice.Sound,GetRootComponent(),300);
            if (Voice.Player) Voice.Player->SetUsingAbsoluteLocation(true);
        }
    const FVector Ear = PC->PlayerCameraManager->GetCameraLocation();
    constexpr double Reach = 20000;
    TArray<TPair<double,int32>> Near;
    for (int32 I=0; I<Cars.Num(); ++I)
        if (const double Far = FVector::Dist(Ear,CarPosition(I)); Far<Reach) Near.Emplace(Far,I);
    Near.Sort([](const auto& A,const auto& B) { return A.Key<B.Key; });
    if (Near.Num()>Voices.Num()) Near.SetNum(Voices.Num());
    const float Shut = FSoundscape::Enclosed(GetWorld()) ? 1.f : 0.f;
    for (auto& Voice : Voices)
    {
        const int32 Spot = Near.IndexOfByPredicate([&](const auto& N) { return N.Value==Voice.Car; });
        if (Spot!=INDEX_NONE) { Near.RemoveAt(Spot); Voice.Rest = .25f; continue; }
        Voice.Sound->Gain.Store(0.f);
        if ((Voice.Rest -= Dt)<=0) Voice.Car = -1;
    }
    for (auto& Voice : Voices)
    {
        if (Voice.Car<0 && Near.Num())
        {
            Voice.Car = Near[0].Value;
            Near.RemoveAt(0);
            Voice.Rest = .25f;
            Voice.Last = Cars[Voice.Car].Speed;
            Voice.Sound->Kind.Store(FMath::Frac(Voice.Car*.618f));
            Voice.Sound->Van.Store(Voice.Car%4==3);
        }
        if (Voice.Car<0 || Voice.Rest<.25f) continue;
        const FCar& Car = Cars[Voice.Car];
        const FVector At = CarPosition(Voice.Car);
        const float Metres = float(FVector::Dist(Ear,At)/100);
        if (Voice.Player) Voice.Player->SetWorldLocation(At);
        Voice.Sound->Speed.Store(float(Car.Speed/100));
        const double Gain = (Car.Speed-Voice.Last)/Dt;
        Voice.Last = Car.Speed;
        Voice.Sound->Load.Store(Gain>60 ? 1.f : Gain<-60 || Car.Speed<30 ? .06f : .32f);
        Voice.Sound->Wet.Store(Wetness);
        Voice.Sound->Shut.Store(Shut);
        Voice.Sound->Distance.Store(Metres);
        Voice.Sound->Gain.Store(FMath::Min(1.f,7/FMath::Max(Metres,1.f))*FMath::Clamp((200-Metres)/70,0.f,1.f));
    }
}

void AHelsinkiTraffic::LightCars(float Lit)
{
    // Lamps are on all day by law; after dark they matter.
    if (CarBeams.IsEmpty())
        for (int32 I=0; I<8; ++I)
        {
            auto* Beam = NewObject<USpotLightComponent>(this);
            Beam->SetupAttachment(GetRootComponent());
            Beam->SetMobility(EComponentMobility::Movable);
            Beam->SetIntensityUnits(ELightUnits::Candelas);
            Beam->SetLightColor(FLinearColor(1.f,.93f,.82f));
            Beam->SetOuterConeAngle(26);
            Beam->SetInnerConeAngle(4);
            Beam->SetAttenuationRadius(6500);
            Beam->SetCastShadows(false);
            Beam->SetVisibility(false);
            Beam->RegisterComponent();
            CarBeams.Add(Beam);
        }
    TArray<TPair<double,int32>> Near;
    for (int32 I=0; I<Cars.Num(); ++I)
    {
        FCar& Car = Cars[I];
        const float Brake = Car.Slowing>0 || Car.Speed<5 ? 1.f : 0.f;
        if (Car.Glow && (!FMath::IsNearlyEqual(Lit,Car.ShownLit,.01f) || Brake!=Car.ShownBrake))
        {
            Car.ShownLit = Lit; Car.ShownBrake = Brake;
            const float Head = .25f+2.2f*Lit, Tail = .30f*Lit+1.3f*Brake;
            for (int32 S=0; S<2; ++S)
            {
                Car.Glow->Shine(S,FLinearColor(1.f,.93f,.82f)*Head);
                Car.Glow->Shine(2+S,FLinearColor(1.f,.03f,.02f)*Tail);
            }
            for (auto* Look : Car.Bulbs) Look->SetScalarParameterValue(TEXT("Glow"),2+7*Lit);
            for (auto* Look : Car.Tails)
            {
                Look->SetVectorParameterValue(TEXT("Tint"),FMath::Lerp(FLinearColor(.36f,.004f,.006f),FLinearColor(1.f,.02f,.015f),FMath::Max(Lit,Brake)));
                Look->SetScalarParameterValue(TEXT("Glow"),.12f+.8f*Lit+3*Brake);
            }
        }
        const float Flash = Car.Blink!=0 && FMath::Frac(GetWorld()->GetTimeSeconds()*1.45+I*.37)<.5 ? Car.Blink : 0.f;
        if (Car.Glow && Flash!=Car.ShownBlink)
        {
            Car.ShownBlink = Flash;
            for (int32 S=0; S<4; ++S) Car.Glow->Shine(4+S,FLinearColor(1.f,.36f,.02f)*(Flash!=0 && (S>=2)==(Flash>0) ? 2.6f : 0.f));
        }
        if (Lit>.05f) if (const double Far = FVector::Dist(Viewer,CarPosition(I)); Far<22000) Near.Emplace(Far,I);
    }
    Near.Sort([](const auto& A,const auto& B) { return A.Key<B.Key; });
    for (int32 I=0; I<CarBeams.Num(); ++I)
    {
        CarBeams[I]->SetVisibility(I<Near.Num());
        if (I>=Near.Num()) continue;
        const FCar& Car = Cars[Near[I].Value];
        const FTransform& Body = Car.Body->GetComponentTransform();
        CarBeams[I]->SetWorldLocationAndRotation(Body.TransformPosition({Car.Nose,0,2}),Body.GetRotation()*FQuat(FRotator(-5,1.5,0)));
        // One that has closed up behind the player would light the whole cabin.
        const float Room = FMath::Square(FMath::Clamp(float(Near[I].Key/1800),.2f,1.f));
        CarBeams[I]->SetCastShadows(I<2);
        CarBeams[I]->SetIntensity(3200*GetWorld()->GetAuthGameMode<ASimGameMode>()->Sight.Lamp*Lit*Room*FMath::Clamp(float((22000-Near[I].Key)/6000),0.f,1.f));
    }
}

float AHelsinkiTraffic::Wake(const FVector& Where,const FVector& Heading) const
{
    float Deepest = 0;
    for (const FCar& Car : Cars)
    {
        const FVector Gap = Car.Body->GetComponentLocation()-Where;
        if (Gap.SizeSquared()>FMath::Square(3500.)) continue;
        const FVector Ahead = Car.Body->GetForwardVector();
        const double Behind = FVector::DotProduct(Gap,Ahead);
        const double Across = (Gap-Ahead*Behind).Size2D();
        if (Behind<=0 || Across>=200 || FMath::Abs(Gap.Z)>200) continue;
        const double Aligned = FMath::Max(0.,FVector::DotProduct(Heading,Ahead));
        Deepest = FMath::Max(Deepest,float(FMath::Clamp((3500-Behind)/3000,0.,1.)*(1-Across/200)*Aligned));
    }
    return Deepest;
}
