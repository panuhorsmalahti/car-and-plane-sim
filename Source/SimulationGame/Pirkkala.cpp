// Tampere-Pirkkala airport: the runway as surveyed, the pavements of Content/Land/Pirkkala.field (Tools/Land/tampere.py), lights and buildings.
#include "Airfields.h"
#include "RunwayLamps.h"
#include "SimGameMode.h"
#include "VehicleMesh.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Misc/FileHelper.h"

namespace
{
    constexpr double Crown = 4;             // pavement above the land's own surface, cm
}

double ASimGameMode::GroundTop(FVector2D P) const
{
    const double Top = Land.Top(P);
    return FarField.bIsValid && FarField.IsInside(P) && Map.Firm(P) ? Top+Crown : Top;
}

void ASimGameMode::BuildPirkkala()
{
    using namespace VehicleMesh;
    if (!Land.North) return;
    TArray<uint8> Bytes;
    if (!FFileHelper::LoadFileToArray(Bytes,*(FPaths::ProjectContentDir()/TEXT("Land/Pirkkala.field"))))
    {
        UE_LOG(LogTemp,Error,TEXT("Content/Land/Pirkkala.field is missing"));
        return;
    }
    FMemoryReader In(Bytes);
    float Ends[6];
    In.Serialize(Ends,sizeof(Ends));
    const FVector West(Ends[0]*100,Ends[1]*100,Ends[2]*100), East(Ends[3]*100,Ends[4]*100,Ends[5]*100);
    const double Long = FVector::Dist(West,East);
    // From here on x runs along the runway from the threshold of 06, y to its right, and z is above its slope.
    const FTransform Strip((East-West).Rotation(),West);
    auto* Field = GetWorld()->SpawnActor<AActor>();
    auto* Root = NewObject<USceneComponent>(Field);
    Field->SetRootComponent(Root);
    Root->RegisterComponent();
    Root->SetWorldTransform(Strip);
    const FVector Along = Strip.GetUnitAxis(EAxis::X), Right = Strip.GetUnitAxis(EAxis::Y);
    // The file counts metres along the level map and heights over the datum.
    auto Read = [&](int32 Count)
    {
        TArray<FVector3f> Raw;
        Raw.SetNumUninitialized(Count);
        if (Count) In.Serialize(Raw.GetData(),Count*sizeof(FVector3f));
        const FVector2D U = FVector2D(East-West).GetSafeNormal(), V(-U.Y,U.X);
        TArray<FVector> Out;
        for (const auto& P : Raw) Out.Add(Strip.InverseTransformPosition(FVector(FVector2D(West)+(U*P.X+V*P.Y)*100,P.Z*100)));
        return Out;
    };
    auto Number = [&]
    {
        int32 N = 0;
        In << N;
        if (N<0 || N*4ll>Bytes.Num() || In.IsError()) { In.SetError(); return 0; }
        return N;
    };
    FPanelMesh Ground;
    TArray<FVector> Floor;
    TArray<int32> Faces;
    auto World = [&](const FVector& P) { return FVector2D(Strip.TransformPosition(P)); };
    auto Surface_ = [&](EPaint Paint,double Z,int32 Layer,double Wide)
    {
        const TArray<FVector> P = Read(Number()*3);
        auto& S = Ground.Sections[Paint];
        for (int32 I=0; I+2<P.Num(); I+=3)
        {
            const int32 Base = S.Points.Num();
            for (int32 K : {0,2,1})
            {
                S.Points.Add(P[I+K]+FVector(0,0,Z));
                S.Normals.Add(FVector::UpVector);
                S.At.Add(FVector2D::ZeroVector);
                S.Half.Add(FVector2D(Wide,0));
                S.Wear.Add(FVector2D(Paint==Verge ? Taxiway : Unworn,0));
                S.Indices.Add(S.Points.Num()-1);
                if (Paint!=Verge) { Floor.Add(S.Points.Last()); Faces.Add(Floor.Num()-1); }
            }
            Map.AddPiece(FWorldMap::ELayer(Layer),World(S.Points[Base]),World(S.Points[Base+1]),World(S.Points[Base+2]));
        }
    };
    Surface_(Asphalt,Crown,FWorldMap::Asphalt,60);
    Surface_(Concrete,Crown,FWorldMap::Concrete,60);
    Surface_(Verge,Crown-1.2,FWorldMap::Soil,40);
    // --- the runway, 45 m wide with paved shoulders
    const double Half = Long/2;
    auto Strip_ = [&](EPaint Paint,double X0,double X1,double Width,double Z,FWorldMap::ELayer Layer)
    {
        Ground.Lay(Paint,{X0,0,Z},{X1,0,Z},Width,LandingStrip);
        const double W = Width/2;
        Map.AddPiece(Layer,World({X0,-W,0}),World({X1,-W,0}),World({X1,W,0}));
        Map.AddPiece(Layer,World({X0,-W,0}),World({X1,W,0}),World({X0,W,0}));
    };
    Strip_(Verge,-6600,Long+6600,7000,Crown-.9,FWorldMap::Soil);
    Strip_(Asphalt,-6000,Long+6000,6000,Crown+.3,FWorldMap::Asphalt);
    const int32 F = Floor.Num();
    Floor.Append({FVector(-6000,-3000,Crown),FVector(Long+6000,-3000,Crown),FVector(Long+6000,3000,Crown),FVector(-6000,3000,Crown)});
    Faces.Append({F,F+2,F+1,F,F+3,F+2});
    auto Mark = [&](double X,double Y,double Length,double Width)
    {
        Ground.Lay(White,{X-Length/2,Y,Crown+2},{X+Length/2,Y,Crown+2},Width,LandingStrip,(X-Length/2-Half)/100,0,{-Y,6000,Half/100});
    };
    for (double S : {-1.,1.}) Mark(Half,S*2180,Long,90);
    for (double End : {0.,1.})
    {
        const double Threshold = End*Long, Way = End ? -1 : 1;
        for (int I=0; I<6; ++I) for (double S : {-1.,1.}) Mark(Threshold+Way*2100,S*(255+I*330),3000,170);
        PaintNumber(End ? 24 : 6,Threshold,0,Way,Crown+2,Mark);
        for (double S : {-1.,1.})
        {
            Mark(Threshold+Way*32250,S*1200,4500,600);
            for (double X : {15000,45000,60000}) for (int Bar=0; Bar<(X<20000 ? 3 : X<50000 ? 2 : 1); ++Bar) Mark(Threshold+Way*X,S*(1000+Bar*240),2250,150);
        }
    }
    for (double X=11000; X<Long-9000; X+=5000) Mark(X,0,3000,45);
    // --- yellow lines
    auto Line = [&](FVector A,FVector B,double Width) { Ground.Lay(Yellow,A,B,Width,Taxiway,0,0,{0,2300}); };
    const int32 Ways = Number();
    for (int32 I=0; I<Ways && !In.IsError(); ++I)
    {
        const bool Taxi = Number()!=0;
        const TArray<FVector> P = Read(Number());
        for (int32 K=1; K<P.Num(); ++K)
        {
            const FVector T = (P[K]-P[K-1]).GetSafeNormal()*8, Up(0,0,Crown+(Taxi ? 1.9 : 2.3));
            Line(P[K-1]-T+Up,P[K]+T+Up,Taxi ? 25 : 20);
        }
    }
    // Where to hold: two full lines on the taxiway's side, two broken ones on the runway's.
    for (double X : {1000.,90000.,152500.,197000.,234000.})
        for (int I=0; I<4; ++I)
            for (double Y=X-1100; Y<X+1100; Y+=I<2 ? 2200 : 180)
                Line({Y,-9000.+I*30,Crown+2.6},{Y+(I<2 ? 2200 : 90),-9000.+I*30,Crown+2.6},15);
    const TArray<FVector> Rim = Read(Number());
    if (In.IsError()) UE_LOG(LogTemp,Error,TEXT("Content/Land/Pirkkala.field is damaged"));

    TArray<UInstancedStaticMeshComponent*> Batches;
    auto Batch = [&](FLinearColor Shade,bool Solid=false)
    {
        auto* Group = NewObject<UInstancedStaticMeshComponent>(Field);
        Group->SetupAttachment(Root);
        auto* Block = Solid ? nullptr : LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Environment/SM_Block.SM_Block"));
        auto* Paint = Block ? LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/M_Paint.M_Paint")) : nullptr;
        Group->SetStaticMesh(Block ? Block : Cube.Get());
        Group->SetCollisionProfileName(Solid ? TEXT("BlockAllDynamic") : TEXT("NoCollision"));
        Group->CreateDynamicMaterialInstance(0,Paint ? Paint : Surface.Get())->SetVectorParameterValue(TEXT("Color"),Shade);
        Batches.Add(Group);
        return Group;
    };
    auto Part = [](UInstancedStaticMeshComponent* Group,FVector P,FVector Size) { Group->AddInstance(FTransform(FQuat::Identity,P,Size/100.)); };
    auto* Metal = Batch({.39f,.43f,.46f});
    auto* Panel = Batch({.62f,.64f,.66f});
    auto* Dark = Batch({.05f,.06f,.07f});
    auto* Pane = Batch({.031f,.104f,.159f});
    auto* Timber = Batch({.36f,.19f,.085f});
    auto* Wall = Batch({.51f,.57f,.61f},true);
    // Terminal 1: a glazed hall towards the apron with a wide roof, and the lower part behind it.
    const FVector Hall(210350,-37900,0);
    Part(Wall,Hall+FVector(0,-250,430),{9900,3900,860});
    Part(Wall,Hall+FVector(0,-3600,290),{8000,2900,580});
    Part(Timber,Hall+FVector(0,-3600,300),{8030,2930,300});
    Part(Dark,Hall+FVector(0,-3600,600),{8200,3100,40});
    Part(Pane,Hall+FVector(0,1705,400),{9700,14,700});
    Part(Pane,Hall+FVector(0,-5058,200),{7400,14,280});
    for (int I=0; I<=32; ++I) Part(Metal,Hall+FVector(-4850+I*303.1,1716,400),{9,22,700});
    for (double Z : {60.,290.,520.,750.}) Part(Metal,Hall+FVector(0,1714,Z),{9700,16,9});
    Part(Panel,Hall+FVector(0,-100,895),{10500,4600,70});
    Part(Dark,Hall+FVector(0,-100,935),{10300,4400,12});
    for (double X : {-3900.,-1500.,900.,3300.}) Part(Panel,Hall+FVector(X,-600,1010),{700,900,150});
    auto Sign = [&](FVector P,double Yaw,double Height,const TCHAR* Name)
    {
        auto* Label = NewObject<UTextRenderComponent>(Field);
        Label->SetupAttachment(Root);
        Label->SetText(FText::FromString(Name));
        Label->SetHorizontalAlignment(EHTA_Center);
        Label->SetVerticalAlignment(EVRTA_TextCenter);
        Label->SetWorldSize(Height);
        Label->SetRelativeLocationAndRotation(P,FRotator(0,Yaw,0));
        Label->RegisterComponent();
    };
    Sign(Hall+FVector(0,2210,1070),90,260,TEXT("TAMPERE-PIRKKALA"));
    Sign(Hall+FVector(0,-5160,690),-90,190,TEXT("TAMPERE-PIRKKALA"));
    // The control tower.
    const FVector Tower(215500,-48000,0);
    Part(Wall,Tower+FVector(0,0,1500),{700,700,3000});
    Part(Panel,Tower+FVector(0,0,3080),{1200,1200,160});
    Part(Pane,Tower+FVector(0,0,3340),{1080,1080,360});
    for (double X : {-1.,1.}) for (double Y : {-1.,1.}) Part(Metal,Tower+FVector(X*535,Y*535,3340),{24,24,360});
    Part(Panel,Tower+FVector(0,0,3560),{1300,1300,80});
    Part(Metal,Tower+FVector(200,200,3900),{12,12,600});
    // Floodlights over the apron.
    const FLinearColor Cool(1.f,.95f,.86f);
    auto Flood = [&](FVector P,FVector Way,float Candela)
    {
        const FVector At = Strip.TransformPosition(P);
        FLamplight::FPost Post{At,Strip.TransformVectorNoScale(Way).GetSafeNormal(),Cool,Candela,9500,60,2.4f};
        Post.Floor = At.Z-P.Z;
        Lamplight.Add(Post,4300,60);
    };
    for (double X : {192500.,201500.,219500.,227500.,236500.,245500.})
    {
        Part(Metal,{X,-37600,1000},{34,34,2000});
        Part(Metal,{X,-37560,2010},{380,40,60});
        Flood({X,-37520,1980},{0,.75,-.66},11000);
    }
    for (int I=0; I<6; ++I) Flood(Hall+FVector(-4300+I*1720,2180,850),{0,.45,-.89},2600);
    for (auto* Group : Batches) Group->RegisterComponent();
    for (auto* Group : {Metal,Panel}) Group->SetCullDistances(600000,700000);
    Map.AddBuilding(World(Hall-FVector(0,1650,0)),{6900,9900});

    // --- lights: edges every 60 m, green and red ends, 900 m of approach lights and a glide path indicator each way
    FRunwayLamps Lamps(Field,Root,Lamplight,Strip);
    if (FApp::CanEverRender() && Lamps.Ready())
    {
        const FLinearColor White(1.f,.86f,.62f), Yellow_(1.f,.42f,.02f), Red_(1.f,.03f,.01f);
        for (int I=0; I<=45; ++I)
            for (double S : {-1.,1.})
            {
                const FVector P(I*Long/45,S*2400,34);
                Lamps.Put(Lamps.Clear,P-FVector(0,0,10),26);
                // The last 600 m look yellow to whoever has them ahead.
                Lamps.Beam(P,I>35 ? Yellow_ : White,FVector(-1,0,0));
                Lamps.Beam(P,I<10 ? Yellow_ : White,FVector(1,0,0));
            }
        for (double End : {0.,1.})
        {
            const double Out = End ? 1 : -1, Threshold = End*Long;
            for (double S : {-1.,1.})
            {
                for (int I=0; I<8; ++I)
                {
                    Lamps.Put(Lamps.Green,{Threshold+Out*200,S*(150+I*300.),24},30);
                    Lamps.Beam({Threshold+Out*170,S*(150+I*300.),30},Red_,FVector(-Out,0,0));
                }
                for (int I=0; I<5; ++I) Lamps.Put(Lamps.Green,{Threshold+Out*200,S*(2700+I*250.),24},30);
            }
            // On masts where the ground falls away.
            auto Stand = [&](double X,double Y)
            {
                FVector P = Strip.TransformPosition({X,Y,0});
                const double Foot = Land.Height(FVector2D(P));
                P.Z = FMath::Max(End ? East.Z+20 : West.Z+20,Foot+30);
                const FVector Q = Strip.InverseTransformPosition(P);
                Lamps.Put(Lamps.Clear,Q,30);
                if (P.Z-Foot>50) Part(Metal,Q-FVector(0,0,(P.Z-Foot)/2+15),{8,8,P.Z-Foot});
            };
            for (int Step=1; Step<=30; ++Step) for (int I=-2; I<=2; ++I) Stand(Threshold+Out*Step*3000,I*100);
            for (int I=-10; I<=10; ++I) if (FMath::Abs(I)>1) Stand(Threshold+Out*30000,I*150);
            // On the left of whoever lands.
            Lamps.Papi(Threshold-Out*30000,Out*(2250+1500),Out*900,30);
        }
        for (const FVector& P : Rim) Lamps.Put(Lamps.Blue,P+FVector(0,0,Crown+22),18);
    }
    auto* Terrain = Ground.Attach(Root,FVector::ZeroVector,Surface);
    DressTerrain(Terrain);
    // What feet and wheels stand on.
    auto* Hard = NewObject<UProceduralMeshComponent>(Field);
    Hard->SetupAttachment(Root);
    Hard->bUseComplexAsSimpleCollision = true;
    Hard->bUseAsyncCooking = true;
    Hard->SetVisibility(false);
    Hard->SetCollisionProfileName(TEXT("BlockAll"));
    Hard->RegisterComponent();
    TArray<FVector> Up;
    Up.Init(FVector::UpVector,Floor.Num());
    Hard->CreateMeshSection(0,Floor,Faces,Up,{},{},{},true);
    FarField = FBox2D(ForceInit);
    for (double X : {-20000.,Long+20000}) for (double Y : {-50000.,110000.}) FarField += World({X,Y,0});
}
