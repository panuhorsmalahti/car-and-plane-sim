#pragma once
#include "CoreMinimal.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UPrimitiveComponent;
class UStaticMeshComponent;
struct FWoods;

// A piece of the country as surveyed. The main one is greater Helsinki: heights, coast, lakes, roads, buildings and woods, from Content/Land/Helsinki.land (Tools/Land/helsinki.py).
// The game's own ground, level at height 0, lies in the middle of it. Unreal centimetres, x north and y east.
struct FLand
{
    enum EFloor : uint8 { Open, Wood, Lake, Street, House, Verge };
    enum EGrade { Motorway, Trunk, Primary, Secondary, Tertiary, Minor, Residential };
    struct FWay
    {
        uint8 Grade = 0;
        bool OneWay = false, Bridge = false;
        bool Meets[2] = {};             // other roads join at its ends
        float Width = 0;                // cm
        TArray<FVector> Points;
        FBox2D Bounds = FBox2D(ForceInit);
    };
    struct FTown { FString Name; FVector2D At; int32 Rank = 0; };

    bool Load(const TCHAR* File=TEXT("Helsinki"));
    // The land around Tampere-Pirkkala and all the way there (Tools/Land/tampere.py). Questions about it can be asked here too.
    TSharedPtr<FLand> North;
    bool Ready() const { return Tiles.Num()>0; }
    // Whether this place is on the game's own ground, or closer to it than the margin.
    bool Own(FVector2D P,double Margin=0) const;
    const TArray<FBox2D>& OwnGround() const { return Ours; }
    // Outside the game's own ground but on the detailed land.
    bool Beyond(FVector2D P) const { return Ready() && ((Square.IsInside(P) && !Own(P)) || (North && North->Square.IsInside(P))); }
    // The height of the ground, the sea bed where there is water. 0 on the game's own ground.
    double Height(FVector2D P) const;
    // The same, or the water where that is higher.
    double Top(FVector2D P) const;
    FVector Slope(FVector2D P) const;
    EFloor Floor(FVector2D P) const;
    double Sea() const { return -Datum; }

    void Build(AActor* Owner,FWoods& Woods,double Density);
    // Roads near the eye, and solid ground, roads and walls around everyone who may touch them. All at once after a jump, else a piece a call.
    void Stream(FVector Eye,TConstArrayView<FVector> Solid);
    const TArray<FWay>& Ways() const { return Roads; }
    const TArray<FTown>& Towns() const { return Names; }
    // The road pieces of one block, for the map and the traffic.
    void Near(FVector2D P,double Reach,TArray<int32>& Found) const;
    int32 Buildings() const { return Houses.Num(); }
    int32 RoadBlocks() const { return Laid; }
    int32 SolidTiles() const { return Hard+(North ? North->Hard : 0); }
    static constexpr double Block = 64000;

private:
    struct FTile
    {
        FVector2D Corner = FVector2D::ZeroVector;
        double Cell = 0, Wide = 0;                  // cm
        TArray<uint16> X, Y;
        TArray<int16> Z;
        TArray<int8> NX, NY;
        TArray<uint16> Faces, WaterOf, WaterFaces;
        TArray<int16> Level;
        TArray<uint8> Reach;
        mutable TArray<TArray<uint16>> Buckets;     // faces by their place, worked out when first asked
        FVector Point(int32 I) const { return FVector(Corner.X+X[I]*Cell,Corner.Y+Y[I]*Cell,Z[I]); }
        TWeakObjectPtr<UPrimitiveComponent> Solid;
    };
#pragma pack(push,1)
    struct FHouse { int32 X, Y; int16 Z; uint16 Yaw, Long, Wide, Tall; uint8 Gable, Skin; };
#pragma pack(pop)
    struct FPiece { int32 Way, First, Last; };      // points of a road
    struct FBlock
    {
        TArray<FPiece> Pieces;
        TArray<int32> Houses;
        TArray<TWeakObjectPtr<UPrimitiveComponent>> Drawn, Solid;
        bool Shown = false, Touchable = false;
    };
    TArray<FTile> Tiles;
    TArray<FBox2D> Ours;
    TArray<FWay> Roads;
    TArray<FHouse> Houses;
    TArray<uint8> Groves;
    TArray<FTown> Names;
    TMap<FIntPoint,FBlock> Blocks;
    int32 Inner = 0, GroveSide = 0, Laid = 0, Hard = 0;
    double Datum = 0, Span = 4096000, Coarse = 0;
    TMap<FIntPoint,int32> Outer;                // the coarser tiles by their place
    const FLand& Of(FVector2D P) const;
    FBox2D Square = FBox2D(ForceInit);
    TWeakObjectPtr<AActor> Owner;
    FVector LastEye = FVector(1e12);
    TArray<uint8> Taken;                        // which 40 m cells are the game's own
    mutable TMap<FIntPoint,TArray<uint8>> Plans;    // a metre to a dot, painted when first asked
    TWeakObjectPtr<UMaterialInterface> Tar, Stripe;

    const FTile* TileAt(FVector2D P) const;
    int32 FaceAt(const FTile& Tile,FVector2D P) const;
    const TArray<uint8>& Plan(FIntPoint Key) const;
    void Lay(FBlock& Block);
    void Harden(FBlock& Block,FIntPoint Key);
    void HardenTile(FTile& Tile,bool Now);
    struct FSheet
    {
        TArray<FVector3f> Points, Normals;
        TArray<FVector2f> UVs[3];
        TArray<TPair<UMaterialInterface*,TArray<uint32>>> Sections;
    };
    UStaticMeshComponent* Show(FSheet& Sheet) const;
    FTransform Stand(const FHouse& House) const;
};
