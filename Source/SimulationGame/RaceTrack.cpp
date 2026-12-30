#include "RaceTrack.h"
#include "TrackFloor.h"
#include "VehicleMesh.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Canvas.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/HUD.h"
#include "Misc/CommandLine.h"
#include "Misc/Compression.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace
{
    const TCHAR* RecordSection = TEXT("RaceTrack");
    const TCHAR* RecordKey = TEXT("AhvenistoBest");
    const TCHAR* LapsFile = TEXT("Laps/Ahvenisto.csv");
    const TCHAR* GhostFile = TEXT("Laps/Ahvenisto.ghost");
    // Automated laps must not become the player's record.
    // Half a car and a little, to stay within the road.
    constexpr double KeepClear = 135;
    bool Automated() { return GIsAutomationTesting || FCString::Strifind(FCommandLine::Get(),TEXT("Automation ")); }
}

bool FRaceTrack::Load()
{
    TArray<uint8> Bytes, Payload;
    const FString File = FPaths::ProjectContentDir()/TEXT("Tracks/Ahvenisto.track");
    int32 Size = 0;
    if (!FFileHelper::LoadFileToArray(Bytes,*File) || Bytes.Num()<8) return false;
    FMemory::Memcpy(&Size,Bytes.GetData(),4);
    if (Size<16 || Size>128*1024*1024) return false;
    Payload.SetNumUninitialized(Size);
    if (!FCompression::UncompressMemory(NAME_Zlib,Payload.GetData(),Size,Bytes.GetData()+4,Bytes.Num()-4)) return false;
    FMemoryReader In(Payload);
    ANSICHAR Magic[4];
    In.Serialize(Magic,4);
    if (FMemory::Memcmp(Magic,"TRK1",4)!=0) return false;
    auto Count = [&](int64 Stride)
    {
        int32 N = 0;
        In << N;
        if (N<0 || N*Stride>In.TotalSize()-In.Tell()) { In.SetError(); return 0; }
        return N;
    };
    auto Point = [&] { FVector3f P; In << P; return FVector(P); };
    auto Number = [&] { float V = 0; In << V; return double(V); };

    TArray<FSurface> NewSurfaces;
    for (int32 I=Count(16); I>0 && !In.IsError(); --I)
    {
        FSurface& S = NewSurfaces.AddDefaulted_GetRef();
        int32 Solid = 0, Points = 0, Indices = 0;
        In << S.Paint << Solid << Points << Indices;
        if (S.Paint<0 || S.Paint>=UE_ARRAY_COUNT(VehicleMesh::Palette) || Points<3 || Indices<3 || Indices%3 ||
            Points*24LL+Indices*4LL>In.TotalSize()-In.Tell()) return false;
        S.Solid = Solid!=0;
        S.Points.Reserve(Points);
        S.Normals.Reserve(Points);
        for (int32 J=0; J<Points; ++J) S.Points.Add(Point());
        for (int32 J=0; J<Points; ++J) S.Normals.Add(Point());
        S.Indices.SetNumUninitialized(Indices);
        In.Serialize(S.Indices.GetData(),Indices*4LL);
        for (int32 Index : S.Indices) if (Index<0 || Index>=Points) return false;
    }
    TArray<FVector> NewPath;
    for (int32 I=Count(16); I>0; --I)
    {
        NewPath.Add(Point());
        Half.Add(Number());
    }
    for (int32 I=Count(40); I>0; --I)
    {
        FBox& B = Boxes.AddDefaulted_GetRef();
        In << B.Kind;
        const FVector At = Point(), Size_ = Point(), Turn = Point();
        B.Where = FTransform(FRotator(Turn.X,Turn.Y,Turn.Z),At,Size_/100.);
    }
    for (int32 I=Count(24); I>0; --I)
    {
        FTree& T = Trees.AddDefaulted_GetRef();
        In << T.Kind;
        const FVector At = Point();
        const double Tall = Number(), Yaw = Number();
        T.Where = FTransform(FRotator(0,Yaw,0),At,FVector(Tall/100));
    }
    for (int32 I=Count(52); I>0; --I)
    {
        FSign& S = Signs.AddDefaulted_GetRef();
        S.At = Point();
        S.Yaw = Number();
        S.Height = Number();
        ANSICHAR Words[33]{};
        In.Serialize(Words,32);
        S.Text = ANSI_TO_TCHAR(Words);
    }
    In << Bridge << Underpass;
    if (In.IsError() || !In.AtEnd() || NewPath.Num()<100) return false;
    Surfaces = MoveTemp(NewSurfaces);
    TArray<FString> Rows;
    FFileHelper::LoadFileToStringArray(Rows,*(FPaths::ProjectContentDir()/TEXT("Tracks/AhvenistoPit.csv")));
    Pit.Reset();
    for (const FString& Row : Rows)
    {
        TArray<FString> Cells;
        if (Row.ParseIntoArray(Cells,TEXT(","))==3) Pit.Emplace(FCString::Atod(*Cells[0]),FCString::Atod(*Cells[1]),FCString::Atod(*Cells[2]));
    }
    Path = MoveTemp(NewPath);
    for (const FVector& P : Path) Bounds += FVector2D(P);
    Trace.SetNumZeroed(Path.Num());
    if (!Automated()) GConfig->GetDouble(RecordSection,RecordKey,Best,GGameUserSettingsIni);
    if (!Automated()) LoadLaps();
    return true;
}

UProceduralMeshComponent* FRaceTrack::Build(AActor* Owner,UStaticMesh* Cube,UMaterialInterface* Surface,
    const TArray<UStaticMesh*>& Species,double Density)
{
    using namespace VehicleMesh;
    if (!Ready()) return nullptr;
    auto* Root = Owner->GetRootComponent();
    // The same finish may arrive twice, with and without collision.
    TMap<int32,FSurface> Seen;
    FSurface Solid;
    auto Append = [](FSurface& To,const FSurface& From)
    {
        const int32 Base = To.Points.Num();
        To.Points.Append(From.Points);
        To.Normals.Append(From.Normals);
        To.Indices.Reserve(To.Indices.Num()+From.Indices.Num());
        for (int32 Index : From.Indices) To.Indices.Add(Base+Index);
    };
    for (const FSurface& S : Surfaces)
    {
        Append(Seen.FindOrAdd(S.Paint),S);
        if (S.Solid) Append(Solid,S);
    }
    auto* Shown = NewObject<UProceduralMeshComponent>(Owner);
    Shown->SetupAttachment(Root);
    Shown->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Shown->RegisterComponent();
    for (const auto& Pair : Seen)
    {
        // Place across and along, half the width, and the wear with the racing line, as VehicleMesh::FPanelMesh::Lay gives them.
        TArray<FVector2D> At, Wide, Wear;
        if (Pair.Key==VehicleMesh::Asphalt || Pair.Key==VehicleMesh::White || Pair.Key==VehicleMesh::Red)
        {
            const auto& Fast = RacingLine();
            for (const FVector& P : Pair.Value.Points)
            {
                const FPlace Here = Locate(P);
                const bool Lap = Here.Away<Here.Half+(Pair.Key==VehicleMesh::Asphalt ? 30 : 250);
                At.Emplace(Here.Lateral/100,Here.S);
                Wide.Emplace(Lap ? Here.Half/100 : 1000,0);
                Wear.Emplace(Lap ? RaceCircuit : Unworn,Fast[FMath::FloorToInt(Here.S)%Path.Num()]/100);
            }
        }
        if (Pair.Key==VehicleMesh::Field || Pair.Key==VehicleMesh::Water)
        {
            // Deep in the woods everywhere.
            At.SetNumZeroed(Pair.Value.Points.Num());
            Wide.Init(FVector2D(1000,0),At.Num());
        }
        Shown->CreateMeshSection(Pair.Key,Pair.Value.Points,Pair.Value.Indices,Pair.Value.Normals,At,Wide,Wear,{},{},{},false);
        Shown->CreateDynamicMaterialInstance(Pair.Key,Surface)->SetVectorParameterValue(TEXT("Color"),Palette[Pair.Key]);
    }
    // One continuous collision mesh under wheels, chassis and feet.
    auto* Floor = NewObject<UTrackFloor>(Owner);
    Floor->SetupAttachment(Root);
    Floor->bUseComplexAsSimpleCollision = true;
    Floor->bUseAsyncCooking = false;
    Floor->Fingerprint = FString::Printf(TEXT("Track%08x%08x"),
        FCrc::MemCrc32(Solid.Points.GetData(),Solid.Points.Num()*sizeof(FVector)),
        FCrc::MemCrc32(Solid.Indices.GetData(),Solid.Indices.Num()*sizeof(int32)));
    Floor->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Floor->SetHiddenInGame(true);
    Floor->RegisterComponent();
    Floor->CreateMeshSection(0,Solid.Points,Solid.Indices,Solid.Normals,{},{},{},true);
    Surfaces.Empty();

    struct FFinish { FLinearColor Tint; bool Round; };
    // Order matches KIND in Tools/Track/ahvenisto.py.
    const FFinish Finishes[] = {
        {{.46f,.49f,.51f},false},{{.24f,.26f,.27f},false},{{.42f,.43f,.42f},false},{{.045f,.05f,.055f},false},
        {{.8f,.81f,.8f},false},{{.62f,.02f,.012f},false},{{.03f,.07f,.1f},false},{{.018f,.018f,.02f},true},{{.01f,.07f,.3f},false}};
    TArray<UInstancedStaticMeshComponent*> Groups;
    for (const FFinish& Finish : Finishes)
    {
        auto* Group = NewObject<UInstancedStaticMeshComponent>(Owner);
        Group->SetupAttachment(Root);
        Group->SetStaticMesh(Finish.Round ? LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder")) : Cube);
        Group->SetCollisionProfileName(TEXT("BlockAllDynamic"));
        Group->CreateDynamicMaterialInstance(0,Surface)->SetVectorParameterValue(TEXT("Color"),Finish.Tint);
        Groups.Add(Group);
    }
    for (const FBox& B : Boxes) if (Groups.IsValidIndex(B.Kind)) Groups[B.Kind]->AddInstance(B.Where);
    for (auto* Group : Groups) Group->RegisterComponent();
    Boxes.Empty();

    TArray<UInstancedStaticMeshComponent*> Woods;
    for (UStaticMesh* Kind : Species)
    {
        auto* Group = NewObject<UInstancedStaticMeshComponent>(Owner);
        Group->SetupAttachment(Root);
        Group->SetStaticMesh(Kind);
        Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Group->SetCullDistances(600000,700000);
        Group->SetWorldPositionOffsetDisableDistance(16000);
        Woods.Add(Group);
    }
    FRandomStream Thin(1967);
    for (const FTree& T : Trees)
        if (Woods.IsValidIndex(T.Kind) && Thin.FRand()<Density) Woods[T.Kind]->AddInstance(T.Where);
    for (auto* Group : Woods) Group->RegisterComponent();
    Trees.Empty();

    for (const FSign& S : Signs)
    {
        auto* Label = NewObject<UTextRenderComponent>(Owner);
        Label->SetupAttachment(Root);
        Label->SetText(FText::FromString(S.Text));
        Label->SetHorizontalAlignment(EHTA_Center);
        Label->SetVerticalAlignment(EVRTA_TextCenter);
        Label->SetWorldSize(S.Height);
        // Numbers sit on white boards.
        if (S.Text.IsNumeric()) Label->SetTextRenderColor(FColor(8,8,8));
        Label->SetRelativeLocationAndRotation(S.At,FRotator(0,S.Yaw,0));
        Label->RegisterComponent();
    }
    return Shown;
}

const TArray<double>& FRaceTrack::RacingLine() const
{
    // Bend the line as little as the road allows: every node moves sideways to where a
    // smooth curve through its neighbours would pass, within the road.
    if (!Line.IsEmpty() || !Ready()) return Line;
    const int32 N = Path.Num(), Every = 5, M = N/Every;
    TArray<FVector2D> Middle, Right;
    TArray<double> Room, Off;
    for (int32 I=0; I<M; ++I)
    {
        const int32 K = I*N/M;
        Middle.Add(FVector2D(Path[K]));
        const FVector2D Along = FVector2D(Path[(K+3)%N]-Path[(K-3+N)%N]).GetSafeNormal();
        Right.Emplace(-Along.Y,Along.X);
        Room.Add(Half[K]-KeepClear);
        Off.Add(0);
    }
    auto At = [&](int32 I) { I = (I+M)%M; return Middle[I]+Right[I]*Off[I]; };
    for (int32 Pass=0; Pass<5000; ++Pass)
        for (int32 I=0; I<M; ++I)
        {
            const FVector2D Smooth = (4*(At(I-1)+At(I+1))-At(I-2)-At(I+2))/6;
            Off[I] = FMath::Clamp(FMath::Lerp(Off[I],(Smooth-Middle[I])|Right[I],1.3),-Room[I],Room[I]);
        }
    Line.SetNum(N);
    for (int32 K=0; K<N; ++K)
    {
        const double T = double(K)*M/N;
        const int32 I = FMath::FloorToInt(T);
        Line[K] = FMath::CubicInterp(Off[I%M],(Off[(I+1)%M]-Off[(I-1+M)%M])/2,Off[(I+1)%M],(Off[(I+2)%M]-Off[I%M])/2,T-I);
    }
    return Line;
}

FRaceTrack::FPlace FRaceTrack::Locate(FVector Position) const
{
    FPlace Place;
    if (!Ready()) return Place;
    const int32 N = Path.Num();
    int32 Near = 0;
    double Score = MAX_dbl;
    for (int32 I=0; I<N; ++I)
    {
        // Height decides between the bridge and the road beneath it.
        const FVector D = Position-Path[I];
        const double Try = D.SizeSquared2D()+9*D.Z*D.Z;
        if (Try<Score) { Score = Try; Near = I; }
    }
    const FVector2D P(Position);
    Place.Away = MAX_dbl;
    for (int32 Back : {1,0})
    {
        const int32 I = (Near-Back+N)%N;
        const FVector2D A(Path[I]), B(Path[(I+1)%N]);
        const double T = FMath::Clamp(((P-A)|(B-A))/(B-A).SizeSquared(),0.,1.);
        const FVector2D Off = P-FMath::Lerp(A,B,T), Along = (B-A).GetSafeNormal();
        if (Off.Size()>=Place.Away) continue;
        Place.Away = Off.Size();
        Place.S = FMath::Fmod(I+T,double(N));
        Place.Lateral = Along.X*Off.Y-Along.Y*Off.X;
        Place.Half = FMath::Lerp(Half[I],Half[(I+1)%N],T);
    }
    return Place;
}

FVector FRaceTrack::PitAt() const
{
    for (const FSign& S : Signs) if (S.Text.EndsWith(TEXT("PIT"))) return S.At;
    return Path[0];
}

FRaceTrack::FLane FRaceTrack::InPit(FVector Position) const
{
    FLane Out;
    for (int32 I=0; I+1<Pit.Num(); ++I)
    {
        const FVector2D A(Pit[I]), Step = FVector2D(Pit[I+1])-A, To = FVector2D(Position)-A;
        const double T = FMath::Clamp((To|Step)/Step.SizeSquared(),0.,1.), Off = (To-Step*T).Size();
        if (Off>=Out.Away) continue;
        Out.Away = Off;
        Out.Along = I+T;
        Out.Lateral = (Step.X*To.Y-Step.Y*To.X)/Step.Size();
    }
    return Out;
}

FTransform FRaceTrack::PitPose(double Along,double Lateral,double Height) const
{
    Along = FMath::Clamp(Along,0.,Pit.Num()-2.);
    const int32 I = FMath::FloorToInt(Along);
    const FVector Step = (Pit[FMath::Min(I+3,Pit.Num()-1)]-Pit[FMath::Max(0,I-2)]).GetSafeNormal();
    const FVector Right = FVector(-Step.Y,Step.X,0).GetSafeNormal();
    return FTransform(Step.Rotation(),FMath::Lerp(Pit[I],Pit[I+1],Along-I)+Right*Lateral+FVector(0,0,Height));
}

FTransform FRaceTrack::Pose(double S,double Lateral,double Height) const
{
    const int32 N = Path.Num();
    S = FMath::Fmod(FMath::Fmod(S,double(N))+N,double(N));
    const int32 I = FMath::Min(FMath::FloorToInt(S),N-1);
    const FVector Along = (Path[(I+2)%N]-Path[(I-1+N)%N]).GetSafeNormal();
    const FRotator Facing(Along.Rotation());
    const FVector Middle = FMath::Lerp(Path[I],Path[(I+1)%N],S-I);
    return FTransform(Facing,Middle+FRotationMatrix(Facing).GetUnitAxis(EAxis::Y)*Lateral+FVector(0,0,Height));
}

bool FRaceTrack::Contains(FVector Position) const
{
    return Ready() && Bounds.ExpandBy(6000).IsInside(FVector2D(Position));
}

bool FRaceTrack::Occupies(FVector P) const
{
    return Ready() && ((P.X>-17000 && P.X<68000 && P.Y>497000 && P.Y<600000) ||
        (P.X>-34000 && P.X<20000 && FMath::Abs(P.Y-598500)<1300));
}

FTransform FRaceTrack::GhostPose(double Seconds) const
{
    if (BestTape.Num()<2) return FTransform::Identity;
    const double At = FMath::Clamp(Seconds*10,0.,BestTape.Num()-1.001);
    const FSample& A = BestTape[FMath::FloorToInt(At)];
    const FSample& B = BestTape[FMath::FloorToInt(At)+1];
    const float T = float(FMath::Frac(At));
    return FTransform(FQuat(FQuat4f::Slerp(A.Facing,B.Facing,T)),FVector(FMath::Lerp(A.At,B.At,T)));
}

void FRaceTrack::LoadLaps()
{
    TArray<FString> Rows;
    FFileHelper::LoadFileToStringArray(Rows,*(FPaths::ProjectSavedDir()/LapsFile));
    for (const FString& Row : Rows)
    {
        TArray<FString> Cells;
        if (Row.ParseIntoArray(Cells,TEXT(";"),false)==3 && FCString::Atod(*Cells[0])>0) Quickest.Add({FCString::Atod(*Cells[0]),Cells[1],Cells[2]});
    }
    TArray<uint8> Bytes;
    if (!FFileHelper::LoadFileToArray(Bytes,*(FPaths::ProjectSavedDir()/GhostFile),FILEREAD_Silent)) return;
    FMemoryReader In(Bytes);
    int32 Version = 0, Samples = 0, Metres = 0;
    double Seconds = 0;
    In << Version << Seconds << Samples << Metres;
    if (Version!=1 || Seconds<=0 || Metres!=Path.Num() || Samples<2 || Samples>20000 ||
        In.TotalSize()-In.Tell()!=Samples*int64(sizeof(FSample))+Metres*4LL) return;
    BestTape.SetNumUninitialized(Samples);
    In.Serialize(BestTape.GetData(),Samples*sizeof(FSample));
    BestTrace.SetNumUninitialized(Metres);
    In.Serialize(BestTrace.GetData(),Metres*4);
    TapeTime = Seconds;
}

void FRaceTrack::SaveLaps() const
{
    if (Automated()) return;
    FString Rows;
    for (const FLap& Lap : Quickest) Rows += FString::Printf(TEXT("%.3f;%s;%s\n"),Lap.Seconds,*Lap.Note,*Lap.Day);
    FFileHelper::SaveStringToFile(Rows,*(FPaths::ProjectSavedDir()/LapsFile));
    if (BestTape.Num()<2 || BestTrace.Num()!=Path.Num()) return;
    TArray<uint8> Bytes;
    FMemoryWriter Out(Bytes);
    int32 Version = 1, Samples = BestTape.Num(), Metres = BestTrace.Num();
    double Seconds = TapeTime;
    Out << Version << Seconds << Samples << Metres;
    Out.Serialize(const_cast<FSample*>(BestTape.GetData()),Samples*sizeof(FSample));
    Out.Serialize(const_cast<float*>(BestTrace.GetData()),Metres*4);
    FFileHelper::SaveArrayToFile(Bytes,*(FPaths::ProjectSavedDir()/GhostFile));
}

void FRaceTrack::Time(FVector Position,double Now,const FQuat& Facing,const FString& Note)
{
    if (!Ready()) return;
    const int32 N = Path.Num();
    // The rest of the world is a long way off, so skip the search there.
    const FPlace Place = Contains(Position) ? Locate(Position) : FPlace();
    const double Was = LastS, Then = LastTime;
    LastS = Place.S;
    LastTime = Now;
    if (Place.Away>4000) { Running = false; LastS = -1; return; }
    if (Was<0) return;
    double Step = Place.S-Was;
    if (Step>N/2) Step -= N;
    if (Step<-N/2) Step += N;
    // A reset, a jump to another part of the lap or a shortcut ends the attempt.
    if (FMath::Abs(Step)>40) { Running = false; return; }
    const bool Crossed = Step>0 && Place.S<Was;
    if (Step<0 && Place.S>Was) Running = false;
    if (Running)
    {
        // All four wheels beyond the white line.
        if (FMath::Abs(Place.Lateral)>Place.Half+90) Clean = false;
        if (Checkpoint<3 && Place.S>=N*(Checkpoint+1)/4. && Place.S<N*(Checkpoint+2)/4.) ++Checkpoint;
    }
    if (Crossed)
    {
        const double At = Then+(Now-Then)*FMath::Clamp((N-Was)/Step,0.,1.);
        if (Running && Checkpoint==3)
        {
            ++Laps;
            Last = At-LapStart;
            LastClean = Clean;
            if (Clean && (BestTrace.IsEmpty() || Last<BestTrace.Last()))
            {
                for (; Traced<N; ++Traced) Trace[Traced] = Last;
                BestTrace = Trace;
                BestTrace.Last() = Last;
                BestTape = Tape;
                TapeTime = Last;
            }
            if (Clean)
            {
                Quickest.Add({Last,Note,FDateTime::Now().ToString(TEXT("%Y-%m-%d"))});
                Quickest.StableSort([](const FLap& A,const FLap& B) { return A.Seconds<B.Seconds; });
                if (Quickest.Num()>10) Quickest.SetNum(10);
                SaveLaps();
            }
            if (Clean && (Best<=0 || Last<Best))
            {
                Best = Last;
                if (!Automated())
                {
                    GConfig->SetDouble(RecordSection,RecordKey,Best,GGameUserSettingsIni);
                    GConfig->Flush(false,GGameUserSettingsIni);
                }
            }
        }
        Running = Clean = true;
        Checkpoint = Traced = 0;
        LapStart = At;
        Tape.Reset();
    }
    if (!Running) return;
    Current = Now-LapStart;
    while (Tape.Num()<=Current*10 && Tape.Num()<6000) Tape.Add({FVector3f(Position),FQuat4f(Facing)});
    for (; Traced<=FMath::FloorToInt(Place.S) && Traced<N; ++Traced) Trace[Traced] = Current;
    HasDelta = !BestTrace.IsEmpty();
    if (HasDelta) Delta = Current-BestTrace[FMath::Clamp(FMath::FloorToInt(Place.S),0,N-1)];
}

FString FRaceTrack::Clock(double Seconds)
{
    if (Seconds<=0) return TEXT("-:--.---");
    const int32 Ms = FMath::RoundToInt(Seconds*1000);
    return FString::Printf(TEXT("%d:%02d.%03d"),Ms/60000,Ms/1000%60,Ms%1000);
}

void FRaceTrack::DrawLaps(AHUD& Hud,FVector Car) const
{
    const float X = 20, Y = 106;
    const FLinearColor Dim(.66f,.72f,.78f), Good(.1f,.85f,.35f), Bad(1,.3f,.2f);
    Hud.DrawRect(FLinearColor(0,.01f,.03f,.85f),X,Y,250,104);
    Hud.DrawText(FString::Printf(TEXT("LAP %d"),Laps+1),Dim,X+12,Y+8);
    if (Running && !Clean) Hud.DrawText(TEXT("TRACK LIMITS"),Bad,X+128,Y+8);
    else if (Running && HasDelta)
        Hud.DrawText(FString::Printf(TEXT("%+.2f"),Delta),Delta<=0 ? Good : Bad,X+180,Y+8,nullptr,1.2f);
    Hud.DrawText(Running ? Clock(FMath::Max(Current,.001)) : TEXT("Cross the line to start"),FLinearColor::White,X+12,Y+27,nullptr,Running ? 1.9f : 1.1f);
    Hud.DrawText(TEXT("Last  ")+Clock(Last),Last>0 && !LastClean ? Bad : FLinearColor::White,X+12,Y+62);
    Hud.DrawText(TEXT("Best  ")+Clock(Best),FLinearColor::White,X+12,Y+81);
    DrawMap(Hud,X,Y+110,250,196,{{Car,FLinearColor(1,.35f,.05f)}});
}

void FRaceTrack::DrawMap(AHUD& Hud,float X,float Y,float Wide,float Tall,const TArray<TPair<FVector,FLinearColor>>& Cars) const
{
    const float Pad = 14;
    Hud.DrawRect(FLinearColor(0,.01f,.03f,.7f),X,Y,Wide,Tall);
    const FVector2D Size = Bounds.GetSize();
    const double Scale = FMath::Min((Wide-2*Pad)/Size.Y,(Tall-2*Pad)/Size.X);
    auto Spot = [&](FVector P)
    {
        return FVector2D(X+Wide/2+(P.Y-Bounds.GetCenter().Y)*Scale,Y+Tall/2-(P.X-Bounds.GetCenter().X)*Scale);
    };
    for (int32 I=0; I<Path.Num(); I+=10)
    {
        const FVector2D A = Spot(Path[I]), B = Spot(Path[(I+10)<Path.Num() ? I+10 : 0]);
        Hud.DrawLine(A.X,A.Y,B.X,B.Y,FLinearColor(.75f,.8f,.85f),2.5f);
    }
    const FVector2D Finish = Spot(Path[0]);
    Hud.DrawRect(FLinearColor::White,Finish.X-5,Finish.Y-1,10,3);
    for (const auto& Car : Cars)
    {
        const FVector2D Dot = Spot(Car.Key);
        Hud.DrawRect(FLinearColor::Black,Dot.X-5,Dot.Y-5,10,10);
        Hud.DrawRect(Car.Value,Dot.X-4,Dot.Y-4,8,8);
    }
}
