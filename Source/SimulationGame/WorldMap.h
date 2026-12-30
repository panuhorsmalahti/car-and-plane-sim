#pragma once
#include "CoreMinimal.h"
#include "Engine/TextureRenderTarget2D.h"
#include "UObject/StrongObjectPtr.h"

class AHUD;
class ASimGameMode;
class UCanvas;
class UInstancedStaticMeshComponent;
class UProceduralMeshComponent;


// Drawn from the same flat ground, roads and buildings the world is made of: a radar in the
// top right corner, and with N a map over most of the screen. The simulation keeps running.
class FWorldMap
{
public:
    enum ELayer { Field, Meadow, Forest, Water, Soil, Concrete, Asphalt, Building, Paint, Layers };
    // North is world X and points up at zero yaw; east is world Y.
    struct FView
    {
        FVector2D Centre = FVector2D::ZeroVector;
        double Scale = 100;                     // centimetres of ground per pixel
        double Yaw = 0;                         // compass direction at the top, degrees
        FBox2D Screen = FBox2D(ForceInit);
        FVector2D Project(FVector2D Ground) const;
        FVector2D Ground(FVector2D Pixel) const;
    };

    // A circuit's fine terrain is reduced to a ribbon of road and merged patches.
    void AddTerrain(const UProceduralMeshComponent& Mesh,const struct FRaceTrack* Circuit=nullptr);
    void AddBuildings(const UInstancedStaticMeshComponent& Boxes);
    void AddBuilding(FVector2D Centre,FVector2D Size);
    void AddForest(FVector2D Centre,FVector2D Radius);
    void AddRoad(const TArray<FVector>& Path,double Width,bool Loop=false);
    void AddPiece(ELayer Layer,FVector2D A,FVector2D B,FVector2D C) { Add(Layer,A,B,C); }
    void AddPaving(FVector2D Centre,FVector2D Size);
    int32 Count(ELayer Layer) const { return Shapes[Layer].Num()/3; }
    bool Covers(ELayer Layer,FVector2D Ground) const;
    // The surveyed land around the game's own ground.
    const struct FLand* Land = nullptr;
    // Asphalt, concrete and painted kerbs: hard enough to take a tyre mark.
    bool Firm(FVector2D Ground) const { return Covers(Asphalt,Ground) || Covers(Concrete,Ground) || Covers(Paint,Ground); }
    // The same with the bare soil along roads and runways, where nothing is planted.
    bool Paved(FVector2D Ground) const { return Firm(Ground) || Covers(Soil,Ground); }

    bool Open = false;
    FView Big, Small;
    bool Follow = true;
    double Cost = 0;                            // milliseconds the last ground drawing took
    int32 Drawings = 0;                         // times the ground has been drawn
    // One step zooms in; the ground under the pointer stays where it is.
    void Zoom(double Steps,FVector2D At);
    void Pan(FVector2D Pixels);

    void DrawRadar(AHUD& Hud,UCanvas& Canvas,const ASimGameMode& Game,bool Clear);
    void DrawFull(AHUD& Hud,UCanvas& Canvas,const ASimGameMode& Game,FVector2D Pointer,bool Held);

private:
    struct FRoad { TArray<FVector2D> Points; double Width; };
    void Add(ELayer Layer,FVector2D A,FVector2D B,FVector2D C);
    bool Drawn(ELayer Layer,FVector2D Ground) const;
    // The ground is drawn once, north up, over a wider area than the view needs. Views then show
    // a turned piece of that image until they come near its edge or zoom well away from it.
    struct FCache
    {
        TStrongObjectPtr<UTextureRenderTarget2D> Image;
        FView View;
    };
    void Render(UWorld& World,FCache& Cache);
    void Show(UWorld& World,UCanvas& Canvas,FCache& Cache,const FView& View);
    void DrawMarkers(AHUD& Hud,UCanvas& Canvas,const ASimGameMode& Game,const FView& View,bool Full) const;
    TArray<FVector2D> Shapes[Layers];           // three corners a triangle
    TMap<FIntPoint,TArray<int32>> Cells[Layers];
    // The triangles near each ten metre tile that has been asked about, picked out of the large cells.
    mutable TMap<FIntPoint,TArray<int32>> Tiles[Layers];
    TArray<FRoad> Roads;
    FCache SmallCache, BigCache;
    FVector2D Grip = FVector2D::ZeroVector;
    bool Dragging = false, Placed = false;
    double Reach = 0;
};
