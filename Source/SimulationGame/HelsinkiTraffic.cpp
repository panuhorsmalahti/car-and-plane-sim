#include "HelsinkiTraffic.h"
#include "Helsinki.h"
#include "SimGameMode.h"
#include "Skyline.h"
#include "Walker.h"
#include "VehicleMesh.h"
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

static void BuildCommuter(USceneComponent* Parent,UMaterialInterface* Surface,int Index)
{
    using namespace VehicleMesh;
    const EPaint Colours[] = {White,DarkBlue,Red,Alloy,Yellow,Glass};
    const EPaint Paint = Colours[Index%6];
    const bool Van = Index%4==0;
    FPanelMesh Mesh;
    Mesh.Box(Paint,{0,0,62},{430,178,63});
    Mesh.Box(Rubber,{0,0,33},{435,180,13});
    Mesh.Box(Glass,{-12,0,111},{245,161,49});
    Mesh.Box(Paint,{-12,0,139},{235,165,10});
    if (Van) Mesh.Box(Paint,{-77,0,133},{270,178,91});
    for (double S : {-1.,1.})
    {
        Mesh.Box(Paint,{-15,S*81,113},{10,4,50});
        Mesh.Box(Rubber,{86,S*94,107},{17,19,10});
        Mesh.Box(White,{216,S*59,73},{4,49,17});
        Mesh.Box(Red,{-216,S*63,74},{4,42,19});
        for (double X : {-141.,141.})
        {
            Mesh.Disc(Rubber,{X,S*82,32},{0,1,0},32,21);
            Mesh.Disc(Alloy,{X,S*93,32},{0,1,0},19,2);
        }
    }
    Mesh.Box(Rubber,{216,0,67},{5,72,25});
    Mesh.Box(White,{-216,0,57},{4,46,12});
    Mesh.Attach(Parent,{0,0,-70},Surface)->SetCullDistance(125000);
}

void AHelsinkiTraffic::Configure(const TArray<FVector>& Road, UMaterialInterface* Surface)
{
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
    for (int I=0; I<36; ++I)
    {
        FCar& Car = Cars.AddDefaulted_GetRef();
        Car.Distance = Wrap(Airport-7400+I*Arc.Last()/36);
        // Stagger the first distant updates across frames.
        Car.Accumulated = -0.1*I/36.;
        Car.Cruise = 1450+(I%5)*90;
        Car.Speed = 420;
        Car.Body = NewObject<UBoxComponent>(this);
        Car.Body->SetupAttachment(GetRootComponent());
        Car.Body->InitBoxExtent({215,90,64});
        Car.Body->SetCollisionProfileName(TEXT("BlockAllDynamic"));
        Place(Car);
        Car.Body->RegisterComponent();
        if (FApp::CanEverRender()) BuildCommuter(Car.Body,Surface,I);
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

void AHelsinkiTraffic::Place(FCar& Car)
{
    Car.Body->SetWorldLocationAndRotation(Point(Car.Distance),
        (Point(Car.Distance+90)-Point(Car.Distance-90)).Rotation());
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
    // Cars never pass. The next index is the leader even across the route seam.
    for (int I=0; I<Cars.Num(); ++I)
    {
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
        const double Braking = 410-155*Wetness;
        double Target = FMath::Min(Car.Cruise*(1-.28*Wetness),
            FMath::Sqrt(220.*220+2*Braking*FMath::Max(0.,ToTurn-1200)));
        if (FMath::Abs(D-Airport)<10000) Target = FMath::Min(Target,540.);
        double Gap = Wrap(Cars[(I+1)%Cars.Num()].Distance-D)-650;
        for (const FVector& P : Obstacles)
        {
            if (P.Z>300 || FVector::DistSquared2D(P,Position)>FMath::Square(9000.)) continue;
            // Sample the lane ahead rather than a straight ray through a bend.
            for (double Ahead=0; Ahead<=8500 && Ahead<Gap+500; Ahead+=130)
                if (FVector::DistSquared2D(Point(D+Ahead),P)<FMath::Square(270.))
                {
                    Gap = FMath::Min(Gap,Ahead-415);
                    break;
                }
        }
        Target = FMath::Min(Target,FMath::Sqrt(2*Braking*FMath::Max(0.,Gap)));
        Car.Speed = FMath::Clamp(Target,Car.Speed-Braking*Dt,Car.Speed+195*Dt);
        const double Travel = FMath::Clamp(Car.Speed*Dt,0.,FMath::Max(0.,Gap));
        if (Travel<Car.Speed*Dt) Car.Speed = 0;
        Car.Distance = Wrap(D+Travel);
        Place(Car);
    }
}

void AHelsinkiTraffic::Tick(float Seconds)
{
    Super::Tick(Seconds);
    if (Cars.IsEmpty()) return;
    const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
    if (const auto* PC = GetWorld()->GetFirstPlayerController())
        if (const APawn* Pawn = PC->GetPawn()) Viewer = Pawn->GetActorLocation();
    TArray<FVector> Obstacles;
    for (TActorIterator<ASkyline> It(GetWorld()); It; ++It) Obstacles.Add(It->GetActorLocation());
    for (TActorIterator<AWalker> It(GetWorld()); It; ++It)
        if (!It->IsHidden()) Obstacles.Add(It->GetActorLocation());
    Fly(FMath::Min(Seconds,.1f),Game->Weather,Obstacles);
    Walk(FMath::Min(Seconds,.1f),Game->Weather.Rain,Obstacles);
    AdvanceCars(FMath::Min(Seconds,.1f),Game->Weather.Wetness,Obstacles);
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
