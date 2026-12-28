#include "Scenery.h"
#include "Helsinki.h"
#include "LakeRoad.h"
#include "RaceTrack.h"
#include "../../Tools/Flight/Circuit.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"

using namespace Helsinki;

void FScenery::Begin(AActor* Owner,UMaterialInterface* Surface)
{
    Region = Owner;
    struct FFinish { const TCHAR* Look; FLinearColor Shade; };
    static const FFinish Finishes[] = {{TEXT("M_Brick"),{.37f,.103f,.052f}},{TEXT("M_Paint"),{.56f,.41f,.19f}},{TEXT("M_Paint"),{.42f,.45f,.46f}},{TEXT("M_Paint"),{.72f,.68f,.56f}}};
    for (const FFinish& Finish : Finishes)
    {
        auto* Base = LoadObject<UMaterialInterface>(nullptr,*FString::Printf(TEXT("/Game/Environment/%s.%s"),Finish.Look,Finish.Look));
        auto* Coat = UMaterialInstanceDynamic::Create(Base ? Base : Surface,Region);
        Coat->SetVectorParameterValue(TEXT("Color"),Finish.Shade);
        Coats.Add(Coat);
    }
}

UStaticMesh* FScenery::Mesh(const TCHAR* Name) const
{
    auto* Found = LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/Environment/Props/SM_%s.SM_%s"),Name,Name));
    ensureMsgf(Found,TEXT("No mesh for %s"),Name);
    return Found;
}

void FScenery::Place(const TCHAR* Name,FVector At,double Yaw,int32 Coat,FVector Size)
{
    auto& Group = Kits.FindOrAdd(FString::Printf(TEXT("%s%d"),Name,Coat));
    if (!Group)
    {
        Group = NewObject<UInstancedStaticMeshComponent>(Region);
        Group->SetupAttachment(Region->GetRootComponent());
        auto* Shape = Mesh(Name);
        Group->SetStaticMesh(Shape);
        Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Group->bAffectDistanceFieldLighting = false;
        if (Shape) if (const int32 Skin = Shape->GetMaterialIndex(TEXT("Skin")); Skin>=0) Group->SetMaterial(Skin,Coats[Coat]);
    }
    Group->AddInstance(FTransform(FRotator(0,Yaw,0),At,Size));
}

void FScenery::Solid(const TCHAR* Name,FVector At,double Yaw)
{
    Place(Name,At,Yaw);
    if (!Shield)
    {
        Shield = NewObject<UInstancedStaticMeshComponent>(Region);
        Shield->SetupAttachment(Region->GetRootComponent());
        Shield->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
        Shield->SetCollisionProfileName(TEXT("BlockAllDynamic"));
        Shield->SetHiddenInGame(true);
        Shield->SetCastShadow(false);
        Shield->bAffectDistanceFieldLighting = false;
    }
    if (const auto* Shape = Mesh(Name))
    {
        const FBox Box = Shape->GetBoundingBox();
        const FTransform Where(FRotator(0,Yaw,0),At);
        Shield->AddInstance(FTransform(Where.GetRotation(),Where.TransformPosition(Box.GetCenter()),Box.GetSize()/100));
    }
}

void FScenery::Finish()
{
    for (auto& Pair : Kits) if (!Pair.Value->IsRegistered()) Pair.Value->RegisterComponent();
    if (Shield && !Shield->IsRegistered()) Shield->RegisterComponent();
}

void FScenery::Street()
{
    auto Crossing = [](double X,double Clear)
    {
        for (int Column=0; Column<=4; ++Column) if (FMath::Abs(X-(-50400.+Column*24000))<Clear) return true;
        return false;
    };
    for (int Row=0; Row<=15; ++Row)
    {
        const double Y = -7000.-Row*4200;
        for (double S : {-1.,1.})
        {
            // Granite kerbs, open where the cross streets come in.
            for (int I=0; I<192; ++I)
                if (const double X = -50150.+I*500; !Crossing(X,610)) Place(TEXT("Kerb"),{X,Y+S*358,0},S>0 ? 180 : 0);
            // Traffic keeps right: signs stand on the right and face the driver.
            const double Heading = S>0 ? 0 : 180;
            for (int Column=0; Column<4; ++Column)
            {
                const double Corner = -50400.+Column*24000, Along = S>0 ? 1 : -1, In = S>0 ? Corner+1500 : Corner+24000-1500;
                Place(TEXT("SignSpeed"),{In,Y+S*400,0},Heading+90);
                Place(TEXT("SignYield"),{(S>0 ? Corner+24000 : Corner)-Along*900,Y+S*400,0},Heading+90);
                if ((Row+Column)%2==0)
                {
                    Solid(TEXT("Shelter"),{In+Along*4700,Y+S*620,0},S>0 ? 180 : 0);
                    Place(TEXT("Bin"),{In+Along*4990,Y+S*585,0},S>0 ? 180 : 0);
                }
                else Place(TEXT("Bench"),{In+Along*7000,Y+S*575,0},S>0 ? 180 : 0);
                Place(TEXT("Bin"),{In+Along*11300,Y+S*560,0},S>0 ? 180 : 0);
                Solid(TEXT("Cabinet"),{In+Along*14100,Y+S*600,0},S>0 ? 180 : 0);
            }
        }
    }
}

void FScenery::Airport()
{
    const auto Out = ::Circuit::TaxiPath(false), Back = ::Circuit::TaxiPath(true);
    // Nothing within a wing of where the aircraft taxi.
    auto Clear = [&](FVector P)
    {
        for (const auto* Way : {&Out,&Back})
            for (const auto& Point : *Way)
                if (FVector::DistSquared2D(P,Taxi(Point.x,Point.y))<FMath::Square(2450.)) return false;
        return true;
    };
    auto Park = [&](const TCHAR* Name,double X,double Y,double Yaw)
    {
        if (Clear({X,Y,0})) Solid(Name,{X,Y,3},Yaw);
    };
    // Terminal: air bridges, and at each gate what turns an aircraft round.
    for (int I=0; I<12; ++I)
    {
        const double X = 38000.+I*7200, Y = Stand+3650;
        Solid(TEXT("JetBridge"),{X,Stand+1650,0});
        if (I==11) break;
        const int Kind = I%4;
        Park(Kind==0 ? TEXT("Tanker") : Kind==1 ? TEXT("Catering") : Kind==2 ? TEXT("Tug") : TEXT("Stairs"),X+2450,Y-900,90+I*7%20);
        Park(TEXT("Tractor"),X+4050,Y-420,90);
        Park(TEXT("Dolly"),X+4050,Y-780,90);
        Park(I%2 ? TEXT("Loader") : TEXT("Power"),X+4900,Y-1200,60+I*23%50);
        for (int C=0; C<4; ++C) Place(TEXT("Cone"),{X+1100.+C*230,Y+250,3});
        Place(TEXT("Extinguisher"),{X+560,Y-600,3},30);
        Solid(TEXT("Mast"),{X+3600,Stand+320,0});
    }
    // Round the hangar.
    for (double X : {-3120.,3120.}) for (double Y : {-2420.,2420.}) Place(TEXT("Column"),{X,Stand+Y,0});
    for (int I=-3; I<=3; ++I) Place(TEXT("Truss"),{I*960.,Stand,1718});
    for (int I=0; I<3; ++I) Solid(TEXT("Workshop"),{-2650.+I*420,Stand-2425,3});
    Solid(TEXT("Shelf"),{-1350,Stand-2430,3});
    for (int I=0; I<4; ++I) Solid(TEXT("Shelf"),{-2600.+I*300,Stand+2425,3},180);
    Solid(TEXT("TyreRack"),{-1300,Stand+2425,3},180);
    Solid(TEXT("Cart"),{-900,Stand+2400,3},180);
    Solid(TEXT("Cart"),{2300,Stand-2400,3});
    Solid(TEXT("Workshop"),{1900,Stand+2425,3},180);
    for (double X : {-400.,2700.}) Place(TEXT("Extinguisher"),{X,Stand+2380,3},-90);
    Park(TEXT("Tug"),-5600,Stand+4300,20);
    Park(TEXT("Stairs"),-4300,Stand+4600,0);
    Park(TEXT("Power"),-3000,Stand+4300,90);
    Park(TEXT("Tanker"),-1500,Stand+4500,180);
    Park(TEXT("Loader"),300,Stand+4400,170);
    // Steel between the wall panels.
    for (int I=-2; I<=2; ++I)
        for (double S : {-1.,1.}) if (S>0 || I<1) Place(TEXT("Column"),{I*960.+(I==0 ? 0 : 0),Stand+S*2462,0});
    Park(TEXT("Tractor"),-7300,Stand+4500,0);
    Park(TEXT("Dolly"),-7750,Stand+4500,0);
    for (double X : {-9300.,9300.}) for (double Y : {-5000.,4700.}) if (Clear({X,Stand+Y,0})) Solid(TEXT("Mast"),{X,Stand+Y,0},Y>0 ? 180 : 0);
    // Chocks and cones where the aircraft stands.
    for (double Y : {-290.,290.}) Place(TEXT("Chock"),{-190,Stand+Y,3},0);
    // The perimeter, between the car park and the apron and along the terminal.
    for (int I=0; I<17; ++I)
    {
        const double X = -9450+I*500;
        if (X<-3700) Solid(TEXT("Fence"),{X,Stand-5230,0},180);
    }
    for (int I=0; I<50; ++I) if (const double X = 4300+I*500; X<30800) Solid(TEXT("Fence"),{X,Stand-5230,0},180);
    // Signs along the taxiway, and the wind.
    for (double X=-9000; X<=138000; X+=21000)
    {
        Place(TEXT("TaxiSignA"),{X,Runway-30000-3750,0},90);
        Place(TEXT("TaxiSignRunway"),{X+900,Runway-30000+3850,0},90);
    }
    Place(TEXT("TaxiSignApron"),{10900,Stand+5450,0},90);
    for (double X : {-9000.,152000.,309000.}) Solid(TEXT("Windsock"),{X,Runway+9500,0},30);
    // Car park.
    for (int I=0; I<2; ++I) Place(TEXT("Bench"),{-900.+I*420,Parking+1180,3},180);
    Place(TEXT("Bin"),{-1200,Parking+1180,3},180);
    Solid(TEXT("Shelter"),{-2050,Parking+1150,3},180);
    Place(TEXT("Rack"),{2300,Parking+1140,3},180);
    for (int I=0; I<3; ++I) Solid(TEXT("Flagpole"),{3300.+I*420,Parking+1400,0},20);
}

void FScenery::Circuit(const FRaceTrack& Track)
{
    if (!Track.Ready()) return;
    auto* World = Region->GetWorld();
    auto Ground = [&](FVector P,double& Z,double From=1500)
    {
        FHitResult Hit;
        if (!World->LineTraceSingleByChannel(Hit,P+FVector(0,0,From),P-FVector(0,0,3000),ECC_Visibility)) return false;
        Z = Hit.ImpactPoint.Z;
        return true;
    };
    const int32 N = Track.Path.Num();
    // Beside the lap, facing it. Out counts from the edge of the road. Left out where the ground slopes or another stretch is close.
    auto Beside = [&](const TCHAR* Name,double S,double Side,double Out,double Room,double Level,bool Hard)
    {
        const auto Here = Track.Locate(Track.Pose(S,0,0).GetLocation());
        const FTransform Pose = Track.Pose(S,Side*(Here.Half+Out),0);
        double Low = 1e9, High = -1e9;
        for (double A : {-1.,0.,1.}) for (double B : {0.,1.})
        {
            const FVector P = Pose.TransformPosition(FVector(A*Room,Side*B*Room*.6,0));
            double Z = 0;
            if (Track.Locate(P).Away<Here.Half+Out*.75 || !Ground(P,Z)) return false;
            Low = FMath::Min(Low,Z); High = FMath::Max(High,Z);
        }
        if (High-Low>Level) return false;
        const FVector At(FVector2D(Pose.GetLocation()),Low);
        const double Yaw = Pose.Rotator().Yaw+(Side>0 ? 180 : 0);
        if (Hard) Solid(Name,At,Yaw); else Place(Name,At,Yaw);
        return true;
    };
    const double PitSide = Track.PitSide();
    // Room for the stands among the trees.
    TArray<UInstancedStaticMeshComponent*> Woods;
    Region->GetComponents(Woods);
    Woods.RemoveAll([](auto* Group) { return !Group->GetStaticMesh() || !(Group->GetStaticMesh()->GetName()==TEXT("SM_Pine") || Group->GetStaticMesh()->GetName()==TEXT("SM_Spruce") || Group->GetStaticMesh()->GetName()==TEXT("SM_Birch")); });
    auto Fell = [&](FVector Middle,double Radius)
    {
        for (auto* Group : Woods)
        {
            const auto Felled = Group->GetInstancesOverlappingSphere(Middle,Radius,true);
            if (!Felled.IsEmpty()) Group->RemoveInstances(Felled);
        }
    };
    int Stands = 0, Posts = 0, Boards = 0;
    for (double S=-90; S<=120; S+=14)
        if (Beside(TEXT("Stand"),S,-PitSide,1300,640,170,true))
        {
            ++Stands;
            Fell(Track.Pose(S,-PitSide*(Track.Locate(Track.Pose(S,0,0).GetLocation()).Half+1700),0).GetLocation(),1050);
        }
    const TCHAR* Names[] = {TEXT("BoardA"),TEXT("BoardB"),TEXT("BoardC")};
    for (int32 S=30; S<N; S+=230)
        for (double Side : {1.,-1.}) if (Beside(TEXT("Marshal"),S,Side,1500,190,70,true)) { ++Posts; UE_LOG(LogTemp,Display,TEXT("Marshal post at %d, side %.0f"),S,Side); break; }
    for (int32 S=20; S<N; S+=9)
    {
        // Three in a row, then a gap.
        if (S/9%14>4) continue;
        const double Side = S/126%2 ? 1 : -1;
        Boards += Beside(Names[S/126%3],S,Side,1230,300,60,false);
    }
    const FVector Pit = Track.PitAt();
    double Z = 0;
    if (Ground(Pit+FVector(0,0,300),Z) && Pit.Z>-9e8)
    {
        const auto Here = Track.Locate(Pit);
        for (int I=0; I<9; ++I)
        {
            const TCHAR* What[] = {TEXT("Cart"),TEXT("TyreRack"),TEXT("Workshop")};
            const FTransform Pose = Track.Pose(Here.S-24+I*6,Here.Lateral+PitSide*330,0);
            if (Ground(Pose.GetLocation(),Z,220)) Solid(What[I%3],FVector(FVector2D(Pose.GetLocation()),Z),Pose.Rotator().Yaw+(PitSide>0 ? 180 : 0));
        }
        for (int I=0; I<4; ++I)
        {
            const FTransform Pose = Track.Pose(Here.S+44+I*1.6,Here.Lateral+PitSide*380,0);
            if (Ground(Pose.GetLocation(),Z)) Solid(TEXT("Toilet"),FVector(FVector2D(Pose.GetLocation()),Z),Pose.Rotator().Yaw+(PitSide>0 ? 180 : 0));
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Circuit furniture: %d stands, %d marshal posts, %d boards"),Stands,Posts,Boards);
}

void FScenery::Furnish(const FRaceTrack& Track,const FLakeRoad& Lake,const TArray<FVector>& Road)
{
    Street();
    Airport();
    Circuit(Track);
    // Out on the motorway and round the lake.
    for (int I=12; I+20<Road.Num(); I+=95)
    {
        const FVector T = (Road[I+1]-Road[I]).GetSafeNormal(), R(-T.Y,T.X,0);
        Place(TEXT("SignEighty"),Road[I]+R*860,T.Rotation().Yaw+90);
        Place(TEXT("SignEighty"),Road[I+4]-R*860,T.Rotation().Yaw-90);
    }
    const auto& Loop = Lake.Path;
    for (int I=3; I+3<Loop.Num(); ++I)
    {
        const FVector A = Loop[I], B = Loop[I+1], T = (B-A).GetSafeNormal(), R(-T.Y,T.X,0);
        const double Turn = FMath::FindDeltaAngleDegrees((Loop[I-2+0]-Loop[I-3]).Rotation().Yaw,(Loop[I+3]-Loop[I+2]).Rotation().Yaw);
        if (I%130==20) Place(TEXT("SignEighty"),A+R*700,T.Rotation().Yaw+90);
        if (FMath::Abs(Turn)<11 || I<14) continue;
        // On the outside of the bend, its face to the road.
        const double Side = Turn>0 ? -1 : 1;
        const double Length = (B-A).Size();
        if (Length<300) continue;
        const FVector At = (A+B)/2+R*Side*745;
        const double Yaw = T.Rotation().Yaw+(Side>0 ? 180 : 0);
        Place(TEXT("GuardRail"),At,Yaw,0,{Length*1.05/1000,1,1});
    }
    Finish();
}
