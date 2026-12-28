#pragma once
#include "CoreMinimal.h"

class UProceduralMeshComponent;
class UStaticMesh;

// The Ahvenisto circuit, one to one, from Content/Tracks/Ahvenisto.track (Tools/Track/ahvenisto.py).
struct FRaceTrack
{
    struct FPlace
    {
        double S = 0;        // metres from the start line, in the direction of the lap
        double Lateral = 0;  // centimetres right of the centreline
        double Half = 0;     // half the road width there
        double Away = 1e9;   // centimetres from the centreline
    };
    TArray<FVector> Path;    // roughly one metre apart; the last point joins the first
    TArray<double> Half;
    int32 Bridge = 0, Underpass = 0;

    bool Load();
    bool Ready() const { return Path.Num()>0; }
    // Visible surfaces, one section per VehicleMesh::EPaint. Collision is a separate hidden mesh.
    UProceduralMeshComponent* Build(AActor* Owner,UStaticMesh* Cube,UMaterialInterface* Surface,
        const TArray<UStaticMesh*>& Species,double Density);
    FPlace Locate(FVector Position) const;
    FTransform Pose(double S,double Lateral,double Height) const;
    // Where a quick car runs, in cm right of the centreline for every metre. Worked out once.
    const TArray<double>& RacingLine() const;
    bool Contains(FVector Position) const;
    // Ground the airport's own trees must leave free, including the access road.
    bool Occupies(FVector Position) const;

    // Lap timing. The line, three checkpoints in order and the road edge all have to be respected.
    bool Running = false, Clean = true;
    int32 Laps = 0;
    double Last = 0, Best = 0, Current = 0;
    bool LastClean = false, HasDelta = false;
    double Delta = 0;
    void Time(FVector Position,double Now);
    void DrawLaps(class AHUD& Hud,FVector Car) const;
    // North-up outline of the lap with a coloured dot for every car.
    void DrawMap(class AHUD& Hud,float X,float Y,float Wide,float Tall,const TArray<TPair<FVector,FLinearColor>>& Cars) const;
    static FString Clock(double Seconds);
    // The pit shelter, and which side of the start straight it is on.
    FVector PitAt() const;
    double PitSide() const { return Locate(PitAt()).Lateral>0 ? 1 : -1; }

private:
    struct FSurface { int32 Paint = 0; bool Solid = false; TArray<FVector> Points, Normals; TArray<int32> Indices; };
    struct FBox { int32 Kind = 0; FTransform Where; };
    struct FTree { int32 Kind = 0; FTransform Where; };
    struct FSign { FVector At; double Yaw = 0, Height = 0; FString Text; };
    TArray<FSurface> Surfaces;
    TArray<FBox> Boxes;
    TArray<FTree> Trees;
    TArray<FSign> Signs;
    mutable TArray<double> Line;
    FBox2D Bounds = FBox2D(ForceInit);
    TArray<float> Trace, BestTrace;
    int32 Checkpoint = 0, Traced = 0;
    double LapStart = 0, LastS = -1, LastTime = 0;
};
