#include "WorldMap.h"
#include "Airfields.h"
#include "Airliner.h"
#include "Helsinki.h"
#include "Land.h"
#include "Engine/Texture2D.h"
#include "HelsinkiTraffic.h"
#include "Race.h"
#include "CareerJob.h"
#include "SimGameMode.h"
#include "Skyline.h"
#include "VehicleMesh.h"
#include "CanvasItem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetRenderingLibrary.h"

namespace
{
    constexpr double CellSize = 40000;
    constexpr double Limit = 2500000;
    FLinearColor Tone(uint8 R,uint8 G,uint8 B,uint8 A=255)
    {
        FLinearColor Result = FLinearColor::FromSRGBColor(FColor(R,G,B));
        Result.A = A/255.f;
        return Result;
    }
    FIntPoint Cell(FVector2D P) { return {FMath::FloorToInt32(P.X/CellSize),FMath::FloorToInt32(P.Y/CellSize)}; }
    bool Holds(FVector2D A,FVector2D B,FVector2D C,FVector2D P)
    {
        const double U = FVector2D::CrossProduct(B-A,P-A), V = FVector2D::CrossProduct(C-B,P-B), W = FVector2D::CrossProduct(A-C,P-C);
        return (U>=0 && V>=0 && W>=0) || (U<=0 && V<=0 && W<=0);
    }
    void Fill(UCanvas& Canvas,TArray<FCanvasUVTri>& Triangles,ESimpleElementBlendMode Blend=SE_BLEND_Opaque)
    {
        if (Triangles.IsEmpty()) return;
        FCanvasTriangleItem Item(Triangles,GWhiteTexture);
        Item.BlendMode = Blend;
        Canvas.DrawItem(Item);
        Triangles.Reset();
    }
    void Corner(TArray<FCanvasUVTri>& Triangles,FVector2D A,FVector2D B,FVector2D C,const FLinearColor& Ink)
    {
        FCanvasUVTri& T = Triangles.AddDefaulted_GetRef();
        T.V0_Pos = A; T.V1_Pos = B; T.V2_Pos = C;
        T.V0_Color = T.V1_Color = T.V2_Color = Ink;
    }
}

FVector2D FWorldMap::FView::Project(FVector2D P) const
{
    double Sin,Cos;
    FMath::SinCos(&Sin,&Cos,FMath::DegreesToRadians(Yaw));
    const FVector2D D = (P-Centre)/Scale;
    return Screen.GetCenter()+FVector2D(D.Y*Cos-D.X*Sin,-D.X*Cos-D.Y*Sin);
}

FVector2D FWorldMap::FView::Ground(FVector2D Pixel) const
{
    double Sin,Cos;
    FMath::SinCos(&Sin,&Cos,FMath::DegreesToRadians(Yaw));
    const FVector2D D = (Pixel-Screen.GetCenter())*Scale;
    return Centre+FVector2D(-D.X*Sin-D.Y*Cos,D.X*Cos-D.Y*Sin);
}

void FWorldMap::Add(ELayer Layer,FVector2D A,FVector2D B,FVector2D C)
{
    if (FMath::Abs(FVector2D::CrossProduct(B-A,C-A))<1) return;
    const int32 Index = Shapes[Layer].Num()/3;
    Shapes[Layer].Append({A,B,C});
    Tiles[Layer].Reset();
    const FBox2D Box({A,B,C});
    const FIntPoint From = Cell(Box.Min), To = Cell(Box.Max);
    for (int32 X=From.X; X<=To.X; ++X)
        for (int32 Y=From.Y; Y<=To.Y; ++Y) Cells[Layer].FindOrAdd({X,Y}).Add(Index);
}

void FWorldMap::AddTerrain(const UProceduralMeshComponent& Mesh,const FRaceTrack* Circuit)
{
    using namespace VehicleMesh;
    const TPair<EPaint,ELayer> Kinds[] = {{EPaint::Field,Field},{EPaint::Meadow,Meadow},{EPaint::Water,Water},
        {EPaint::Concrete,Concrete},{EPaint::Verge,Soil},{EPaint::Asphalt,Asphalt},{EPaint::White,Paint},{EPaint::Red,Paint}};
    constexpr double Patch = 400;
    for (const auto& Kind : Kinds)
    {
        const FProcMeshSection* Section = const_cast<UProceduralMeshComponent&>(Mesh).GetProcMeshSection(Kind.Key);
        // Red is kerbs on the circuit and only details elsewhere.
        if (!Section || (Kind.Key==EPaint::Red && !Circuit)) continue;
        TMap<int32,TArray<int32>> Rows;
        for (int32 I=0; I+2<Section->ProcIndexBuffer.Num(); I+=3)
        {
            const auto& First = Section->ProcVertexBuffer[Section->ProcIndexBuffer[I]];
            // Sails and signs share the paint but stand up.
            if (First.Normal.Z<.5) continue;
            const FVector2D A(First.Position), B(Section->ProcVertexBuffer[Section->ProcIndexBuffer[I+1]].Position),
                C(Section->ProcVertexBuffer[Section->ProcIndexBuffer[I+2]].Position);
            if (Circuit && Kind.Value==Asphalt)
            {
                // The ribbon below covers the lap itself.
                const auto Place = Circuit->Locate(FVector((A+B+C)/3,0));
                if (Place.Away<Place.Half+40) continue;
            }
            if (!Circuit || Kind.Value!=Field) { Add(Kind.Value,A,B,C); continue; }
            const FBox2D Box({A,B,C});
            for (int32 X=FMath::CeilToInt32(Box.Min.X/Patch-.5); (X+.5)*Patch<=Box.Max.X; ++X)
                for (int32 Y=FMath::CeilToInt32(Box.Min.Y/Patch-.5); (Y+.5)*Patch<=Box.Max.Y; ++Y)
                    if (Holds(A,B,C,FVector2D(X+.5,Y+.5)*Patch)) Rows.FindOrAdd(X).AddUnique(Y);
        }
        // Runs of patches along a row, stretched over the following rows that repeat them.
        TMap<FIntPoint,FIntPoint> Growing;      // run to its first and last row
        auto Finish = [&](FIntPoint Run,FIntPoint Span)
        {
            const FVector2D From(Span.X*Patch,Run.X*Patch), To((Span.Y+1)*Patch,(Run.Y+1)*Patch);
            Add(Kind.Value,From,{To.X,From.Y},To);
            Add(Kind.Value,From,To,{From.X,To.Y});
        };
        TArray<int32> Order;
        Rows.GetKeys(Order);
        Order.Sort();
        for (int32 X : Order)
        {
            auto& Row = Rows[X];
            Row.Sort();
            TMap<FIntPoint,FIntPoint> Next;
            for (int32 I=0; I<Row.Num();)
            {
                int32 End = I;
                while (End+1<Row.Num() && Row[End+1]==Row[End]+1) ++End;
                const FIntPoint Run(Row[I],Row[End]);
                const FIntPoint* Before = Growing.Find(Run);
                Next.Add(Run,Before && Before->Y==X-1 ? FIntPoint(Before->X,X) : FIntPoint(X,X));
                if (Before && Before->Y==X-1) Growing.Remove(Run);
                I = End+1;
            }
            for (const auto& Done : Growing) Finish(Done.Key,Done.Value);
            Growing = MoveTemp(Next);
        }
        for (const auto& Done : Growing) Finish(Done.Key,Done.Value);
    }
    if (!Circuit) return;
    const int32 N = Circuit->Path.Num(), Quads = N/4;
    auto Edge = [&](int32 Quad,double Side)
    {
        const int32 K = (Quad%Quads)*N/Quads;
        const FVector2D Along = FVector2D(Circuit->Path[(K+3)%N]-Circuit->Path[(K-3+N)%N]).GetSafeNormal();
        return FVector2D(Circuit->Path[K])+FVector2D(-Along.Y,Along.X)*Side*Circuit->Half[K];
    };
    for (int32 I=0; I<Quads; ++I)
    {
        Add(Asphalt,Edge(I,-1),Edge(I,1),Edge(I+1,1));
        Add(Asphalt,Edge(I,-1),Edge(I+1,1),Edge(I+1,-1));
    }
}

void FWorldMap::AddBuildings(const UInstancedStaticMeshComponent& Boxes)
{
    if (!Boxes.GetStaticMesh()) return;
    const FBox Shape = Boxes.GetStaticMesh()->GetBoundingBox();
    for (int32 I=0; I<Boxes.GetInstanceCount(); ++I)
    {
        FTransform Where;
        Boxes.GetInstanceTransform(I,Where);
        const FVector Size = Shape.GetSize()*Where.GetScale3D();
        // Only the bodies of buildings: broad, tall and standing on the ground.
        if (Size.X<450 || Size.Y<450 || Size.Z<250 || Where.GetLocation().Z>Size.Z*.5+400) continue;
        auto At = [&](double X,double Y)
        {
            return FVector2D(Where.TransformPosition(FVector(X>0 ? Shape.Max.X : Shape.Min.X,Y>0 ? Shape.Max.Y : Shape.Min.Y,0)));
        };
        Add(Building,At(-1,-1),At(1,-1),At(1,1));
        Add(Building,At(-1,-1),At(1,1),At(-1,1));
    }
}

void FWorldMap::AddBuilding(FVector2D Centre,FVector2D Size)
{
    const FVector2D X(Size.X/2,0), Y(0,Size.Y/2);
    Add(Building,Centre-X-Y,Centre+X-Y,Centre+X+Y);
    Add(Building,Centre-X-Y,Centre+X+Y,Centre-X+Y);
}

void FWorldMap::AddPaving(FVector2D Centre,FVector2D Size)
{
    const FVector2D X(Size.X/2,0), Y(0,Size.Y/2);
    Add(Asphalt,Centre-X-Y,Centre+X-Y,Centre+X+Y);
    Add(Asphalt,Centre-X-Y,Centre+X+Y,Centre-X+Y);
}

void FWorldMap::AddForest(FVector2D Centre,FVector2D Radius)
{
    constexpr int32 Sides = 18;
    auto Rim = [&](int32 I)
    {
        const double A = 2*UE_DOUBLE_PI*(I%Sides)/Sides;
        return Centre+Radius*FVector2D(FMath::Cos(A),FMath::Sin(A));
    };
    for (int32 I=0; I<Sides; ++I) Add(Forest,Centre,Rim(I),Rim(I+1));
}

void FWorldMap::AddRoad(const TArray<FVector>& Path,double Width,bool Loop)
{
    FRoad& Road = Roads.AddDefaulted_GetRef();
    Road.Width = Width;
    for (const FVector& P : Path) Road.Points.Emplace(P);
    if (Loop && Path.Num()) Road.Points.Emplace(Path[0]);
}

bool FWorldMap::Covers(ELayer Layer,FVector2D P) const
{
    if (!Land || !Land->Beyond(P)) return Drawn(Layer,P);
    // Out there only another airfield has surfaces of its own.
    if (Land->North && Land->North->Beyond(P) && Layer!=Forest && Layer!=Water && Drawn(Layer,P)) return true;
    switch (Land->Floor(P))
        {
        case FLand::Wood: return Layer==Forest;
        case FLand::Lake: return Layer==Water;
        case FLand::Street: return Layer==Asphalt;
        case FLand::House: return Layer==Building;
        case FLand::Verge: return Layer==Soil;
        default: return false;
        }
}

bool FWorldMap::Drawn(ELayer Layer,FVector2D P) const
{
    constexpr double Tile = 1000;
    static_assert(int64(CellSize)%int64(Tile)==0);
    const FIntPoint Key(FMath::FloorToInt32(P.X/Tile),FMath::FloorToInt32(P.Y/Tile));
    auto& Known = Tiles[Layer];
    const auto* Nearby = Known.Find(Key);
    if (!Nearby)
    {
        if (Known.Num()>20000) Known.Reset();
        auto& Fresh = Known.Add(Key);
        const FBox2D Area(FVector2D(Key)*Tile,(FVector2D(Key)+1)*Tile);
        if (const auto* Large = Cells[Layer].Find(Cell(P)))
            for (int32 I : *Large)
            {
                const FVector2D* T = &Shapes[Layer][I*3];
                if (FBox2D({T[0],T[1],T[2]}).Intersect(Area)) Fresh.Add(I);
            }
        Nearby = &Fresh;
    }
    return Nearby->ContainsByPredicate([&](int32 I)
    {
        const FVector2D* T = &Shapes[Layer][I*3];
        return Holds(T[0],T[1],T[2],P);
    });
}

void FWorldMap::Zoom(double Steps,FVector2D At)
{
    const double Whole = 26000*720/FMath::Max(200.,Big.Screen.GetSize().Y);
    const FVector2D Before = Big.Ground(At);
    Big.Scale = FMath::Clamp(Big.Scale*FMath::Pow(1.25,-Steps),12.,Whole);
    // Following keeps the player in the middle instead.
    if (!Follow) Big.Centre += Before-Big.Ground(At);
}

void FWorldMap::Pan(FVector2D Pixels)
{
    Follow = false;
    Big.Centre = Big.Ground(Big.Screen.GetCenter()-Pixels);
    const bool Far = Land && Land->North;
    Big.Centre.X = FMath::Clamp(Big.Centre.X,-Limit,Far ? 13800000. : Limit*.55);
    Big.Centre.Y = FMath::Clamp(Big.Centre.Y,Far ? -9500000. : -Limit*.55,Limit);
}

void FWorldMap::Show(UWorld& World,UCanvas& Canvas,FCache& Cache,const FView& View)
{
    const FVector2D Size = View.Screen.GetSize();
    const FVector2D Corners[] = {View.Screen.Min,FVector2D(View.Screen.Max.X,View.Screen.Min.Y),View.Screen.Max,
        FVector2D(View.Screen.Min.X,View.Screen.Max.Y)};
    // The view's own shape when north stays up, its circle when it turns.
    const FVector2D Reach_ = (View.Yaw==0 ? Size : FVector2D(Size.Size()))*View.Scale/2;
    bool Fits = Cache.Image.IsValid() && Cache.View.Scale<View.Scale*.95 && Cache.View.Scale>View.Scale*.22;
    if (Fits)
    {
        const FVector2D Half = Cache.View.Screen.GetSize()*Cache.View.Scale/2;
        const FVector2D Off = (View.Centre-Cache.View.Centre).GetAbs();
        Fits = Off.Y+Reach_.X<=Half.X && Off.X+Reach_.Y<=Half.Y;
    }
    if (!Fits)
    {
        // Half as much again on every side, at about two texels to a pixel for smooth edges.
        const FVector2D Area = Reach_*3;
        Cache.View.Centre = View.Centre;
        Cache.View.Scale = FMath::Max(View.Scale/2,Area.GetMax()/4096);
        Cache.View.Screen = FBox2D(FVector2D::ZeroVector,FVector2D(FMath::RoundToDouble(Area.X/Cache.View.Scale),FMath::RoundToDouble(Area.Y/Cache.View.Scale)));
        Render(World,Cache);
    }
    if (!Cache.Image.IsValid()) return;
    FVector2D At[4];
    for (int32 I=0; I<4; ++I) At[I] = Cache.View.Project(View.Ground(Corners[I]))/Cache.View.Screen.GetSize();
    for (int32 I : {1,2})
    {
        FCanvasTriangleItem Item(Corners[0],Corners[I],Corners[I+1],At[0],At[I],At[I+1],Cache.Image->GetResource());
        Item.BlendMode = SE_BLEND_Opaque;
        Canvas.DrawItem(Item);
    }
}

void FWorldMap::Render(UWorld& World,FCache& Cache)
{
    const double Started = FPlatformTime::Seconds();
    ++Drawings;
    const FView& View = Cache.View;
    const FVector2D Pixels = View.Screen.GetSize();
    auto& Image = Cache.Image;
    const int32 W = FMath::RoundToInt(Pixels.X), H = FMath::RoundToInt(Pixels.Y);
    if (!Image.IsValid())
    {
        // Outside the world, which must be free to go when a new game starts.
        Image.Reset(NewObject<UTextureRenderTarget2D>(GetTransientPackage()));
        Image->RenderTargetFormat = RTF_RGBA8;
        Image->InitAutoFormat(W,H);
        Image->UpdateResourceImmediate(true);
    }
    else if (Image->SizeX!=W || Image->SizeY!=H) Image->ResizeTarget(W,H);

    UCanvas* Canvas = nullptr;
    FVector2D Size;
    FDrawToRenderTargetContext Context;
    UKismetRenderingLibrary::BeginDrawCanvasToRenderTarget(&World,Image.Get(),Canvas,Size,Context);
    if (!Canvas) return;
    FCanvasTileItem Ground(FVector2D::ZeroVector,Pixels,Tone(43,56,46));
    Ground.BlendMode = SE_BLEND_Opaque;
    Canvas->DrawItem(Ground);

    if (Land && Land->Ready())
    {
        // The satellite's picture, dimmed, with the game's own ground cut out of it.
        struct FSheet_ { const TCHAR* Name; FVector2D From; double Side; };
        for (const FSheet_& Sheet : {FSheet_{TEXT("/Game/Land/T_LandFar.T_LandFar"),{0,-12000000},16384000},FSheet_{TEXT("/Game/Land/T_LandPirkkala.T_LandPirkkala"),{11424000,-7636000},2048000},FSheet_{TEXT("/Game/Land/T_LandWide.T_LandWide"),{-4648000,-3448000},8192000},FSheet_{TEXT("/Game/Land/T_LandPhoto.T_LandPhoto"),{-2600000,-1400000},4096000}})
            if (auto* Picture = LoadObject<UTexture2D>(nullptr,Sheet.Name); Picture && Picture->GetResource())
            {
                const FVector2D UV[] = {{0,0},{1,0},{1,1},{0,1}};
                for (int32 I : {1,2})
                {
                    FCanvasTriangleItem Item(View.Project(Sheet.From),View.Project(Sheet.From+UV[I]*Sheet.Side),View.Project(Sheet.From+UV[I+1]*Sheet.Side),UV[0],UV[I],UV[I+1],Picture->GetResource());
                    Item.SetColor(FLinearColor(.42f,.46f,.50f));
                    Item.BlendMode = SE_BLEND_Opaque;
                    Canvas->DrawItem(Item);
                }
            }
        TArray<FCanvasUVTri> Cut;
        for (const FBox2D& Box : Land->OwnGround())
        {
            const FVector2D A = View.Project(Box.Min), B = View.Project({Box.Max.X,Box.Min.Y}), C = View.Project(Box.Max), D = View.Project({Box.Min.X,Box.Max.Y});
            Corner(Cut,A,B,C,Tone(43,56,46));
            Corner(Cut,A,C,D,Tone(43,56,46));
        }
        Fill(*Canvas,Cut);
        // Roads down to those that would be a blur at this scale.
        const int32 Least = View.Scale>4500 ? FLand::Trunk : View.Scale>2200 ? FLand::Primary : View.Scale>1100 ? FLand::Secondary : View.Scale>520 ? FLand::Tertiary : FLand::Residential;
        const FBox2D Whole(View.Centre-View.Scale*Pixels.Size()/2,View.Centre+View.Scale*Pixels.Size()/2);
        for (const FLand* Part : {Land,static_cast<const FLand*>(Land->North.Get())})
        for (int32 Grade=Least; Part && Grade>=0; --Grade)
        {
            const FLinearColor Ink = Grade<=FLand::Trunk ? Tone(176,160,118) : Grade<=FLand::Secondary ? Tone(134,142,152) : Tone(98,106,114);
            for (const FLand::FWay& Way : Part->Ways())
            {
                if (Way.Grade!=Grade || !Way.Bounds.Intersect(Whole)) continue;
                const double Half = FMath::Max(Way.Width/View.Scale,Grade<=FLand::Trunk ? 2.4 : Grade<=FLand::Secondary ? 1.8 : 1.3)/2;
                FVector2D A = View.Project(FVector2D(Way.Points[0]));
                for (int32 I=1; I<Way.Points.Num(); ++I)
                {
                    const FVector2D B = View.Project(FVector2D(Way.Points[I]));
                    if (FVector2D::Distance(A,B)<4 && I+1<Way.Points.Num()) continue;
                    const FVector2D Along = (B-A).GetSafeNormal(), Side = FVector2D(-Along.Y,Along.X)*Half, P = A-Along*Half*.5, Q = B+Along*Half*.5;
                    Corner(Cut,P-Side,P+Side,Q+Side,Ink);
                    Corner(Cut,P-Side,Q+Side,Q-Side,Ink);
                    A = B;
                }
            }
            Fill(*Canvas,Cut);
        }
    }
    const FLinearColor Inks[Layers] = {Tone(52,66,50),Tone(70,80,54),Tone(30,43,36),Tone(28,68,98),Tone(84,91,99),
        Tone(84,91,99),Tone(134,142,152),Tone(124,112,100),Tone(214,220,227)};
    const double Around = View.Scale*Pixels.Size()/2;
    const FBox2D Seen(View.Centre-Around,View.Centre+Around);
    const FIntPoint From = Cell(Seen.Min), To = Cell(Seen.Max);
    const bool Far = (To.X-From.X+1)*(To.Y-From.Y+1)>64;
    TArray<FCanvasUVTri> Triangles;
    for (int32 Layer=0; Layer<Layers; ++Layer)
    {
        if (Layer==Paint && View.Scale>50) continue;
        const auto& Corners = Shapes[Layer];
        auto Triangle = [&](int32 I)
        {
            const FBox2D Box(&Corners[I*3],3);
            if (!Box.Intersect(Seen) || Box.GetSize().GetMax()<.7*View.Scale) return;
            Corner(Triangles,View.Project(Corners[I*3]),View.Project(Corners[I*3+1]),View.Project(Corners[I*3+2]),Inks[Layer]);
        };
        if (Far) for (int32 I=0; I<Corners.Num()/3; ++I) Triangle(I);
        else
        {
            TSet<int32> Drawn;
            for (int32 X=From.X; X<=To.X; ++X)
                for (int32 Y=From.Y; Y<=To.Y; ++Y)
                    if (const auto* Nearby = Cells[Layer].Find({X,Y}))
                        for (int32 I : *Nearby)
                        {
                            bool Again;
                            Drawn.Add(I,&Again);
                            if (!Again) Triangle(I);
                        }
        }
        // From far away the roads themselves are thinner than a pixel.
        if (Layer==Asphalt)
            for (const FRoad& Road : Roads)
            {
                const double Half = FMath::Max(Road.Width/View.Scale,4.)/2;
                if (Half>2 && !Far && Road.Width/View.Scale>8) continue;
                FVector2D A = View.Project(Road.Points[0]);
                for (int32 I=1; I<Road.Points.Num(); ++I)
                {
                    const FVector2D B = View.Project(Road.Points[I]);
                    if (FVector2D::Distance(A,B)<5 && I+1<Road.Points.Num()) continue;
                    const FVector2D Along = (B-A).GetSafeNormal(), Side = FVector2D(-Along.Y,Along.X)*Half;
                    const FVector2D P = A-Along*Half*.5, Q = B+Along*Half*.5;
                    Corner(Triangles,P-Side,P+Side,Q+Side,Inks[Asphalt]);
                    Corner(Triangles,P-Side,Q+Side,Q-Side,Inks[Asphalt]);
                    A = B;
                }
            }
        Fill(*Canvas,Triangles);
    }
    UKismetRenderingLibrary::EndDrawCanvasToRenderTarget(&World,Context);
    Cost = (FPlatformTime::Seconds()-Started)*1000;
}

void FWorldMap::DrawMarkers(AHUD& Hud,UCanvas& Canvas,const ASimGameMode& Game,const FView& View,bool Full) const
{
    const float H = Canvas.SizeY, U = FMath::Max(.75f,FMath::Min(Canvas.SizeX/1920.f,H/1080.f));
    const UFont* Face = LoadObject<UFont>(nullptr,TEXT("/Engine/EngineFonts/Roboto.Roboto"));
    const FLinearColor White = Tone(236,239,243), Dark = Tone(9,11,15), Accent = Tone(232,163,61);
    const FBox2D Room = View.Screen.ExpandBy(-8*U);
    TArray<FCanvasUVTri> Triangles;
    auto Label = [&](const FString& Value,FVector2D At,float Size,FLinearColor Ink,bool Bold)
    {
        const FSlateFontInfo Font(Face,FMath::Max(7,FMath::RoundToInt(Size*U)),Bold ? TEXT("Bold") : TEXT("Regular"));
        for (const FVector2D& Edge : {FVector2D(1,1),FVector2D(-1,1),FVector2D(1,-1),FVector2D(-1,-1),FVector2D(0,0)})
        {
            FCanvasTextItem Item(At+Edge,FText::FromString(Value),Font,Edge.IsZero() ? Ink : Dark);
            Item.bCentreX = Item.bCentreY = true;
            Canvas.DrawItem(Item);
        }
    };
    // A name that would run into one already written is left out until there is room.
    TArray<FBox2D> Written;
    auto Name = [&](const FString& Value,FVector2D At,float Size,FLinearColor Ink,bool Bold)
    {
        const FVector2D Half(Value.Len()*Size*U*.45+4*U,Size*U*.9);
        const FBox2D Box(At-Half,At+Half);
        if (!Room.IsInside(At) || Written.ContainsByPredicate([&](const FBox2D& Other) { return Other.Intersect(Box); })) return;
        Written.Add(Box);
        Label(Value,At,Size,Ink,Bold);
    };
    if (Full)
    {
        // Lesser names appear once there is room for them.
        struct FPlace { const TCHAR* Name; FVector2D At; double Until; bool Major; };
        using namespace Helsinki;
        const FPlace Places[] = {
            {TEXT("Martinlaakso"),{-2400,-38000},900,false},
            {TEXT("HELSINKI AIRPORT"),{150000,Runway+14000},1e9,true}, {TEXT("Terminal"),{77700,Stand-13500},260,false},
            {TEXT("Hangar 01"),{-7000,Stand+8000},300,false}, {TEXT("Home"),{HomeX+900,HomeY-9000},420,false},
            {TEXT("Handling course"),{HomeX-16000,HomeY+20000},420,false},
            {TEXT("Lake"),{FLakeRoad::X,FLakeRoad::Y},1e9,false}, {TEXT("Caf\u00E9 and sauna"),{FLakeRoad::JunctionX+9000,FLakeRoad::Y+9000},300,false}};
        if (Game.Track.Ready())
        {
            FBox2D Lap(ForceInit);
            for (const FVector& P : Game.Track.Path) Lap += FVector2D(P);
            Name(TEXT("AHVENISTO"),View.Project(Lap.GetCenter()),17,White,true);
        }
        if (Land)
            for (const FLand* Part : {Land,static_cast<const FLand*>(Land->North.Get())})
            if (Part) for (const FLand::FTown& Town : Part->Towns())
                if (View.Scale*U<(Town.Rank==0 ? 1e9 : Town.Rank==1 ? 6000 : Town.Rank==2 ? 1500 : 450))
                    Name(Town.Rank<2 ? Town.Name.ToUpper() : Town.Name,View.Project(Town.At),Town.Rank==0 ? 18 : Town.Rank==1 ? 15 : 12,Town.Rank<2 ? White : Tone(196,204,212),Town.Rank<2);
        if (Land && Land->North)
        {
            const FVector2D Field(12480000,-6613000);
            if (View.Scale*U<9000) Name(TEXT("TAMPERE-PIRKKALA AIRPORT"),View.Project(Field),17,White,true);
            else
            {
                Name(TEXT("TAMPERE"),View.Project({13250000,-5930000}),17,White,true);
                Name(TEXT("HELSINKI"),View.Project({-1500000,300000}),17,White,true);
            }
        }
        for (const FPlace& Place : Places)
        {
            const FVector2D At = View.Project(Place.At);
            if (View.Scale*U<Place.Until) Name(Place.Name,At,Place.Major ? 17 : 13,Place.Major ? White : Tone(196,204,212),Place.Major);
        }
    }
    if (Game.Track.Ready())
        if (const FVector2D At = View.Project(FVector2D(Game.Track.Path[0])); Room.IsInside(At) && View.Scale<400)
        {
            const double R = FMath::Max(2.5*U,300/View.Scale);
            Hud.DrawRect(Accent,At.X-R,At.Y-R,2*R,2*R);
        }

    auto Spot = [&](FVector Where,FLinearColor Ink,float Size)
    {
        const FVector2D At = View.Project(FVector2D(Where));
        if (!Room.IsInside(At)) return;
        Hud.DrawRect(Dark,At.X-Size*U-1,At.Y-Size*U-1,2*Size*U+2,2*Size*U+2);
        Hud.DrawRect(Ink,At.X-Size*U,At.Y-Size*U,2*Size*U,2*Size*U);
    };
    auto Arrow = [&](FVector2D At,double Yaw,FLinearColor Ink,float Size)
    {
        const double Turn = FMath::DegreesToRadians(Yaw-View.Yaw);
        const FVector2D Up(FMath::Sin(Turn),-FMath::Cos(Turn)), Side(-Up.Y,Up.X);
        for (int32 Pass=0; Pass<2; ++Pass)
        {
            const double R = (Size+(Pass ? 0 : 3))*U;
            const FVector2D Nose = At+Up*R*1.25, Tail = At-Up*R*.45;
            for (double S : {-1.,1.}) Corner(Triangles,Nose,Tail,At-Up*R+Side*S*R*.85,Pass ? Ink : Dark);
        }
        Fill(Canvas,Triangles,SE_BLEND_Translucent);
    };
    const APawn* Player = Hud.GetOwningPawn();
    // The way the flight computer has been given.
    if (const auto* Jet = Cast<AAirliner>(Player))
    {
        TArray<FVector2D> Way;
        Jet->Route(Way);
        for (int32 I=1; I<Way.Num(); ++I)
        {
            FVector2D A = View.Project(Way[I-1]), B = View.Project(Way[I]);
            // Only the part on the sheet.
            double From = 0, Until = 1;
            const FVector2D D = B-A;
            for (int32 K=0; K<2; ++K)
            {
                const double Step = D[K], Low = View.Screen.Min[K]-A[K], High = View.Screen.Max[K]-A[K];
                if (FMath::Abs(Step)<1e-6) { if (Low>0 || High<0) Until = -1; continue; }
                From = FMath::Max(From,FMath::Min(Low/Step,High/Step));
                Until = FMath::Min(Until,FMath::Max(Low/Step,High/Step));
            }
            if (From>=Until) continue;
            B = A+D*Until;
            A += D*From;
            Hud.DrawLine(A.X,A.Y,B.X,B.Y,Tone(214,96,196),2*U);
        }
    }
    if (Game.Traffic)
    {
        if (View.Scale<350) for (int32 I=0; I<Game.Traffic->CarCount(); ++I) Spot(Game.Traffic->CarPosition(I),Tone(170,178,188),2.6f);
        for (const FTransform& Flight : Game.Traffic->FlightPlaces())
            if (const FVector2D At = View.Project(FVector2D(Flight.GetLocation())); Room.IsInside(At))
                Arrow(At,Flight.Rotator().Yaw,Tone(110,205,235),8);
    }
    // The player's own vehicles stay on the radar's rim when they are out of range.
    auto Own = [&](const AActor& Vehicle,const TCHAR* Name)
    {
        FVector2D At = View.Project(FVector2D(Vehicle.GetActorLocation()));
        const bool Inside = Room.IsInside(At);
        if (!Inside && Full) return;
        if (!Inside) At = Room.GetClosestPointTo(At);
        Arrow(At,Vehicle.GetActorRotation().Yaw,Accent,Inside ? 8 : 6);
        if (Full) Label(Name,At+FVector2D(0,24*U),12,Accent,true);
    };
    if (const TOptional<FVector> To = Game.Job ? Game.Job->Target() : TOptional<FVector>())
    {
        FVector2D At = View.Project(FVector2D(*To));
        const bool Inside = Room.IsInside(At);
        if (Inside || !Full)
        {
            At = Inside ? At : Room.GetClosestPointTo(At);
            for (int32 Pass=0; Pass<2; ++Pass)
            {
                const double R = (Pass ? 7 : 10)*U;
                for (double S : {-1.,1.}) Corner(Triangles,At-FVector2D(0,R),At+FVector2D(0,R),At+FVector2D(S*R,0),Pass ? Tone(232,163,61) : Dark);
            }
            Fill(Canvas,Triangles,SE_BLEND_Translucent);
            if (Full) Label(TEXT("Deliver here"),At+FVector2D(0,24*U),12,Accent,true);
        }
    }
    for (TActorIterator<AAirliner> It(Game.GetWorld()); It; ++It) if (*It!=Player) Own(**It,TEXT("737"));
    for (TActorIterator<ASkyline> It(Game.GetWorld()); It; ++It) if (*It!=Player && !It->Rival) Own(**It,TEXT("Skyline"));
    if (Game.Race)
        for (int32 I=1; I<Game.Race->Entrants.Num(); ++I)
            if (const auto* Car = Game.Race->Entrants[I].Car.Get()) Spot(Car->GetActorLocation(),Game.Race->Entrants[I].Colour,4.5f);
    if (Player)
    {
        const FVector2D At = View.Project(FVector2D(Player->GetActorLocation()));
        const bool Seated = Player->IsA<ASkyline>() || Player->IsA<AAirliner>();
        if (Room.IsInside(At)) Arrow(At,Seated ? Player->GetActorRotation().Yaw : Player->GetControlRotation().Yaw,White,Full ? 12 : 10);
    }
}

void FWorldMap::DrawRadar(AHUD& Hud,UCanvas& Canvas,const ASimGameMode& Game,bool Clear)
{
    const APawn* Player = Hud.GetOwningPawn();
    if (!Player) return;
    const auto* Car = Cast<ASkyline>(Player);
    const auto* Jet = Cast<AAirliner>(Player);
    // Below the weather and systems strips and above the tyre panel.
    const float W = Canvas.SizeX, H = Canvas.SizeY;
    const float Size = FMath::RoundToFloat(FMath::Clamp(H-346-147,130.f,320.f));
    const float Top = Clear ? 20 : 147;
    const bool Beside = !Clear && ((Car && Car->ShowsSystems()) || (Jet && Jet->ShowsSystems()));
    const float Left = W-20-Size-(Beside ? 355 : 0);

    // Faster and higher shows more ground.
    const double Speed = Player->GetVelocity().Size();
    const double Wanted = Jet ? FMath::Clamp(90000+Speed*14+Player->GetActorLocation().Z*2,90000.,500000.) :
        Car ? 20000+Speed*7 : 12000;
    Reach = Reach<=0 ? Wanted : FMath::FInterpTo(Reach,Wanted,Hud.GetWorld()->GetDeltaSeconds(),1.5f);
    Small.Screen = FBox2D(FVector2D(Left,Top),FVector2D(Left+Size,Top+Size));
    Small.Centre = FVector2D(Player->GetActorLocation());
    Small.Yaw = Car || Jet ? Player->GetActorRotation().Yaw : Player->GetControlRotation().Yaw;
    Small.Scale = Reach*2/Size;
    Hud.DrawRect(Tone(9,11,15,230),Left-3,Top-3,Size+6,Size+6);
    Show(*Hud.GetWorld(),Canvas,SmallCache,Small);
    DrawMarkers(Hud,Canvas,Game,Small,false);

    // North slides round the rim.
    const double North = FMath::DegreesToRadians(-Small.Yaw);
    const FVector2D Way(FMath::Sin(North),-FMath::Cos(North));
    const FVector2D At = Small.Screen.GetCenter()+Way*(Size/2-11)/FMath::Max(FMath::Abs(Way.X),FMath::Abs(Way.Y));
    Hud.DrawRect(Tone(9,11,15,210),At.X-8,At.Y-8,16,16);
    Hud.DrawText(TEXT("N"),FLinearColor::White,At.X-4,At.Y-7);
    Hud.DrawRect(Tone(9,11,15,190),Left,Top+Size-18,Size,18);
    Hud.DrawText(TEXT("N  Map"),FLinearColor::White,Left+7,Top+Size-16);
    const FString Range = Reach<99500 ? FString::Printf(TEXT("%.0f m"),FMath::RoundToDouble(Reach/5000)*50) :
        FString::Printf(TEXT("%.1f km"),Reach/100000);
    float Wide = 0, Tall = 0;
    Hud.GetTextSize(Range,Wide,Tall);
    Hud.DrawText(Range,FLinearColor(.66f,.72f,.78f),Left+Size-7-Wide,Top+Size-16);
}

void FWorldMap::DrawFull(AHUD& Hud,UCanvas& Canvas,const ASimGameMode& Game,FVector2D Pointer,bool Held)
{
    const float W = Canvas.SizeX, H = Canvas.SizeY, U = FMath::Min(W/1920.f,H/1080.f);
    const FVector2D From(FMath::RoundToFloat(W*.05f),FMath::RoundToFloat(H*.055f)+50*U), To(FMath::RoundToFloat(W*.95f),FMath::RoundToFloat(H*.945f)-46*U);
    Big.Screen = FBox2D(FVector2D(FMath::RoundToDouble(From.X),FMath::RoundToDouble(From.Y)),FVector2D(FMath::RoundToDouble(To.X),FMath::RoundToDouble(To.Y)));
    if (!Placed) { Placed = true; Big.Scale = 330*1080/H; }

    if (!Held) Dragging = false;
    else if (Dragging) { if (Pointer!=Grip) Pan(Pointer-Grip); }
    else if (Big.Screen.IsInside(Pointer)) Dragging = true;
    Grip = Pointer;
    const APawn* Player = Hud.GetOwningPawn();
    if (Follow && Player) Big.Centre = FVector2D(Player->GetActorLocation());

    const FVector2D Size = Big.Screen.GetSize();
    Hud.DrawRect(Tone(9,11,15,238),From.X-4*U,From.Y-50*U,Size.X+8*U,Size.Y+96*U);
    Show(*Hud.GetWorld(),Canvas,BigCache,Big);
    DrawMarkers(Hud,Canvas,Game,Big,true);

    const UFont* Face = LoadObject<UFont>(nullptr,TEXT("/Engine/EngineFonts/Roboto.Roboto"));
    auto Text = [&](const FString& Value,float X,float Y,float Points,FLinearColor Ink,bool Bold,bool Centre)
    {
        FCanvasTextItem Item(FVector2D(X,Y),FText::FromString(Value),
            FSlateFontInfo(Face,FMath::Max(7,FMath::RoundToInt(Points*U)),Bold ? TEXT("Bold") : TEXT("Regular")),Ink);
        Item.bCentreX = Centre;
        Item.bCentreY = true;
        Canvas.DrawItem(Item);
    };
    const FLinearColor White = Tone(236,239,243), Grey = Tone(141,149,160);
    Hud.DrawRect(Tone(232,163,61),From.X+16*U,From.Y-36*U,5*U,22*U);
    Text(TEXT("WORLD MAP"),From.X+34*U,From.Y-25*U,18,White,true,false);
    Text(Follow ? TEXT("Following you") : TEXT("Free view"),From.X+210*U,From.Y-25*U,13,Grey,false,false);
    // A round length close to 200 pixels for the scale bar.
    double Metres = Big.Scale*200*U/100;
    const double Decade = FMath::Pow(10.,FMath::FloorToDouble(FMath::LogX(10.,Metres)));
    Metres = Decade*(Metres/Decade>=5 ? 5 : Metres/Decade>=2 ? 2 : 1);
    const float Bar = Metres*100/Big.Scale, Right = To.X-24*U;
    Hud.DrawRect(White,Right-Bar,From.Y-20*U,Bar,3*U);
    Hud.DrawRect(White,Right-Bar,From.Y-28*U,2*U,11*U);
    Hud.DrawRect(White,Right-2*U,From.Y-28*U,2*U,11*U);
    Text(Metres<1000 ? FString::Printf(TEXT("%.0f m"),Metres) : FString::Printf(TEXT("%.0f km"),Metres/1000),Right-Bar-50*U,From.Y-24*U,13,White,false,true);
    Text(TEXT("\u2191 N"),To.X-34*U,From.Y+26*U,17,White,true,true);

    const TCHAR* Hints[][2] = {{TEXT("WHEEL"),TEXT("Zoom")},{TEXT("DRAG"),TEXT("Move")},{TEXT("RIGHT CLICK"),TEXT("Follow me")},{TEXT("N"),TEXT("Close")}};
    float X = From.X+16*U;
    for (const auto& Hint : Hints)
    {
        const float Wide = (FString(Hint[0]).Len()*10+26)*U;
        Hud.DrawRect(Tone(255,255,255,30),X,To.Y+9*U,Wide,28*U);
        Text(Hint[0],X+Wide/2,To.Y+23*U,11,White,true,true);
        Text(Hint[1],X+Wide+12*U,To.Y+23*U,12,Grey,false,false);
        X += Wide+130*U;
    }
}
