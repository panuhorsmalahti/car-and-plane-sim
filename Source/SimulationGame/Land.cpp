#include "Land.h"
#include "GrovePatterns.h"
#include "TrackFloor.h"
#include "VehicleMesh.h"
#include "Woods.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PhysicsEngine/BodySetup.h"
#include "Serialization/MemoryReader.h"
#include "StaticMeshResources.h"

namespace
{
    constexpr double CellOwn = 4000;
    FIntPoint BlockOf(FVector2D P) { return {FMath::FloorToInt32(P.X/FLand::Block),FMath::FloorToInt32(P.Y/FLand::Block)}; }
    FBox2D BoxOf(FIntPoint Key) { return FBox2D(FVector2D(Key)*FLand::Block,(FVector2D(Key)+1)*FLand::Block); }
    // How far roads are drawn and things can be touched, and when they go again.
    constexpr double DrawReach = 450000, Undraw = 520000, TouchReach = 45000, Untouch = 75000, TouchTile = 60000, UntouchTile = 160000;
}

bool FLand::Load(const TCHAR* File)
{
    TArray<uint8> Bytes, Payload;
    int32 Size = 0;
    if (!FFileHelper::LoadFileToArray(Bytes,*(FPaths::ProjectContentDir()/TEXT("Land")/(FString(File)+TEXT(".land")))) || Bytes.Num()<8) return false;
    FMemory::Memcpy(&Size,Bytes.GetData(),4);
    if (Size<16 || Size>256*1024*1024) return false;
    Payload.SetNumUninitialized(Size);
    if (!FCompression::UncompressMemory(NAME_Zlib,Payload.GetData(),Size,Bytes.GetData()+4,Bytes.Num()-4)) return false;
    FMemoryReader In(Payload);
    ANSICHAR Magic[4];
    In.Serialize(Magic,4);
    const bool Placed = FMemory::Memcmp(Magic,"LND2",4)==0;
    if (!Placed && FMemory::Memcmp(Magic,"LND1",4)!=0) return false;
    auto Count = [&](int64 Stride)
    {
        int32 N = 0;
        In << N;
        if (N<0 || N*Stride>In.TotalSize()-In.Tell()) { In.SetError(); return 0; }
        return N;
    };
    auto Fill = [&](auto& List,int32 N)
    {
        if (N<0 || int64(N)*List.GetTypeSize()>In.TotalSize()-In.Tell()) { In.SetError(); return; }
        List.SetNumUninitialized(N);
        In.Serialize(List.GetData(),int64(N)*List.GetTypeSize());
    };
    float High = 0;
    In << High;
    Datum = High*100;
    float Sizes[2] = {40960,5120};
    if (Placed) In.Serialize(Sizes,8);
    Span = Sizes[0]*100;
    Coarse = Sizes[1]*100;
    if (Span<256000 || Span>1e8 || Coarse<1) return false;
    for (int32 I=Count(16); I>0; --I)
    {
        float V[4];
        In.Serialize(V,16);
        Ours.Emplace(FVector2D(V[0],V[2])*100,FVector2D(V[1],V[3])*100);
    }
    TArray<FTile> Read;
    Read.SetNum(Count(28));
    In << Inner;
    for (FTile& T : Read)
    {
        T.Wide = &T-Read.GetData()<Inner ? 256000 : Coarse;
        float Cell = 0, X = 0, Y = 0;
        int32 Points = 0, Faces = 0, Pools = 0, PoolFaces = 0;
        In << Cell << X << Y << Points << Faces << Pools << PoolFaces;
        T.Corner = FVector2D(X,Y)*100;
        T.Cell = Cell*100;
        Fill(T.X,Points); Fill(T.Y,Points); Fill(T.Z,Points); Fill(T.NX,Points); Fill(T.NY,Points); Fill(T.Faces,Faces);
        Fill(T.WaterOf,Pools); Fill(T.Level,Pools); Fill(T.Reach,Pools); Fill(T.WaterFaces,PoolFaces);
        if (In.IsError()) return false;
        for (uint16 I : T.Faces) if (I>=Points) return false;
        for (uint16 I : T.WaterOf) if (I>=Points) return false;
        for (uint16 I : T.WaterFaces) if (I>=Pools) return false;
    }
    Roads.SetNum(Count(8));
    TMap<FIntPoint,int32> Ends;
    for (FWay& W : Roads)
    {
        uint8 One = 0, Over = 0, Wide = 0;
        In << W.Grade << One << Over << Wide;
        TArray<int32> At;
        TArray<int16> Z;
        const int32 N = Count(10);
        Fill(At,N*2); Fill(Z,N);
        if (In.IsError() || N<2) return false;
        // Bends in short steps rather than one corner.
        TArray<FVector> Raw, Fine;
        for (int32 I=0; I<N; ++I) Raw.Emplace(At[I*2]*5.,At[I*2+1]*5.,Z[I]);
        Fine.Add(Raw[0]);
        for (int32 I=1; I+1<N; ++I)
        {
            const FVector A = Raw[I-1]-Raw[I], B = Raw[I+1]-Raw[I];
            const double Turn = FMath::Acos(FMath::Clamp(-(A.GetSafeNormal2D()|B.GetSafeNormal2D()),-1.,1.)), Cut = FMath::Min3(A.Size2D()*.45,B.Size2D()*.45,W.Grade<Tertiary ? 4000. : 1500.);
            if (Turn<.06 || Turn>1.9 || Cut<100) { Fine.Add(Raw[I]); continue; }
            const FVector P = Raw[I]+A.GetSafeNormal2D()*Cut+FVector(0,0,A.Z*Cut/A.Size2D()), Q = Raw[I]+B.GetSafeNormal2D()*Cut+FVector(0,0,B.Z*Cut/B.Size2D());
            const int32 Steps = FMath::Clamp(FMath::CeilToInt32(Turn/.09),2,8);
            for (int32 K=0; K<=Steps; ++K) { const double T = double(K)/Steps; Fine.Add(FMath::Lerp(FMath::Lerp(P,Raw[I],T),FMath::Lerp(Raw[I],Q,T),T)); }
        }
        Fine.Add(Raw.Last());
        W.OneWay = One!=0; W.Bridge = Over!=0; W.Width = Wide*10;
        W.Points = MoveTemp(Fine);
        for (const FVector& P : W.Points) W.Bounds += FVector2D(P);
        for (const FVector& P : {W.Points[0],W.Points.Last()}) ++Ends.FindOrAdd({FMath::RoundToInt32(P.X/100),FMath::RoundToInt32(P.Y/100)});
    }
    for (FWay& W : Roads)
        for (int32 E : {0,1})
        {
            const FVector& P = E ? W.Points.Last() : W.Points[0];
            W.Meets[E] = Ends[{FMath::RoundToInt32(P.X/100),FMath::RoundToInt32(P.Y/100)}]>2;
        }
    static_assert(sizeof(FHouse)==20);
    Fill(Houses,Count(sizeof(FHouse)));
    In << GroveSide;
    if (GroveSide<1 || GroveSide>4096) return false;
    Fill(Groves,GroveSide*GroveSide);
    for (int32 I=Count(16); I>0; --I)
    {
        float X = 0, Y = 0;
        int32 Rank = 0, Letters = 0;
        In << X << Y << Rank << Letters;
        TArray<uint8> Text;
        Fill(Text,Letters);
        Text.Add(0);
        Names.Add({FString(UTF8_TO_TCHAR(reinterpret_cast<const char*>(Text.GetData()))),FVector2D(X,Y)*100,Rank});
    }
    if (In.IsError() || !In.AtEnd()) { UE_LOG(LogTemp,Error,TEXT("%s.land is damaged"),File); return false; }
    Tiles = MoveTemp(Read);
    Square = FBox2D(Tiles[0].Corner,Tiles[0].Corner+FVector2D(Span));
    for (int32 I=Inner; I<Tiles.Num(); ++I) Outer.Add({FMath::FloorToInt32(Tiles[I].Corner.X/Coarse),FMath::FloorToInt32(Tiles[I].Corner.Y/Coarse)},I);

    const int32 Row = FMath::RoundToInt32(Span/CellOwn);
    Taken.SetNumZeroed(Row*Row);
    for (const FBox2D& Box : Ours)
        for (int32 X=FMath::RoundToInt32((Box.Min.X-Square.Min.X)/CellOwn); X<FMath::RoundToInt32((Box.Max.X-Square.Min.X)/CellOwn); ++X)
            for (int32 Y=FMath::RoundToInt32((Box.Min.Y-Square.Min.Y)/CellOwn); Y<FMath::RoundToInt32((Box.Max.Y-Square.Min.Y)/CellOwn); ++Y) Taken[X*Row+Y] = 1;
    // What lies wholly below the game's own ground is neither seen nor touched.
    for (int32 I=0; I<Inner; ++I)
    {
        FTile& T = Tiles[I];
        if (!Ours.ContainsByPredicate([&](const FBox2D& Box) { return Box.Intersect(FBox2D(T.Corner,T.Corner+FVector2D(256*T.Cell))); })) continue;
        TArray<uint16> Kept;
        for (int32 F=0; F<T.Faces.Num(); F+=3)
        {
            const FVector2D A(T.Point(T.Faces[F])), B(T.Point(T.Faces[F+1])), C(T.Point(T.Faces[F+2]));
            const int32 N = FMath::CeilToInt32(FMath::Sqrt(FMath::Max3((A-B).SizeSquared(),(B-C).SizeSquared(),(C-A).SizeSquared()))/2000);
            bool Below = true;
            for (int32 U=0; Below && U<=N; ++U)
                for (int32 V=0; Below && U+V<=N; ++V)
                {
                    const FVector2D P = A+(B-A)*U/N+(C-A)*V/N;
                    for (const FVector2D& Off : {FVector2D(-500,-500),FVector2D(500,-500),FVector2D(-500,500),FVector2D(500,500)}) Below = Below && Own(P+Off);
                }
            if (!Below) Kept.Append(&T.Faces[F],3);
        }
        T.Faces = MoveTemp(Kept);
    }
    for (int32 W=0; W<Roads.Num(); ++W)
    {
        // A piece belongs to the block it starts in.
        const auto& P = Roads[W].Points;
        for (int32 I=0; I+1<P.Num();)
        {
            const FIntPoint Key = BlockOf(FVector2D(P[I]+P[I+1])/2);
            int32 End = I+1;
            while (End+1<P.Num() && BlockOf(FVector2D(P[End]+P[End+1])/2)==Key) ++End;
            Blocks.FindOrAdd(Key).Pieces.Add({W,I,End});
            I = End;
        }
    }
    for (int32 I=0; I<Houses.Num(); ++I) Blocks.FindOrAdd(BlockOf(FVector2D(Houses[I].X,Houses[I].Y)*5)).Houses.Add(I);
    return true;
}

const FLand& FLand::Of(FVector2D P) const
{
    if (!North || Square.IsInside(P)) return *this;
    return North->Square.IsInside(P) || !TileAt(P) ? *North : *this;
}

bool FLand::Own(FVector2D P,double Margin) const
{
    if (Taken.IsEmpty()) return true;
    const int32 Row = FMath::RoundToInt32(Span/CellOwn);
    const FVector2D Q = P-Square.Min;
    for (int32 X=FMath::FloorToInt32((Q.X-Margin)/CellOwn); X<=FMath::FloorToInt32((Q.X+Margin)/CellOwn); ++X)
        for (int32 Y=FMath::FloorToInt32((Q.Y-Margin)/CellOwn); Y<=FMath::FloorToInt32((Q.Y+Margin)/CellOwn); ++Y)
            if (X>=0 && Y>=0 && X<Row && Y<Row && Taken[X*Row+Y]) return true;
    return false;
}

const FLand::FTile* FLand::TileAt(FVector2D P) const
{
    if (!Square.IsInside(P))
    {
        const int32* I = Coarse>0 ? Outer.Find({FMath::FloorToInt32(P.X/Coarse),FMath::FloorToInt32(P.Y/Coarse)}) : nullptr;
        return I ? &Tiles[*I] : nullptr;
    }
    const int32 N = FMath::RoundToInt32(Span/256000), X = FMath::Min(N-1,FMath::FloorToInt32((P.X-Square.Min.X)/256000)), Y = FMath::Min(N-1,FMath::FloorToInt32((P.Y-Square.Min.Y)/256000));
    return Tiles.IsValidIndex(X*N+Y) ? &Tiles[X*N+Y] : nullptr;
}

int32 FLand::FaceAt(const FTile& T,FVector2D P) const
{
    constexpr int32 Row = 32;
    const double Wide = 256/Row;
    if (T.Buckets.IsEmpty())
    {
        T.Buckets.SetNum(Row*Row);
        for (int32 F=0; F<T.Faces.Num()/3; ++F)
        {
            int32 Low[2] = {256,256}, High[2] = {0,0};
            for (int32 K=0; K<3; ++K)
            {
                const int32 V = T.Faces[F*3+K], At[2] = {T.X[V],T.Y[V]};
                for (int32 A=0; A<2; ++A) { Low[A] = FMath::Min(Low[A],At[A]); High[A] = FMath::Max(High[A],At[A]); }
            }
            for (int32 X=Low[0]/int32(Wide); X<=FMath::Min(Row-1,(High[0]-1)/int32(Wide)); ++X)
                for (int32 Y=Low[1]/int32(Wide); Y<=FMath::Min(Row-1,(High[1]-1)/int32(Wide)); ++Y) T.Buckets[X*Row+Y].Add(uint16(F));
        }
    }
    const FVector2D Q = (P-T.Corner)/T.Cell;
    const int32 B = FMath::Clamp(FMath::FloorToInt32(Q.X/Wide),0,Row-1)*Row+FMath::Clamp(FMath::FloorToInt32(Q.Y/Wide),0,Row-1);
    for (const uint16 F : T.Buckets[B])
    {
        const uint16* V = &T.Faces[F*3];
        const FVector2D A(T.X[V[0]],T.Y[V[0]]), C(T.X[V[1]],T.Y[V[1]]), D(T.X[V[2]],T.Y[V[2]]);
        const double U = FVector2D::CrossProduct(C-A,Q-A), W = FVector2D::CrossProduct(D-C,Q-C), S = FVector2D::CrossProduct(A-D,Q-D);
        if ((U>=-1e-6 && W>=-1e-6 && S>=-1e-6) || (U<=1e-6 && W<=1e-6 && S<=1e-6)) return F;
    }
    return INDEX_NONE;
}

double FLand::Height(FVector2D P) const
{
    if (const FLand& There = Of(P); &There!=this) return There.Height(P);
    if (!Ready() || Own(P)) return 0;
    const FTile* T = TileAt(P);
    const int32 F = T ? FaceAt(*T,P) : INDEX_NONE;
    if (F<0) return -Datum;
    const FVector A = T->Point(T->Faces[F*3]), B = T->Point(T->Faces[F*3+1]), C = T->Point(T->Faces[F*3+2]), N = (B-A)^(C-A);
    return FMath::Abs(N.Z)<1e-3 ? A.Z : A.Z-(N.X*(P.X-A.X)+N.Y*(P.Y-A.Y))/N.Z;
}

double FLand::Top(FVector2D P) const
{
    if (const FLand& There = Of(P); &There!=this) return There.Top(P);
    const double Bed = Height(P);
    if (Floor(P)!=Lake) return Bed;
    const FTile* T = TileAt(P);
    if (!T) return Sea();
    // Any corner of the water nearby knows its level.
    double Best = 1e30, Level = Bed;
    const FVector2D Q = (P-T->Corner)/T->Cell;
    for (int32 I=0; I<T->WaterOf.Num(); ++I)
    {
        const int32 V = T->WaterOf[I];
        const double Away = FVector2D::DistSquared(Q,FVector2D(T->X[V],T->Y[V]));
        if (Away<Best) { Best = Away; Level = T->Level[I]; }
    }
    return FMath::Max(Bed,Level);
}

FVector FLand::Slope(FVector2D P) const
{
    constexpr double D = 2000;
    return FVector(Height(P-FVector2D(D,0))-Height(P+FVector2D(D,0)),Height(P-FVector2D(0,D))-Height(P+FVector2D(0,D)),2*D).GetSafeNormal();
}

FTransform FLand::Stand(const FHouse& H) const
{
    return FTransform(FRotator(0,H.Yaw*180./65535,0),FVector(H.X*5.,H.Y*5.,H.Z),FVector(H.Long*.05,H.Wide*.05,H.Tall*.02));
}

const TArray<uint8>& FLand::Plan(FIntPoint Key) const
{
    if (const auto* Known = Plans.Find(Key)) return *Known;
    if (Plans.Num()>60) Plans.Reset();
    constexpr int32 Side = 640;
    auto& Dots = Plans.Add(Key);
    Dots.SetNumZeroed(Side*Side);
    const FVector2D Corner = BoxOf(Key).Min;
    // Everything within a turned rectangle.
    auto Paint = [&](FVector2D Middle,FVector2D Along,double Long,double Wide,uint8 Ink)
    {
        const FVector2D Q = (Middle-Corner)/100;
        const double Reach = (Long+Wide)/200+1;
        for (int32 X=FMath::Max(0,FMath::FloorToInt32(Q.X-Reach)); X<=FMath::Min(Side-1,FMath::CeilToInt32(Q.X+Reach)); ++X)
            for (int32 Y=FMath::Max(0,FMath::FloorToInt32(Q.Y-Reach)); Y<=FMath::Min(Side-1,FMath::CeilToInt32(Q.Y+Reach)); ++Y)
            {
                const FVector2D D(X+.5-Q.X,Y+.5-Q.Y);
                if (FMath::Abs(D|Along)<=Long/200 && FMath::Abs(FVector2D::CrossProduct(Along,D))<=Wide/200) Dots[X*Side+Y] = Ink;
            }
    };
    const FVector2D Middle = BoxOf(Key).GetCenter();
    if (const FTile* T = TileAt(Middle))
        for (int32 X=0; X<Side; X+=4)
            for (int32 Y=0; Y<Side; Y+=4)
            {
                const FVector2D P = Corner+FVector2D(X+2,Y+2)*100;
                const FIntPoint G(FMath::Clamp(FMath::FloorToInt32((P.X-Square.Min.X)/6400),0,GroveSide-1),FMath::Clamp(FMath::FloorToInt32((P.Y-Square.Min.Y)/6400),0,GroveSide-1));
                const uint8 Grove = Groves[G.X*GroveSide+G.Y]&15;
                uint8 Ink = Grove>0 && Grove<5 ? Wood : Open;
                for (int32 A=0; A<4 && Ink; ++A) for (int32 B=0; B<4; ++B) Dots[(X+A)*Side+Y+B] = Ink;
            }
    if (const FTile* T = TileAt(Middle); T && T->WaterFaces.Num())
        for (int32 F=0; F<T->WaterFaces.Num(); F+=3)
        {
            // Water wherever it stands higher than the ground.
            FVector P[3];
            double Deep[3];
            FBox2D Box(ForceInit);
            for (int32 K=0; K<3; ++K)
            {
                const int32 I = T->WaterFaces[F+K];
                P[K] = T->Point(T->WaterOf[I]);
                Deep[K] = T->Level[I]-P[K].Z;
                Box += (FVector2D(P[K])-Corner)/100;
            }
            if (Box.Max.X<0 || Box.Max.Y<0 || Box.Min.X>Side || Box.Min.Y>Side) continue;
            const FVector2D A = (FVector2D(P[0])-Corner)/100, B = (FVector2D(P[1])-Corner)/100, C = (FVector2D(P[2])-Corner)/100;
            const double Whole = FVector2D::CrossProduct(B-A,C-A);
            for (int32 X=FMath::Max(0,FMath::FloorToInt32(Box.Min.X)); X<FMath::Min<double>(Side,Box.Max.X); ++X)
                for (int32 Y=FMath::Max(0,FMath::FloorToInt32(Box.Min.Y)); Y<FMath::Min<double>(Side,Box.Max.Y); ++Y)
                {
                    const FVector2D Q(X+.5,Y+.5);
                    const double U = FVector2D::CrossProduct(B-A,Q-A)/Whole, V = FVector2D::CrossProduct(Q-A,C-A)/Whole;
                    if (U>=0 && V>=0 && U+V<=1 && Deep[0]*(1-U-V)+Deep[1]*V+Deep[2]*U>0) Dots[X*Side+Y] = Lake;
                }
        }
    // Painted lowest first: the verge of one road must not cover another.
    for (const bool Hard_ : {false,true})
        for (int32 X=-1; X<=1; ++X)
            for (int32 Y=-1; Y<=1; ++Y)
                if (const FBlock* Next = Blocks.Find(Key+FIntPoint(X,Y)))
                {
                    if (Hard_) for (const int32 I : Next->Houses)
                    {
                        const FTransform W = Stand(Houses[I]);
                        Paint(FVector2D(W.GetLocation()),FVector2D(W.GetUnitAxis(EAxis::X)),W.GetScale3D().X*100,W.GetScale3D().Y*100,House);
                    }
                    for (const FPiece& Piece : Next->Pieces)
                        for (int32 I=Piece.First; I<Piece.Last; ++I)
                        {
                            const FWay& Way = Roads[Piece.Way];
                            const FVector2D A(Way.Points[I]), B(Way.Points[I+1]);
                            const double Long = (B-A).Size();
                            const FVector2D Along = (B-A)/FMath::Max(Long,1.);
                            const double Wide = Way.Width+(Hard_ ? 0 : 340);
                            const FVector2D Q = ((A+B)/2-Corner)/100;
                            if ((Q-FVector2D(Side*.5)).GetAbsMax()>Side*.5+Long/200+10) continue;
                            // Long pieces in short steps, to leave most dots alone.
                            const int32 Steps = FMath::Max(1,FMath::CeilToInt32(Long/2000));
                            for (int32 K=0; K<Steps; ++K) Paint(FMath::Lerp(A,B,(K+.5)/Steps),Along,Long/Steps+Way.Width*.5,Wide,Hard_ ? Street : Verge);
                        }
                }
    return Dots;
}

FLand::EFloor FLand::Floor(FVector2D P) const
{
    if (const FLand& There = Of(P); &There!=this) return There.Floor(P);
    if (!Square.IsInside(P))
    {
        // The wide land knows only its water.
        const FTile* T = TileAt(P);
        if (!T) return Lake;
        const FVector2D Q = (P-T->Corner)/T->Cell;
        double Best = 9, Level = -1e9;
        for (int32 I=0; I<T->WaterOf.Num(); ++I)
        {
            const double Away = FVector2D::DistSquared(Q,FVector2D(T->X[T->WaterOf[I]],T->Y[T->WaterOf[I]]));
            if (Away<Best) { Best = Away; Level = T->Level[I]; }
        }
        return Level>Height(P) ? Lake : Open;
    }
    const FIntPoint Key = BlockOf(P);
    const FVector2D Q = (P-FVector2D(Key)*Block)/100;
    return EFloor(Plan(Key)[FMath::Clamp(FMath::FloorToInt32(Q.X),0,639)*640+FMath::Clamp(FMath::FloorToInt32(Q.Y),0,639)]);
}

void FLand::Near(FVector2D P,double Reach,TArray<int32>& Found) const
{
    const FIntPoint From = BlockOf(P-Reach), To = BlockOf(P+Reach);
    TSet<int32> Seen;
    for (int32 X=From.X; X<=To.X; ++X)
        for (int32 Y=From.Y; Y<=To.Y; ++Y)
            if (const FBlock* B = Blocks.Find({X,Y})) for (const FPiece& Piece : B->Pieces) Seen.Add(Piece.Way);
    Found = Seen.Array();
}

UStaticMeshComponent* FLand::Show(FSheet& Sheet) const
{
    auto* Mesh = NewObject<UStaticMesh>(Owner.Get());
    Mesh->NeverStream = true;
    Mesh->bSupportRayTracing = false;
    Mesh->SetRenderData(MakeUnique<FStaticMeshRenderData>());
    auto* Data = Mesh->GetRenderData();
    Data->AllocateLODResources(1);
    auto& Lod = Data->LODResources[0];
    const int32 N = Sheet.Points.Num();
    TArray<FStaticMeshBuildVertex> Build;
    Build.SetNumZeroed(N);
    const int32 Maps = Sheet.UVs[0].Num() ? 3 : 1;
    for (int32 I=0; I<N; ++I)
    {
        auto& V = Build[I];
        V.Position = Sheet.Points[I];
        V.TangentZ = Sheet.Normals[I];
        V.TangentX = FVector3f(1,0,0);
        V.TangentY = FVector3f(0,1,0);
        V.Color = FColor::White;
        if (Maps==3) for (int32 K=0; K<3; ++K) V.UVs[K] = Sheet.UVs[K][I];
    }
    Lod.VertexBuffers.PositionVertexBuffer.Init(Build);
    Lod.VertexBuffers.StaticMeshVertexBuffer.SetUseFullPrecisionUVs(true);
    Lod.VertexBuffers.StaticMeshVertexBuffer.Init(Build,Maps);
    Lod.bHasColorVertexData = false;
    TArray<uint32> Indices;
    TArray<FStaticMaterial> Slots;
    for (auto& Part : Sheet.Sections)
    {
        if (Part.Value.IsEmpty()) continue;
        auto& Section = Lod.Sections.AddDefaulted_GetRef();
        Section.MaterialIndex = Slots.Num();
        Section.FirstIndex = Indices.Num();
        Section.NumTriangles = Part.Value.Num()/3;
        Section.MinVertexIndex = 0;
        Section.MaxVertexIndex = N-1;
        Section.bEnableCollision = false;
        Section.bCastShadow = false;
        Indices.Append(Part.Value);
        const FName Slot(*FString::Printf(TEXT("Part%d"),Slots.Num()));
        Slots.Emplace(Part.Key,Slot,Slot);
    }
    Lod.IndexBuffer.SetIndices(Indices,N<65536 ? EIndexBufferStride::Force16Bit : EIndexBufferStride::Force32Bit);
    Mesh->SetStaticMaterials(Slots);
    FBox3f Box(Sheet.Points);
    Data->Bounds = FBoxSphereBounds(FBox(Box));
    Data->ScreenSize[0].Default = 0;
    Mesh->InitResources();
    Mesh->CalculateExtendedBounds();
    auto* Piece = NewObject<UStaticMeshComponent>(Owner.Get());
    Piece->SetupAttachment(Owner->GetRootComponent());
    Piece->SetStaticMesh(Mesh);
    Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Piece->SetCanEverAffectNavigation(false);
    Piece->SetCastShadow(false);
    Piece->bAffectDistanceFieldLighting = false;
    return Piece;
}

void FLand::Build(AActor* InOwner,FWoods& Woods,double Density)
{
    using namespace VehicleMesh;
    Owner = InOwner;
    const double From = FPlatformTime::Seconds();
    auto Bring = [&](const TCHAR* Path) { auto* Look = LoadObject<UMaterialInterface>(nullptr,Path); return Look; };
    auto* Soil = Bring(Ours.IsEmpty() ? TEXT("/Game/Land/M_LandNorth.M_LandNorth") : TEXT("/Game/Land/M_Land.M_Land"));
    auto* Ripples = UMaterialInstanceDynamic::Create(Bring(TEXT("/Game/Environment/M_Water.M_Water")),InOwner);
    Ripples->SetVectorParameterValue(TEXT("Color"),Palette[Water]);
    if (FApp::CanEverRender())
    {
        for (int32 I=0; I<Tiles.Num(); ++I)
        {
            const FTile& T = Tiles[I];
            // Points relative to the corner, for their exactness.
            const FVector Corner(T.Corner,0);
            FSheet Sheet;
            Sheet.Points.Reserve(T.X.Num());
            for (int32 V=0; V<T.X.Num(); ++V)
            {
                Sheet.Points.Emplace(T.X[V]*T.Cell,T.Y[V]*T.Cell,T.Z[V]);
                const double X = T.NX[V]/127., Y = T.NY[V]/127.;
                Sheet.Normals.Emplace(X,Y,FMath::Sqrt(FMath::Max(.05,1-X*X-Y*Y)));
            }
            auto& Faces = Sheet.Sections.Emplace_GetRef(Soil,TArray<uint32>()).Value;
            Faces.Reserve(T.Faces.Num());
            for (uint16 V : T.Faces) Faces.Add(V);
            auto* Piece = Show(Sheet);
            Piece->SetRelativeLocation(Corner);
            Piece->RegisterComponent();
            if (T.WaterFaces.IsEmpty()) continue;
            FSheet Pool;
            for (int32 V=0; V<T.WaterOf.Num(); ++V)
            {
                const int32 P = T.WaterOf[V];
                Pool.Points.Emplace(T.X[P]*T.Cell,T.Y[P]*T.Cell,T.Level[V]);
                Pool.Normals.Emplace(0,0,1);
                Pool.UVs[0].Emplace(0,0);
                Pool.UVs[1].Emplace(T.Reach[V],0);
                Pool.UVs[2].Emplace(1,0);
            }
            auto& Wet = Pool.Sections.Emplace_GetRef(Ripples,TArray<uint32>()).Value;
            for (uint16 V : T.WaterFaces) Wet.Add(V);
            Piece = Show(Pool);
            Piece->SetRelativeLocation(Corner);
            Piece->RegisterComponent();
        }
        // Open sea out to the horizon.
        if (!Ours.IsEmpty())
        {
        FSheet Sea_;
        for (double X : {-3e7,3e7}) for (double Y : {-3e7,3e7})
        {
            Sea_.Points.Emplace(X,Y,Sea()-250);
            Sea_.Normals.Emplace(0,0,1);
            Sea_.UVs[0].Emplace(0,0);
            Sea_.UVs[1].Emplace(255,0);
            Sea_.UVs[2].Emplace(1,0);
        }
        Sea_.Sections.Emplace(Ripples,TArray<uint32>({0,1,2,1,3,2}));
        Show(Sea_)->RegisterComponent();
        }
        // Buildings, a batch for each shape in every tile of four by four blocks.
        TMap<FIntVector,TArray<int32>> Sets;
        for (int32 I=0; I<Houses.Num(); ++I)
        {
            const FIntPoint Key = BlockOf(FVector2D(Houses[I].X,Houses[I].Y)*5);
            Sets.FindOrAdd({FMath::FloorToInt32(Key.X/4.),FMath::FloorToInt32(Key.Y/4.),Houses[I].Gable}).Add(I);
        }
        UStaticMesh* Shapes[] = {LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Land/SM_HouseFlat.SM_HouseFlat")),LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Land/SM_HouseGable.SM_HouseGable"))};
        for (const auto& Set : Sets)
        {
            const bool Gable = Set.Key.Z!=0;
            auto* Group = NewObject<UInstancedStaticMeshComponent>(InOwner);
            Group->SetupAttachment(InOwner->GetRootComponent());
            Group->SetStaticMesh(Shapes[Gable]);
            Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Group->SetCanEverAffectNavigation(false);
            Group->bAffectDistanceFieldLighting = false;
            Group->SetNumCustomDataFloats(3);
            Group->SetCullDistances(Gable ? 900000 : 1900000,Gable ? 1000000 : 2000000);
            TArray<FTransform> Where;
            for (int32 I : Set.Value) Where.Add(Stand(Houses[I]));
            Group->AddInstances(Where,false);
            for (int32 I=0; I<Set.Value.Num(); ++I)
            {
                const FHouse& H = Houses[Set.Value[I]];
                Group->SetCustomData(I,{float(H.Skin),H.Tall*2.f*(Gable ? .66f : .975f),float(GetTypeHash(FIntPoint(H.X,H.Y))%1000)/1000});
            }
            Group->RegisterComponent();
        }
    }
    FRandomStream Dice(6017);
    for (int32 X=0; X<GroveSide; ++X)
        for (int32 Y=0; Y<GroveSide; ++Y)
        {
            const uint8 Kind = Groves[X*GroveSide+Y];
            const float Luck = Dice.FRand(), Turn = Dice.FRandRange(0,360), A = Dice.FRandRange(-.2f,.2f), B = Dice.FRandRange(-.2f,.2f);
            if (!Kind || Luck>Density) continue;
            const bool Sparse = (Kind&15)>4;
            const FVector2D P = Square.Min+FVector2D(X+.5+A,Y+.5+B)*6400;
            Woods.Plant(FVector(P,Height(P)),Turn,.72f+.075f*(Kind>>4),(Kind&15)-(Sparse ? 6 : 1),Dice.RandRange(0,GroveVariants-1),Sparse,Slope(P));
        }
    UE_LOG(LogTemp,Display,TEXT("Land: %d tiles, %d roads, %d buildings, %d groves, %.2f s"),Tiles.Num(),Roads.Num(),Houses.Num(),Woods.Groves(),FPlatformTime::Seconds()-From);
    if (North) North->Build(InOwner,Woods,Density);
}

void FLand::Lay(FBlock& B)
{
    using namespace VehicleMesh;
    B.Shown = true;
    if (!FApp::CanEverRender() || B.Pieces.IsEmpty()) return;
    FSheet Sheet;
    const FVector Middle = Roads[B.Pieces[0].Way].Points[B.Pieces[0].First];
    TArray<uint32> Tarmac, Bank, Paint, Edge;
    auto Put = [&](const FVector& P,const FVector& Out,FVector2D At,FVector2D Half,FVector2D Wear)
    {
        Sheet.Points.Emplace(P-Middle);
        Sheet.Normals.Emplace(Out);
        Sheet.UVs[0].Emplace(At);
        Sheet.UVs[1].Emplace(Half);
        Sheet.UVs[2].Emplace(Wear);
        return uint32(Sheet.Points.Num()-1);
    };
    auto Join = [](TArray<uint32>& To,uint32 A,uint32 B_,uint32 C,uint32 D) { To.Append({A,C,B_,B_,C,D}); };
    for (const FPiece& Piece : B.Pieces)
    {
        const FWay& Way = Roads[Piece.Way];
        const auto& P = Way.Points;
        double Metres = 1;
        for (int32 I=1; I<=Piece.First; ++I) Metres += FVector::Dist(P[I],P[I-1])/100;
        double Whole = Metres;
        for (int32 I=Piece.First+1; I<P.Num(); ++I) Whole += FVector::Dist(P[I],P[I-1])/100;
        const double Half = Way.Width/2;
        uint32 Last[8] = {};
        FVector Before = FVector::ZeroVector, BeforeR = FVector::ZeroVector;
        double BeforeM = 0;
        for (int32 I=Piece.First; I<=Piece.Last; ++I)
        {
            const FVector T = (P[FMath::Min(I+1,P.Num()-1)]-P[FMath::Max(I-1,0)]).GetSafeNormal2D(), R(-T.Y,T.X,0);
            // Mitred, so that the road keeps its width in the bends.
            const FVector One = I>0 ? (P[I]-P[I-1]).GetSafeNormal2D() : T;
            const double Mitre = 1/FMath::Max(.5,FMath::Abs(One|T)), Wide = Half*Mitre;
            if (I>Piece.First) Metres += FVector::Dist(P[I],P[I-1])/100;
            const FVector2D Size(Half/100,0), Wear(Way.Grade<Residential ? VehicleMesh::Road : Street,0);
            uint32 Now[8];
            for (int32 S=0; S<2; ++S)
            {
                const double Side = S ? 1 : -1;
                Now[S] = Put(P[I]+R*Side*Wide,FVector::UpVector,{Side*Half/100,Metres},Size,Wear);
                // The bank: gravel, then a slope that ends below the ground beside it.
                const double Out = Half+70, Foot = Half+(Way.Bridge ? 75 : 260);
                Now[2+S] = Put(P[I]+R*Side*(Wide-15)+FVector(0,0,-1),FVector::UpVector,{Side*(Half-15)/100,Metres},{(Half+170)/100,0},Wear);
                Now[4+S] = Put(P[I]+R*Side*Out*Mitre+FVector(0,0,-5),(FVector::UpVector+R*Side*.3).GetSafeNormal(),{Side*Out/100,Metres},{(Half+170)/100,0},Wear);
                Now[6+S] = Put(P[I]+R*Side*Foot*Mitre+FVector(0,0,Way.Bridge ? -130 : -135),(FVector::UpVector+R*Side*(Way.Bridge ? 4 : .7)).GetSafeNormal(),{Side*Foot/100,Metres},{(Half+170)/100,0},Wear);
            }
            if (I>Piece.First)
            {
                Join(Tarmac,Last[0],Last[1],Now[0],Now[1]);
                for (int32 S=0; S<2; ++S)
                    for (int32 K : {2,4})
                        if (S) Join(Bank,Last[K+S],Last[K+2+S],Now[K+S],Now[K+2+S]);
                        else Join(Bank,Last[K+2+S],Last[K+S],Now[K+2+S],Now[K+S]);
                if (Way.Bridge)
                {
                    // The deck from below.
                    Join(Edge,Last[7],Last[6],Now[7],Now[6]);
                }
                // Lines, clear of the junctions at its ends.
                auto Line = [&](double Side,double From,double To,double Thick)
                {
                    const double Start = Way.Meets[0] ? 10 : 0, Stop = Whole-(Way.Meets[1] ? 10 : 0), Long = Metres-BeforeM;
                    From = FMath::Max(From,Start); To = FMath::Min(To,Stop);
                    if (To-From<.3 || Long<.01) return;
                    uint32 V[4];
                    for (int32 K=0; K<2; ++K)
                    {
                        const double At = (K ? To : From), A = (At-BeforeM)/Long;
                        const FVector C = FMath::Lerp(Before,P[I],A)+FVector(0,0,1.6), Right = FMath::Lerp(BeforeR,R,A).GetSafeNormal2D();
                        for (int32 S=0; S<2; ++S)
                        {
                            const double X = Side+(S ? .5 : -.5)*Thick;
                            V[K*2+S] = Put(C+Right*X,FVector::UpVector,{X/100,At},Size,Wear);
                        }
                    }
                    Join(Paint,V[0],V[1],V[2],V[3]);
                };
                if (Way.Grade<=Tertiary && Way.Width>=600)
                {
                    if (Way.Grade<=Secondary) for (double S : {-1.,1.}) Line(S*(Half-35),BeforeM,Metres,12);
                    // Three metres of line and nine of gap.
                    if (!Way.OneWay || Way.Width>=800)
                        for (double D=FMath::FloorToDouble(BeforeM/12)*12; D<Metres; D+=12) Line(0,FMath::Max(D,BeforeM),FMath::Min(D+3,Metres),11);
                }
            }
            FMemory::Memcpy(Last,Now,sizeof(Last));
            Before = P[I]; BeforeR = R; BeforeM = Metres;
        }
    }
    auto Look = [&](const TCHAR* Path) { return LoadObject<UMaterialInterface>(nullptr,Path); };
    if (!Tar.IsValid() || !Stripe.IsValid())
    {
        auto* Asphalt_ = UMaterialInstanceDynamic::Create(Look(TEXT("/Game/Environment/M_Pavement.M_Pavement")),Owner.Get());
        Asphalt_->SetVectorParameterValue(TEXT("Color"),Palette[Asphalt]);
        auto* Lines = UMaterialInstanceDynamic::Create(Look(TEXT("/Game/Environment/M_Marking.M_Marking")),Owner.Get());
        Lines->SetVectorParameterValue(TEXT("Paint"),Palette[White]);
        Lines->SetVectorParameterValue(TEXT("Color"),Palette[Asphalt]);
        Tar = Asphalt_;
        Stripe = Lines;
    }
    Bank.Append(Edge);
    Sheet.Sections.Emplace(Tar.Get(),MoveTemp(Tarmac));
    Sheet.Sections.Emplace(Look(TEXT("/Game/Environment/M_Verge.M_Verge")),MoveTemp(Bank));
    Sheet.Sections.Emplace(Stripe.Get(),MoveTemp(Paint));
    auto* Piece = Show(Sheet);
    Piece->SetRelativeLocation(Middle);
    Piece->RegisterComponent();
    B.Drawn.Add(Piece);
    ++Laid;
}

void FLand::Harden(FBlock& B,FIntPoint Key)
{
    B.Touchable = true;
    if (B.Pieces.Num())
    {
        TArray<FVector> Points, Normals;
        TArray<int32> Faces;
        for (const FPiece& Piece : B.Pieces)
        {
            const FWay& Way = Roads[Piece.Way];
            const auto& P = Way.Points;
            for (int32 I=Piece.First; I<=Piece.Last; ++I)
            {
                const FVector T = (P[FMath::Min(I+1,P.Num()-1)]-P[FMath::Max(I-1,0)]).GetSafeNormal2D(), R(-T.Y,T.X,0);
                const int32 V = Points.Num();
                // With its banks, so that a wheel can climb back on.
                Points.Append({P[I]-R*(Way.Width/2+260)-FVector(0,0,Way.Bridge ? 5 : 135),P[I]-R*(Way.Width/2+60)-FVector(0,0,4),P[I]+R*(Way.Width/2+60)-FVector(0,0,4),P[I]+R*(Way.Width/2+260)-FVector(0,0,Way.Bridge ? 5 : 135),P[I]});
                for (int32 K=0; K<5; ++K) Normals.Add(FVector::UpVector);
                if (I==Piece.First) continue;
                const int32 Order[] = {0,1,4,2,3};
                for (int32 K=0; K<4; ++K)
                {
                    const int32 A = V-5+Order[K], B_ = V-5+Order[K+1], C = V+Order[K], D = V+Order[K+1];
                    Faces.Append({A,C,B_,B_,C,D});
                }
            }
        }
        auto* Road_ = NewObject<UTrackFloor>(Owner.Get());
        Road_->SetupAttachment(Owner->GetRootComponent());
        Road_->bUseComplexAsSimpleCollision = true;
        Road_->bUseAsyncCooking = false;
        Road_->Fingerprint = FString::Printf(TEXT("Road%d_%d_%08x"),Key.X,Key.Y,FCrc::MemCrc32(Points.GetData(),Points.Num()*sizeof(FVector)));
        Road_->SetCollisionProfileName(TEXT("BlockAllDynamic"));
        Road_->SetHiddenInGame(true);
        Road_->RegisterComponent();
        Road_->CreateMeshSection(0,Points,Faces,Normals,{},{},{},true);
        B.Solid.Add(Road_);
    }
    if (B.Houses.IsEmpty()) return;
    auto* Walls = NewObject<UInstancedStaticMeshComponent>(Owner.Get());
    Walls->SetupAttachment(Owner->GetRootComponent());
    Walls->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
    Walls->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Walls->SetHiddenInGame(true);
    TArray<FTransform> Where;
    for (int32 I : B.Houses)
    {
        FTransform W = Stand(Houses[I]);
        W.AddToTranslation(FVector(0,0,W.GetScale3D().Z*50));
        Where.Add(W);
    }
    Walls->AddInstances(Where,false);
    Walls->RegisterComponent();
    B.Solid.Add(Walls);
}

void FLand::HardenTile(FTile& T,bool Now)
{
    TArray<FVector> Points, Normals;
    TArray<int32> Faces;
    for (int32 I=0; I<T.X.Num(); ++I) Points.Add(T.Point(I)-FVector(T.Corner,0));
    Normals.Init(FVector::UpVector,Points.Num());
    for (uint16 I : T.Faces) Faces.Add(I);
    auto* Ground = NewObject<UTrackFloor>(Owner.Get());
    Ground->SetupAttachment(Owner->GetRootComponent());
    Ground->SetRelativeLocation(FVector(T.Corner,0));
    Ground->bUseComplexAsSimpleCollision = true;
    Ground->bUseAsyncCooking = !Now;
    Ground->Fingerprint = FString::Printf(TEXT("Land%.0f_%.0f_%08x"),T.Corner.X,T.Corner.Y,FCrc::MemCrc32(T.Z.GetData(),T.Z.Num()*2,FCrc::MemCrc32(T.Faces.GetData(),T.Faces.Num()*2)));
    Ground->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Ground->SetHiddenInGame(true);
    Ground->RegisterComponent();
    Ground->CreateMeshSection(0,Points,Faces,Normals,{},{},{},true);
    T.Solid = Ground;
    ++Hard;
}

void FLand::Stream(FVector Eye,TConstArrayView<FVector> Solid)
{
    if (!Ready() || !Owner.IsValid()) return;
    if (North) North->Stream(Eye,Solid);
    const bool Jumped = FVector::Dist2D(Eye,LastEye)>30000;
    LastEye = Eye;
    // Solid ground first: whoever outruns it falls.
    for (FTile& T : Tiles)
    {
        const FBox2D Box(T.Corner,T.Corner+FVector2D(T.Wide));
        double Away = 1e30;
        for (const FVector& P : Solid) Away = FMath::Min(Away,Box.ComputeSquaredDistanceToPoint(FVector2D(P)));
        if (!T.Solid.IsValid() && Away<FMath::Square(TouchTile)) HardenTile(T,Away<FMath::Square(3000.));
        else if (T.Solid.IsValid() && Away>FMath::Square(UntouchTile)) { T.Solid->DestroyComponent(); T.Solid.Reset(); --Hard; }
    }
    auto Clear = [](TArray<TWeakObjectPtr<UPrimitiveComponent>>& List)
    {
        for (auto& Piece : List) if (Piece.IsValid()) Piece->DestroyComponent();
        List.Reset();
    };
    FBlock* Next = nullptr;
    double Nearest = FMath::Square(DrawReach);
    for (auto& Pair : Blocks)
    {
        FBlock& B = Pair.Value;
        const FBox2D Box = BoxOf(Pair.Key);
        double Away = 1e30;
        for (const FVector& P : Solid) Away = FMath::Min(Away,Box.ComputeSquaredDistanceToPoint(FVector2D(P)));
        if (!B.Touchable && Away<FMath::Square(TouchReach)) Harden(B,Pair.Key);
        else if (B.Touchable && Away>FMath::Square(Untouch)) { Clear(B.Solid); B.Touchable = false; }
        const double Seen = Box.ComputeSquaredDistanceToPoint(FVector2D(Eye))+FMath::Square(Eye.Z);
        if (B.Shown)
        {
            if (Seen<FMath::Square(Undraw)) continue;
            Laid -= B.Drawn.Num();
            Clear(B.Drawn);
            B.Shown = false;
        }
        else if (Jumped && Seen<FMath::Square(150000.)) Lay(B);
        else if (Seen<Nearest) { Nearest = Seen; Next = &B; }
    }
    if (Next) Lay(*Next);
}
