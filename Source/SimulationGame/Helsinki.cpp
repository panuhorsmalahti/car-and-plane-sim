#include "Helsinki.h"
#include "HelsinkiTraffic.h"
#include "SimGameMode.h"
#include "VehicleMesh.h"
#include "VehicleArt.h"
#include "Components/BoxComponent.h"
#include "UseTarget.h"
#include "Circuit.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "GameFramework/GameUserSettings.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"

void ASimGameMode::BuildHelsinki()
{
    using namespace Helsinki;
    using namespace VehicleMesh;
    UWorld* World = GetWorld();
    auto* Region = World->SpawnActor<AActor>();
    RegionActor = Region;
    Lake.Layout();
    Track.Load();
    auto* Root = NewObject<USceneComponent>(Region);
    Region->SetRootComponent(Root);
    Root->RegisterComponent();
    TArray<UInstancedStaticMeshComponent*> Batches;
    auto Batch = [&](FLinearColor Shade,UStaticMesh* Shape=nullptr,bool Solid=false)
    {
        auto* Group = NewObject<UInstancedStaticMeshComponent>(Region);
        Group->SetupAttachment(Root);
        // Scenery boxes are Nanite: there are hundreds of thousands of window and roof parts.
        auto* Block_ = Shape || Solid ? nullptr : LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Environment/SM_Block.SM_Block"));
        Group->SetStaticMesh(Shape ? Shape : Block_ ? Block_ : Cube.Get());
        Group->SetCollisionProfileName(Solid ? TEXT("BlockAllDynamic") : TEXT("NoCollision"));
        Batches.Add(Group);
        auto* Paint = Block_ ? LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/M_Paint.M_Paint")) : nullptr;
        Group->CreateDynamicMaterialInstance(0,Paint ? Paint : Surface.Get())
            ->SetVectorParameterValue(TEXT("Color"),Shade);
        return Group;
    };
    auto Part = [](UInstancedStaticMeshComponent* Group,FVector P,FVector Size,double Yaw=0.)
    {
        Group->AddInstance(FTransform(FRotator(0,Yaw,0),P,Size/100.));
    };
    auto Text = [&](FVector P,double Yaw,float Height,const FString& Name)
    {
        auto* Label = NewObject<UTextRenderComponent>(Region);
        Label->SetupAttachment(Root);
        Label->SetText(FText::FromString(Name));
        Label->SetHorizontalAlignment(EHTA_Center);
        Label->SetVerticalAlignment(EVRTA_TextCenter);
        Label->SetWorldSize(Height);
        Label->SetRelativeLocationAndRotation(P,FRotator(0,Yaw,0));
        Label->RegisterComponent();
    };
    if (FApp::CanEverRender()) Lamplight.Build(Root);
    FPanelMesh Ground;
    auto Strip = [&](EPaint Shade,FVector A,FVector B,double Width,double Z)
    {
        A.Z = B.Z = Z;
        FVector N = ((B-A)^FVector::UpVector).GetSafeNormal()*(Width*0.5);
        Ground.Quad(Shade,A-N,B-N,B+N,A+N,FVector::UpVector);
    };
    auto Rect = [&](EPaint Shade,double X,double Y,double Length,double Width,double Z)
    {
        Strip(Shade,{X-Length/2,Y,0},{X+Length/2,Y,0},Width,Z);
    };
    // Ground with a history: what it is, and how far along the road it lies in metres (below zero for a piece with ends).
    auto Lay = [&](EPaint Shade,EWear Kind,FVector A,FVector B,double Width,double Z,double Start=-1,double Extra=0,FPanelMesh::FOn On={})
    {
        A.Z = B.Z = Z;
        Ground.Lay(Shade,A,B,Width,Kind,Start,Extra,On);
    };
    // A marking on the runway, in the runway's own measures.
    auto Mark = [&](double X,double Y,double Length,double Width)
    {
        Lay(White,LandingStrip,{X-Length/2,Y,0},{X+Length/2,Y,0},Width,3,(X-Length/2-150000)/100,0,{Runway-Y,6000,1700});
    };
    // A carriageway on its verges.
    auto Lane = [&](FVector A,FVector B,double Width,double Verge_,double Z,double Start)
    {
        const FVector T = (B-A).GetSafeNormal()*30;
        Lay(Verge,Road,A-T,B+T,Verge_,Z-.7,FMath::Max(0.,Start-.3));
        Lay(Asphalt,Road,A-T,B+T,Width,Z,FMath::Max(0.,Start-.3));
    };
    for (int I=-20; I<20; ++I)
        for (int J=-20; J<20; ++J)
            Rect(Grass,I*100000.+50000,J*100000.+50000,100000,100000,-3);
    // Trees are one metre tall meshes carrying their own materials (Tools/Art/trees.py).
    auto Species = [&](const TCHAR* Path)
    {
        auto* Group = NewObject<UInstancedStaticMeshComponent>(Region);
        Group->SetupAttachment(Root);
        Group->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,Path));
        Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Batches.Add(Group);
        return Group;
    };
    auto* Pine = Species(TEXT("/Game/Environment/SM_Pine.SM_Pine"));
    auto* Spruce = Species(TEXT("/Game/Environment/SM_Spruce.SM_Spruce"));
    auto* Birch = Species(TEXT("/Game/Environment/SM_Birch.SM_Birch"));
    TreeShape = Spruce->GetStaticMesh();
    auto* Hull = Batch({0.76f,0.74f,0.63f});
    auto* Wood = Batch({0.11f,0.065f,0.032f});
    auto* Slate = Batch({0.033f,0.052f,0.069f});
    auto* Facade = Batch({0.78f,0.74f,0.61f});
    auto* Brick = Batch({0.37f,0.103f,0.052f});
    auto* Windows = Batch({0.031f,0.104f,0.159f});
    auto* Metal = Batch({0.39f,0.43f,0.46f});
    auto* Sign = Batch({0.005f,0.064f,0.235f});
    for (auto* Foliage : {Pine,Spruce,Birch})
    {
        Foliage->SetCullDistances(600000,700000);
        // They stand still where the swaying is too small to see.
        Foliage->SetWorldPositionOffsetDisableDistance(16000);
    }
    for (auto* Detail : {Wood,Hull}) Detail->SetCullDistances(110000,150000);
    Windows->SetCullDistances(400000,500000);
    // Brickwork and window glass have their own materials.
    auto Dress = [](UInstancedStaticMeshComponent* Group,const TCHAR* Path,FLinearColor Shade)
    {
        if (auto* Base = LoadObject<UMaterialInterface>(nullptr,Path))
            Group->CreateDynamicMaterialInstance(0,Base)->SetVectorParameterValue(TEXT("Color"),Shade);
    };
    Dress(Brick,TEXT("/Game/Environment/M_Brick.M_Brick"),{0.37f,0.103f,0.052f});
    Dress(Windows,TEXT("/Game/Environment/M_Glazing.M_Glazing"),{0.09f,0.16f,0.22f});
    // Halls behind glass, lit from end to end.
    auto* Glass = Batch({0.031f,0.104f,0.159f});
    Dress(Glass,TEXT("/Game/Environment/M_Glazing.M_Glazing"),{0.09f,0.16f,0.22f});
    if (auto* Look = Cast<UMaterialInstanceDynamic>(Glass->GetMaterial(0))) Look->SetScalarParameterValue(TEXT("Hall"),1);
    Glass->SetCastShadow(false);
    Glass->bAffectDistanceFieldLighting = false;
    auto* Wall = Batch({0.51f,0.57f,0.61f},nullptr,true);
    auto* Rail = Batch({0.32f,0.35f,0.37f},nullptr,true);
    FRandomStream Random(202606);
    auto Tree = [&](FVector P,bool Deciduous)
    {
        double H = Random.FRandRange(780,1740);
        auto* Kind = Deciduous ? Birch : Random.FRand()>0.5 ? Pine : Spruce;
        if (Track.Occupies(P)) return;
        Part(Kind,P,{H,H,H},FMath::Fmod(H*97.,360.));
    };
    auto* Frame = Batch({0.8f,0.8f,0.76f});
    auto* Ochre = Batch({0.56f,0.41f,0.19f});
    auto* Stone = Batch({0.42f,0.45f,0.46f});
    Frame->SetCullDistances(180000,220000);
    // Window trim is too small for its shadows to show.
    Frame->SetCastShadow(false);
    Windows->SetCastShadow(false);
    // Nor do they block the sky: their distance fields are too coarse and smudge the walls around them.
    for (auto* Detail : {Frame,Windows,Metal,Rail,Sign,Slate,Wood}) Detail->bAffectDistanceFieldLighting = false;
    // Modelled parts (Tools/Art/buildings.py and props.py), one batch for each mesh and wall finish.
    struct FFinish { const TCHAR* Look; FLinearColor Shade; };
    static const FFinish Finishes[] = {{TEXT("M_Brick"),{.37f,.103f,.052f}},{TEXT("M_Paint"),{.56f,.41f,.19f}},{TEXT("M_Paint"),{.42f,.45f,.46f}},{TEXT("M_Paint"),{.72f,.68f,.56f}}};
    TArray<UMaterialInterface*> Coats;
    for (const FFinish& Finish : Finishes)
    {
        auto* Base = LoadObject<UMaterialInterface>(nullptr,*FString::Printf(TEXT("/Game/Environment/%s.%s"),Finish.Look,Finish.Look));
        auto* Coat = UMaterialInstanceDynamic::Create(Base ? Base : Surface.Get(),Region);
        Coat->SetVectorParameterValue(TEXT("Color"),Finish.Shade);
        Coats.Add(Coat);
    }
    TMap<FString,UInstancedStaticMeshComponent*> Kits;
    auto Place = [&](const TCHAR* Name,FVector P,double Yaw=0.,int32 Coat=0,FVector Size=FVector::OneVector)
    {
        auto& Group = Kits.FindOrAdd(FString::Printf(TEXT("%s%d"),Name,Coat));
        if (!Group)
        {
            Group = NewObject<UInstancedStaticMeshComponent>(Region);
            Group->SetupAttachment(Root);
            auto* Mesh = LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/Environment/Props/SM_%s.SM_%s"),Name,Name));
            ensureMsgf(Mesh,TEXT("No mesh for %s"),Name);
            Group->SetStaticMesh(Mesh);
            Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Group->bAffectDistanceFieldLighting = false;
            if (Mesh) if (const int32 Skin = Mesh->GetMaterialIndex(TEXT("Skin")); Skin>=0) Group->SetMaterial(Skin,Coats[Coat]);
            Batches.Add(Group);
        }
        Group->AddInstance(FTransform(FRotator(0,Yaw,0),P,Size));
    };
    // An apartment block: a core dressed storey by storey in wall bays, with balconies, an entrance and a pitched or flat roof.
    auto Block = [&](FVector P,double H,bool RedBrick)
    {
        // Facade colour follows the position, so the layout stream stays as it was.
        const int Tint = FMath::Abs(FMath::RoundToInt((P.X*7+P.Y*3)/4800.))%3;
        const int Coat = RedBrick ? 0 : Tint==0 ? 3 : Tint==1 ? 1 : 2;
        auto* Skin = RedBrick ? Brick : Tint==0 ? Facade : Tint==1 ? Ochre : Stone;
        Part(Skin,P+FVector(0,0,H/2),{2600-44,1880-44,H});
        // The plinth leaves the front door free.
        Part(Slate,P+FVector(0,20,30),{2616,1856,60});
        Part(Slate,P+FVector(-819,-940,30),{978,16,60});
        Part(Slate,P+FVector(602,-940,30),{1412,16,60});
        for (int Level=0; 30+Level*320+270<H; ++Level)
        {
            const double Z = 30+Level*320;
            for (int I=0; I<6; ++I)
            {
                const double X = (I-2.5)*1300/3;
                Place(I%3!=1 ? TEXT("Bay") : Level ? TEXT("BayBalcony") : TEXT("BayWide"),P+FVector(X,940,Z),0,Coat);
                Place(!Level && I==2 ? TEXT("BayEntrance") : I%3==1 ? TEXT("BayWide") : TEXT("Bay"),P+FVector(X,-940,Z),180,Coat);
            }
            for (int I=-1; I<=1; ++I)
                for (double S : {-1.,1.}) Place(TEXT("BayEnd"),P+FVector(S*1300,I*1832/3.,Z),S*-90,Coat);
            for (double S : {-1.,1.}) Place(TEXT("Downpipe"),P+FVector(S*1285,-940,Z),180);
        }
        Place(H<1400 ? TEXT("RoofGable") : TEXT("RoofFlat"),P+FVector(0,0,H+(H<1400 ? 20 : 0)),0,Coat);
    };

    // The common collision slab keeps Chaos wheels clear of seams on the bends.
    TArray<FVector> Path;
    for (double Y=RoadStart; Y<=Bend; Y+=1000) Path.Add({RoadX(Y),Y,0});
    for (int I=1; I<=30; ++I)
    {
        double A = I*UE_DOUBLE_PI/60;
        Path.Add({West+10000*(1-FMath::Cos(A)),Bend+10000*FMath::Sin(A),0});
    }
    for (int I=-23; I<=0; ++I) Path.Add({I*1000.,Parking,0});
    Traffic = World->SpawnActor<AHelsinkiTraffic>();
    Traffic->Configure(Path,Surface);
    auto Board = [&](FVector P,double Yaw,const FString& Label)
    {
        FVector Front = FRotator(0,Yaw,0).Vector();
        Part(Metal,P+FVector(0,0,180),{18,18,360});
        Part(Sign,P+FVector(0,0,375),{18,590,154},Yaw);
        Text(P+FVector(0,0,375)+Front*11,Yaw,55,Label);
    };
    double Metres = 1;
    for (int I=1; I<Path.Num(); ++I)
    {
        const FVector A = Path[I-1], B = Path[I], T=(B-A).GetSafeNormal(), N=T^FVector::UpVector;
        const double Yaw = T.Rotation().Yaw;
        Lane(A,B,1260,1560,1.3,Metres);
        Lay(White,Road,A,A+(B-A)*0.43,14,2,Metres,0,{0,1260});
        Metres += (B-A).Size()/100;
        for (double S : {-1.,1.})
        {
            // The circuit's access road opens the east side.
            const bool Turning = S>0 && Track.Ready() && I>=565 && I<=569;
            if (!Turning) Lay(White,Road,A+S*N*528-T*22,B+S*N*528+T*22,16,2,Metres,0,{S*528,1260});
            if (I<Path.Num()-6 && !Turning)
            {
                Part(Rail,(A+B)/2+S*N*762+FVector(0,0,48),{(B-A).Size()+110,18,94},Yaw);
                Part(Hull,A+S*N*762+FVector(0,0,77),{18,24,80});
            }
            if (I<576)
            {
                for (int K=0; K<6; ++K)
                    if (I<155 || S<0 || I<310 || I>410)
                        Tree(A+S*N*Random.FRandRange(1380,10600)+T*Random.FRandRange(-490,490),K%4==0);
                if (I<150 && I%5==1) Block(A+N*S*Random.FRandRange(3700,6200),Random.RandRange(3,8)*320,I%3==0);
                if (I%5==0)
                {
                    FVector Pole = A+S*N*860;
                    Part(Metal,Pole+FVector(0,0,425),{16,16,850});
                    Part(Slate,Pole-S*N*87+FVector(0,0,850),{42,200,24},Yaw);
                    StreetLamp(Pole-S*N*160+FVector(0,0,836),-S*N,false);
                }
            }
        }
        if (I==4 || I==110 || I==280 || I==445 || I==560)
        {
            Board(A-N*1110,Yaw+180,I==280 ? TEXT("VANTAA / VANDA") : I==560 ? TEXT("HEL   >   HANGAR 01") : TEXT("HEL   LENTOASEMA"));
            Board(A+N*1110,Yaw,TEXT("HELSINKI / HELSINGFORS"));
        }
    }
    if (Track.Ready())
    {
        Board({-32400,594600,0},-90,TEXT("AHVENISTO   >"));
        Board({-32400,602400,0},90,TEXT("<   AHVENISTO"));
    }
    // A timber home on the relocated garage lot, harbour blocks and a white
    // cathedral skyline. (The old waterfront skyline remains as the Helsinki backdrop.)
    for (double Z : {170.,445.}) for (double Y : {-1350.,-470.})
        Part(Windows,{HomeX-1243,HomeY+Y,Z},{22,390,166});
    // The relocated home lot near the airport keeps the timber house and garden.
    Part(Wall,{HomeX-1930,HomeY-920,305},{1360,1720,610});
    Part(Brick,{HomeX-1930,HomeY-920,640},{1540,1870,90});
    for (int I=0; I<12; ++I) Tree({HomeX-2520.+I*420,HomeY-2310,0},I%2==0);
    for (int I=0; I<6; ++I)
    {
        Tree({HomeX-2300,HomeY+1500+I*960,0},I%2==0);
        Tree({HomeX+1750,HomeY+1550+I*960,0},I%2==1);
    }
    for (int I=0; I<11; ++I)
    {
        Tree({HomeX-43900,HomeY+9800+I*1950,0},I%3==0);
        Tree({HomeX+43900,HomeY+9800+I*1950,0},I%3==1);
    }
    Board({HomeX-1270,HomeY+29100,0},-90,TEXT("HEL   LENTOASEMA"));
    for (int I=0; I<300; ++I)
        Block({(I%20-10)*4800.,-9100.-(I/20)*4200,0},Random.RandRange(3,9)*320,I%4==0);
    // Streets with pavements between the rows, cross streets every fifth block, and yard birches.
    for (int Row=0; Row<=15; ++Row)
    {
        const double Y=-7000.-Row*4200;
        Rect(Concrete,-2400,Y,96000,1060,.6);
        Lay(Asphalt,Street,{-50400,Y,0},{45600,Y,0},700,1.1,Row*1000.);
        for (int I=0; I<80; ++I) Lay(White,Street,{-50050.+I*1200,Y,0},{-49550.+I*1200,Y,0},12,1.8,Row*1000.+3.5+I*12,0,{0,700});
    }
    for (int Column=0; Column<=4; ++Column)
        Lay(Asphalt,Street,{-50400.+Column*24000,-70000,0},{-50400.+Column*24000,-7000,0},700,1.2,Column*1300.+500);
    FRandomStream Yard(907);
    for (int I=0; I<900; ++I)
    {
        const double X=(Yard.RandRange(0,19)-10)*4800.+2400+Yard.FRandRange(-550,550);
        const double Y=-9100.-Yard.RandRange(0,14)*4200+Yard.FRandRange(-1100,1100);
        const double H=Yard.FRandRange(600,1100);
        auto* Kind = Yard.FRand()<.7f ? Birch : Pine;
        const double Turn = Yard.FRandRange(0,360);
        // The cross streets run through some of the yards.
        bool OnStreet = false;
        for (int Column=0; Column<=4; ++Column) OnStreet |= FMath::Abs(X-(-50400.+Column*24000))<620;
        if (!OnStreet) Part(Kind,{X,Y,0},{H,H,H},Turn);
    }
    Lay(Water,Road,{-495000,-169000,0},{495000,-169000,0},190000,1);
    for (int I=-8; I<8; ++I) Rect(Concrete,I*9800.,-79400,1350,13600,3);
    const FVector Church(56000,-58400,0);
    // Modelled in Tools/Art/cathedral.py after the real one; its steps face the city.
    FVehicleArt Minster;
    if (FApp::CanEverRender() && ensure(Minster.Read(TEXT("Cathedral")))) Minster.Mount(TEXT("Body"),Root,Church);
    const FBox Masses[] = {FBox(FVector(-2700,-1250,0),FVector(2700,1250,2300)),FBox(FVector(-1250,-2700,0),FVector(1250,2700,2300)),
        FBox(FVector(-1500,-1500,0),FVector(1500,1500,3000)),FBox(FVector(-3260,-3260,0),FVector(3260,3260,420))};
    for (const FBox& Mass : Masses)
    {
        auto* Stone_ = NewObject<UBoxComponent>(Region);
        Stone_->SetupAttachment(Root);
        Stone_->SetRelativeLocation(Church+Mass.GetCenter());
        Stone_->InitBoxExtent(Mass.GetExtent());
        Stone_->SetCollisionProfileName(TEXT("BlockAll"));
        Stone_->RegisterComponent();
    }

    // Lakes, islands and patchwork farmland visible from the traffic pattern.
    for (int I=0; I<1400; ++I)
    {
        const double X=Random.FRandRange(-910000,910000), Y=Random.FRandRange(5000,970000);
        if (FMath::Abs(X)<80000 || (Y>550000 && Y<710000 && X>-90000 && X<390000)) continue;
        // Keep the relocated home/course and its airport connector clear of random fields.
        if (X>HomeX-47000 && X<HomeX+47000 && Y>HomeY-5000 && Y<HomeY+39000) continue;
        if (X>HomeX-2000 && X<-15000 && Y>HomeY+31000 && Y<HomeY+38500) continue;
        {
            // The compiler may evaluate arguments in any order; the layout stream must not depend on it.
            const double Deep = Random.FRandRange(6500,28500), Long = Random.FRandRange(8500,43000);
            Lay(I%4 ? Field : Meadow,Road,{X-Long/2,Y,0},{X+Long/2,Y,0},Deep,(I%4 ? -1.5 : -0.5)+I*.0004,-1,I);
        }
        if (I%7==0 && !Lake.NearRoad({X,Y,0},9500))
        {
            const double Tall = Random.RandRange(3,10)*320;
            bool Afloat = false;
            for (const FVector2D& Middle : {FVector2D(44500,398000),FVector2D(-295000,245000),FVector2D(372000,330000),FVector2D(-520000,515000),FVector2D(512000,753000)})
                Afloat |= FMath::Square((X-Middle.X)/52000)+FMath::Square((Y-Middle.Y)/76000)<1;
            if (!Afloat) Block({X,Y,0},Tall,I%3==0);
        }
    }
    for (const FVector Center : {FVector(44500,398000,1),FVector(-295000,245000,1),
        FVector(372000,330000,1),FVector(-520000,515000,1),FVector(512000,753000,1)})
    {
        auto Shore = [&](int I)
        {
            double A=I*UE_DOUBLE_PI/48, R=1+0.12*FMath::Cos(5*A)+0.05*FMath::Sin(11*A);
            return Center+FVector(42000*R*FMath::Cos(A),61500*R*FMath::Sin(A),0);
        };
        // The lake by the road has a cove at the jetty; where the two meet there is no shore.
        const bool Cove = FMath::Abs(Center.Y-FLakeRoad::Y)<1 && FMath::Abs(Center.X-FLakeRoad::X)<1;
        const FVector2D Mouth(FLakeRoad::JunctionX-14500,FLakeRoad::Y), Wide(8700,5200);
        auto Open = [&](FVector2D P)
        {
            const FVector2D D = P-FVector2D(Center);
            const double Far = D.Size(), A = FMath::Atan2(D.Y/61500,D.X/42000);
            const double R = 1+0.12*FMath::Cos(5*A)+0.05*FMath::Sin(11*A);
            const double Edge = FVector2D(42000*R*FMath::Cos(A),61500*R*FMath::Sin(A)).Size();
            double Metres_ = (Edge-Far)/100;
            if (Cove) Metres_ = FMath::Max(Metres_,(1-((P-Mouth)/Wide).Size())*Wide.Y/100);
            return Metres_;
        };
        Ground.Pool(Water,Center,[&](double A) { return FVector2D(Shore(FMath::RoundToInt(A*48/UE_DOUBLE_PI))); },Open,96,14);
        if (Cove) Ground.Pool(Water,FVector(Mouth,1.2),[&](double A) { return Mouth+Wide*FVector2D(FMath::Cos(A),FMath::Sin(A)); },Open,64,14);
        for (int I=0; I<96; ++I)
        {
            if (Center.X!=FLakeRoad::X || FMath::Abs(Shore(I).Y-FLakeRoad::Y)>4800) Tree(Shore(I),I%3==0);
        }
    }

    Lay(Verge,LandingStrip,{-20600,Runway,0},{320600,Runway,0},7100,1.0);
    Lay(Asphalt,LandingStrip,{-20000,Runway,0},{320000,Runway,0},6000,1.4);
    Rect(Concrete,0,Stand,19400,10300,1.2);
    Rect(Concrete,63000,Runway-30000,179000,7000,1.2);
    for (double S : {-1.,1.})
    {
        Mark(150000,Runway+S*2820,340000,40);
        for (double End : {-1.,1.})
        {
            for (int I=0; I<8; ++I)
                Mark(150000+End*167500,Runway+S*(300+I*300),3400,145);
            Mark(150000+End*140000,Runway+S*1300,5000,600);
        }
    }
    for (int I=-2; I<=52; ++I) Mark(I*6000.,Runway,3000,70);
    RunwayDetail(Region,Root,Ground);
    for (bool Return : {false,true})
    {
        auto Route = Circuit::TaxiPath(Return);
        double Rolled = 1;
        for (size_t I=1; I<Route.size(); ++I)
        {
            FVector A=Taxi(Route[I-1].x,Route[I-1].y), B=Taxi(Route[I].x,Route[I].y);
            FVector T=(B-A).GetSafeNormal();
            if (FMath::Abs(A.Y-Runway)<1 && FMath::Abs(B.Y-Runway)<1) continue;
            // Aprons have no verge.
            const FVector Mid = (A+B)/2;
            const bool Apron = (FMath::Abs(Mid.X)<11500 && FMath::Abs(Mid.Y-Stand)<7000) || (FMath::Abs(Mid.X-63000)<90500 && FMath::Abs(Mid.Y-Runway+30000)<3600);
            if (!Apron) Lay(Verge,Taxiway,A-T*90,B+T*90,4100,1.05,Rolled);
            Lay(Asphalt,Apron ? Unworn : Taxiway,A-T*90,B+T*90,3300,1.35,Rolled);
            Lay(Yellow,Taxiway,A-T*5,B+T*5,25,3.3,Rolled,0,{0,3300});
            Rolled += (B-A).Size()/100;
        }
    }
    // Drive-through hangar with open aircraft ends and a sliding personnel door.
    Part(Wall,{0,Stand+2500,950},{6200,40,1900});
    Part(Wall,{-980,Stand-2500,950},{4240,40,1900});
    Part(Wall,{2280,Stand-2500,950},{1640,40,1900});
    Part(Wall,{1300,Stand-2500,1070},{320,40,1660});
    Part(Wall,{0,Stand,1940},{6500,5300,80});
    for (double S : {-1.,1.})
    {
        Part(Sign,{0,Stand+S*2530,1510},{6250,36,430});
        Part(Glass,{0,Stand+S*2530,1030},{6210,36,405});
        for (int I=-5; I<=5; ++I)
            Part(Metal,{I*600.,Stand+S*2560,1030},{35,32,425});
    }
    Text({0,Stand-2555,1510},-90,288,TEXT("HEL   /   HANGAR  01"));
    auto* Door = World->SpawnActor<AStaticMeshActor>(FVector(1300,Stand-2500,120),FRotator::ZeroRotator);
    auto* Panel = Door->GetStaticMeshComponent();
    Panel->SetMobility(EComponentMobility::Movable);
    Panel->SetStaticMesh(Cube);
    Panel->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Panel->CreateDynamicMaterialInstance(0,Surface)->SetVectorParameterValue(TEXT("Color"),Palette[DarkBlue]);
    Door->SetActorScale3D({3.2,0.12,2.4});
    auto* Switch = World->SpawnActor<AUseTarget>(FVector(1080,Stand-2500,160),FRotator::ZeroRotator);
    Switch->SetActorScale3D({0.64,0.86,0.64});
    Switch->ConfigureHangar(Door);
    CastChecked<UStaticMeshComponent>(Switch->GetRootComponent())->CreateDynamicMaterialInstance(0,Surface)
        ->SetVectorParameterValue(TEXT("Color"),FLinearColor(0,0.38f,1));
    Part(Sign,{1080,Stand-2527,242},{192,12,56});
    Text({1080,Stand-2536,242},-90,31,TEXT("E   /   ENTRY"));
    for (int I=-6; I<=6; ++I)
        Lay(White,Road,{1300.+I*320,Parking-1117.5,0},{1300.+I*320,Parking-532.5,0},14,3,-1,0,{0,100000});
    Rect(White,1300,Parking-1120,3850,16,3);
    for (int I=0; I<10; ++I) Lay(White,Road,{1110,Parking-490+I*102,0},{1490,Parking-490+I*102,0},43,3,-1,0,{0,100000});
    for (int I=-5; I<=5; ++I)
        Lay(White,Road,{Crosswalk-190,Parking+I*103.,0},{Crosswalk+190,Parking+I*103.,0},45,3.2,-1,0,{0,100000});
    Rect(Concrete,Crosswalk,Parking,430,3100,.7);
    Rect(Concrete,300,Parking+990,5400,520,1.8);
    Board({-1570,Parking-850,0},180,TEXT("P    HANGAR  01"));
    BuildLamplight([&](FVector At,FVector Size) { Part(Metal,At,Size); });
    if (FApp::CanEverRender()) Lamplight.Finish();
    // Terminal concourse, air bridges and glazed tower.
    Part(Facade,{77700,Stand-2700,930},{92000,4900,1860});
    Part(Glass,{77700,Stand-215,1030},{92100,135,1180});
    for (double X=31900; X<=123500; X+=400) Part(Metal,{X,Stand-143,1030},{14,14,1180});
    for (double Z : {445.,830.,1230.,1615.}) Part(Metal,{77700,Stand-143,Z},{92100,18,26});
    Part(Slate,{77700,Stand-2700,1910},{93300,5750,165});
    Part(Sign,{77700,Stand-58,1210},{18200,200,1120});
    Text({77700,Stand+53,1210},90,820,TEXT("HELSINKI   /   HEL"));
    for (int I=0; I<12; ++I)
    {
        Part(Metal,{38000.+I*7200,Stand+1600,545},{720,3800,420});
        Part(Glass,{38000.+I*7200,Stand+3500,545},{930,950,520});
    }
    Part(Facade,{21500,Stand,2400},{980,980,4800});
    Part(Glass,{21500,Stand,4900},{2250,2250,850},45);
    Part(Slate,{21500,Stand,5380},{2460,2460,140},45);
    Part(Metal,{21500,Stand,5900},{45,45,1040});
    for (int I=0; I<2600; ++I)
    {
        const double X=Random.FRandRange(-140000,385000);
        const double Y=Runway+(I%2 ? Random.FRandRange(10900,56000) : -Random.FRandRange(40000,69000));
        if (Y<Runway && X<14000 && X>-60000) continue;
        if (X>HomeX-47000 && X<HomeX+47000 && Y>HomeY-5000 && Y<HomeY+39000) continue;
        if (X>HomeX-2000 && X<-15000 && Y>HomeY+31000 && Y<HomeY+38500) continue;
        if (!Lake.NearRoad({X,Y,0},1200)) Tree({X,Y,0},I%6==0);
    }

    // Southern Finland is mostly forest: stands of spruce, pine and birch between the fields.
    // A separate stream leaves the rest of the layout where it was.
    FRandomStream Woods(737800);
    // Settings > Graphics > Foliage thins the forests from the next start.
    const int Foliage = FMath::Clamp(UGameUserSettings::GetGameUserSettings()->GetFoliageQuality(),0,3);
    const double Density = Foliage==0 ? .12 : Foliage==1 ? .3 : Foliage==2 ? .6 : 1.;
    const FVector Lakes[] = {{44500,398000,0},{-295000,245000,0},{372000,330000,0},{-520000,515000,0},{512000,753000,0}};
    for (int Stand_=0; Stand_<1700; ++Stand_)
    {
        const FVector Centre(Woods.FRandRange(-900000,900000),Woods.FRandRange(8000,965000),0);
        const double Across = Woods.FRandRange(7000,25000);
        // Clear of the road corridor, the airport, the home course and every lake.
        if (FMath::Abs(Centre.X)<80000+Across) continue;
        if (Centre.X>-220000 && Centre.X<460000 && FMath::Abs(Centre.Y-Runway)<90000+Across) continue;
        if (FMath::Abs(Centre.X-HomeX)<65000 && Centre.Y>HomeY-30000 && Centre.Y<HomeY+60000) continue;
        bool Wet = Lake.NearRoad(Centre,Across+2500);
        for (const FVector& Water_ : Lakes)
            Wet |= FMath::Square((Centre.X-Water_.X)/(52000+Across))+FMath::Square((Centre.Y-Water_.Y)/(76000+Across))<1;
        if (Wet) continue;
        Map.AddForest(FVector2D(Centre),FVector2D(Across,Across*.7));
        Ground.Oval(VehicleMesh::Wood,{Centre.X,Centre.Y,.1+Stand_*.0002},FVector2D(Across+900,Across*.7+900),Stand_);
        const int Count = FMath::RoundToInt(FMath::Square(Across/1000.)*.9*Density);
        const int Main = Woods.RandRange(0,2);
        for (int I=0; I<Count; ++I)
        {
            const double Angle = Woods.FRandRange(0,2*UE_DOUBLE_PI), Far = Across*FMath::Sqrt(Woods.FRand());
            const double H = Woods.FRandRange(900,1900);
            auto* Kinds = Woods.FRand()<.6f ? (Main==0 ? Pine : Main==1 ? Spruce : Birch) : Spruce;
            Part(Kinds,Centre+FVector(Far*FMath::Cos(Angle),Far*FMath::Sin(Angle)*.7,0),{H,H,H},Woods.FRandRange(0,360));
        }
    }

    // Short access road (about 1 km from the garage) joining the relocated
    // handling course to the airport parking approach and Hangar 01.
    const FVector Connector[] = {
        {HomeX-420,HomeY+31900,0},{HomeX-420,HomeY+33150,0},{HomeX-1600,HomeY+34350,0},
        {HomeX+2500,HomeY+34550,0},{HomeX+20000,HomeY+34550,0},{HomeX+44000,HomeY+34550,0},
        {HomeX+56000,HomeY+34300,0},{HomeX+60500,HomeY+33600,0},{HomeX+64000,HomeY+32650,0},
        {HomeX+67500,HomeY+31300,0},{HomeX+70000,HomeY+30500,0},{HomeX+72500,HomeY+30000,0},
        {HomeX+75000,HomeY+30000,0}
    };
    for (int I=1; I<UE_ARRAY_COUNT(Connector); ++I)
    {
        const FVector A=Connector[I-1], B=Connector[I], T=(B-A).GetSafeNormal(), N=T^FVector::UpVector;
        const double Yaw=T.Rotation().Yaw;
        Lane(A,B,1260,1560,1.3,Metres);
        Lay(White,Road,A,A+(B-A)*0.43,14,2,Metres,0,{0,1260});
        Metres += (B-A).Size()/100;
        for (double S : {-1.,1.})
        {
            Lay(White,Road,A+S*N*528-T*22,B+S*N*528+T*22,16,2,Metres,0,{S*528,1260});
            if (I>=3 && I<=9)
            {
                const double Mid=0.5;
                Part(Rail,(A+B)*Mid+S*N*762+FVector(0,0,48),{(B-A).Size()+110,18,94},Yaw);
                Part(Hull,(A+B)*Mid+S*N*762+FVector(0,0,77),{18,24,80});
                if (I%2==1)
                {
                    FVector Pole=A+S*N*860+T*Random.FRandRange(0.,(B-A).Size());
                    Part(Metal,Pole+FVector(0,0,425),{16,16,850});
                    Part(Slate,Pole-S*N*87+FVector(0,0,850),{42,200,24},Yaw);
                    StreetLamp(Pole-S*N*160+FVector(0,0,836),-S*N,false);
                }
            }
        }
    }
    Board({HomeX+14000,HomeY+36150,0},180,TEXT("HEL   LENTOASEMA"));
    Board({HomeX+50500,HomeY+36200,0},180,TEXT("P   HANGAR 01"));
    Board({HomeX-3600,HomeY+30000,0},-90,TEXT("AIRPORT   >"));
    // West branch from the airport connector, then a complete two-way lakeside loop.
    const auto& PathWest = Lake.Path;
    const FVector Bay = PathWest[Lake.Junction];
    for (int I=1; I<PathWest.Num(); ++I)
    {
        const FVector A=PathWest[I-1], B=PathWest[I], T=(B-A).GetSafeNormal(), N=T^FVector::UpVector;
        Lane(A,B,1030,1300,1.35,Metres);
        Metres += (B-A).Size()/100;
        if (I<=2 || FVector::Dist2D(A,Bay)<1600) continue;
        Lay(White,Road,A,A+(B-A)*.4,11,2.4,Metres,0,{0,1030});
        for (double S : {-1.,1.})
        {
            Lay(White,Road,A+S*N*468-T*12,B+S*N*468+T*12,12,2.45,Metres,0,{S*468,1030});
            if (I%4==0 && I>7 && FVector::Dist2D(A,Bay)>9000)
                Tree(A+S*N*Random.FRandRange(1200,4800),I%12==0);
        }
    }
    Board({HomeX-2130,HomeY+35700,0},-90,TEXT("<   JARVI    /    LAKE"));
    Board({HomeX-5900,HomeY+33250,0},0,TEXT("LAKE    /    4 km"));
    Board({HomeX-6300,HomeY+35600,0},180,TEXT("HOME   >    /    HEL"));
    Board(Bay+FVector(5800,1020,0),0,TEXT("LAKE LOOP    /    P"));
    Board(Bay+FVector(-1150,4000,0),90,TEXT("HEL   <    /    HOME"));
    Board(Bay+FVector(1130,-4200,0),-90,TEXT("HEL   >    /    HOME"));

    // A summer cove, parking apron, timber jetty and red lakeside huts.
    // Keep the lane and parking on the same collision slab as the rest of the route.
    Rect(Concrete,Bay.X-2800,Bay.Y,5200,7400,1.15);
    Rect(Asphalt,Bay.X-2780,Bay.Y,4900,7100,1.45);
    for (int S : {-1,1})
        for (int I=0; I<=6; ++I)
            Rect(White,Bay.X-3870,Bay.Y+S*(950+I*335),610,13,2.7);
    auto* Deck = Batch({.25f,.103f,.042f},nullptr,true);
    Part(Deck,Bay+FVector(-8200,0,1),{5000,480,22});
    for (int I=0; I<126; ++I)
        Part(Wood,Bay+FVector(-5710.-I*37.,0,13),{34,478,3});
    for (int S : {-1,1})
    {
        Part(Wood,Bay+FVector(-8420,S*210.,81),{3750,12,10});
        Part(Wood,Bay+FVector(-8420,S*210.,47),{3750,9,7});
        for (int I=0; I<10; ++I)
        {
            Tree(Bay+FVector(-6050+I*405.,S*(6400.+Random.FRandRange(0,800)),0),true);
            Tree(Bay+FVector(-6060.,S*(1200+I*342.),0),I%3!=0);
        }
        // Slatted benches with a clear path between the parking bays and jetty.
        for (int I=0; I<4; ++I)
            Part(Wood,Bay+FVector(-5400+I*15.,S*660.,49),{13,218,8});
        for (int I=0; I<3; ++I)
            Part(Wood,Bay+FVector(-5340,S*660.,69+I*15.),{8,218,12});
        for (int Side : {-1,1})
            Part(Metal,Bay+FVector(-5376,S*660.+Side*76.,23),{53,10,46});
    }
    Part(Deck,Bay+FVector(-10600,0,1),{460,1800,22});
    for (int I=0; I<10; ++I)
        for (int S : {-1,1})
            Part(Hull,Bay+FVector(-6600.-I*410,S*212.,36),{20,20,76});
    for (int S : {-1,1})
    {
        const FVector Hut = Bay+FVector(-4920,S*5110.,0);
        Part(Wall,Hut+FVector(0,0,170),{1140,840,340});
        Part(Brick,Hut+FVector(0,0,180),{1160,860,340});
        Part(Slate,Hut+FVector(-240,180,510),{95,90,360});
        for (int Side : {-1,1})
        {
            Slate->AddInstance(FTransform(FRotator(0,0,Side*23.),Hut+FVector(0,Side*238.,437),{13.6,5.7,.42}));
            const FVector Eave = Hut+FVector(Side*579.,0,350);
            Ground.Quad(Red,Eave-FVector(0,433,0),Eave+FVector(0,433,0),
                Eave+FVector(0,0,190),Eave+FVector(0,0,190),FVector(Side,0,0));
            Part(Hull,Hut+FVector(Side*559.,-S*438.,171),{34,23,342});
            Part(Windows,Hut+FVector(Side*324.,-S*438.,195),{252,20,135});
        }
        Part(Wood,Hut+FVector(0,-S*440.,118),{137,20,235});
        Text(Hut+FVector(0,-S*454.,302),-S*90,46,S>0 ? TEXT("SAUNA") : TEXT("KAHVILA"));
    }
    for (int I=0; I<9; ++I)
    {
        const FVector Sail = Bay+(I==0 ? FVector(-14200,-2160,0) :
            FVector(Random.FRandRange(-64700,-21900),Random.FRandRange(-20900,20900),0));
        const double Heading = I==0 ? 80 : I*40;
        Part(Wood,Sail+FVector(0,0,51),{670,208,102},Heading);
        Part(Hull,Sail+FVector(0,0,100),{670,213,24},Heading);
        Part(Windows,Sail+FVector(0,0,143),{195,159,68},Heading);
        Part(Metal,Sail+FVector(0,0,540),{14,14,1040});
        const FVector Bottom=Sail+FVector(0,0,158), Top=Bottom+FVector(0,0,866);
        const FVector End=Bottom+FRotator(0,Heading,0).Vector()*315;
        for (int S : {-1,1})
            Ground.Quad(I%3 ? White : Red,Bottom,End,Top,Top,((End-Bottom)^FVector::UpVector)*S);
    }
    // Build the instance buffers once, including collision for the rails and walls.
    for (auto* Group : Batches) Group->RegisterComponent();
    for (auto* Group : {Wall,Facade,Brick,Ochre,Stone}) Map.AddBuildings(*Group);
    Map.AddBuilding({0,Stand},{6500,5300});
    Map.AddBuilding({56000,-58400},{5400,2500});
    Map.AddBuilding({56000,-58400},{2500,5400});
    Map.AddRoad(Path,1260);
    Map.AddRoad(Lake.Path,1030);
    Map.AddRoad(TArray<FVector>(Connector,UE_ARRAY_COUNT(Connector)),1260);
    auto* Terrain = Ground.Attach(Root,FVector::ZeroVector,Surface);
    DressTerrain(Terrain);
    Map.AddTerrain(*Terrain);
    if (auto* Circuit_ = Track.Build(Region,Cube,Surface,{Pine->GetStaticMesh(),Spruce->GetStaticMesh(),Birch->GetStaticMesh()},Density))
    {
        DressTerrain(Circuit_);
        Map.AddTerrain(*Circuit_,&Track);
        Map.AddRoad(Track.Path,1100,true);
    }
}

void ASimGameMode::DressTerrain(UProceduralMeshComponent* Terrain)
{
    using namespace VehicleMesh;
    auto* Slabs = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/M_Slabs.M_Slabs"));
    if (auto* Soil = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/M_Ground.M_Ground")))
        for (EPaint Finish : {Grass,Concrete})
        {
            const bool Cast = Finish==Concrete;
            auto* Look = Terrain->CreateDynamicMaterialInstance(Finish,Cast && Slabs ? Slabs : Soil);
            Look->SetVectorParameterValue(TEXT("Color"),Palette[Finish]*(Cast ? 1.2f : .8f));
            if (!Cast) Look->SetScalarParameterValue(TEXT("Dry"),1.f);
        }
    // Verges, crops and paint take their edges and their wear from the measures laid with them.
    for (EPaint Finish : {Meadow,Field})
        if (auto* Crop = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/M_Field.M_Field")))
            Terrain->CreateDynamicMaterialInstance(Finish,Crop)->SetVectorParameterValue(TEXT("Fill"),Palette[Finish]*.8f);
    if (auto* Litter = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/M_Forest.M_Forest")))
        // The circuit keeps its woods in Field.
        if (const EPaint Floor = Terrain->GetProcMeshSection(Wood) && Terrain->GetProcMeshSection(Wood)->ProcVertexBuffer.Num() ? Wood : Field;
            Terrain->GetProcMeshSection(Floor)) Terrain->SetMaterial(Floor,Litter);
    if (auto* Grit = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/M_Verge.M_Verge"))) Terrain->SetMaterial(Verge,Grit);
    if (auto* Line = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/M_Marking.M_Marking")))
        for (EPaint Finish : {White,Yellow,Red})
            if (Terrain->GetProcMeshSection(Finish))
            {
                auto* Look = Terrain->CreateDynamicMaterialInstance(Finish,Line);
                Look->SetVectorParameterValue(TEXT("Paint"),Palette[Finish]);
                Look->SetVectorParameterValue(TEXT("Color"),Palette[Asphalt]);
            }
    if (auto* Ripples = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/M_Water.M_Water")))
        Terrain->CreateDynamicMaterialInstance(Water,Ripples)->SetVectorParameterValue(TEXT("Color"),Palette[Water]);
    if (auto* Wet = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/M_Pavement.M_Pavement")))
    {
        // Both terrains share one instance, so rain wets them together.
        if (Pavement) Terrain->SetMaterial(Asphalt,Pavement);
        else Pavement = Terrain->CreateDynamicMaterialInstance(Asphalt,Wet);
        Pavement->SetVectorParameterValue(TEXT("Color"),Palette[Asphalt]);
    }
}
