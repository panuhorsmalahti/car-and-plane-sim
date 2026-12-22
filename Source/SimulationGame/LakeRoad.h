#pragma once
#include "CoreMinimal.h"

class UInstancedStaticMeshComponent;

// Positions in Unreal centimetres. The stem joins the oval's existing airport exit.
struct FLakeRoad
{
    static constexpr double X = -520000, Y = 515000;
    static constexpr double JunctionX = X+59000;
    static constexpr int ChunkSize = 16;
    TArray<FVector> Path;
    int32 Junction = 0;
    double LengthKm = 0;
    struct FChunk
    {
        FVector Centre;
        TWeakObjectPtr<UInstancedStaticMeshComponent> Trees, Posts;
    };
    TArray<FChunk> Chunks;
    int32 Active = 0;
    FVector LastEye = FVector::ZeroVector;
    static FVector Predict(FVector Eye,FVector Velocity)
    {
        // Ignore teleports. Cap two seconds of lookahead at one kilometre for accelerated flight.
        return Velocity.Size()>120000 ? Eye : Eye+(Velocity*2).GetClampedToMaxSize(100000);
    }
    void Layout();
    void Stream(AActor* Owner,UStaticMesh* Cube,UStaticMesh* Cone,UMaterialInterface* Material,
        FVector Eye,double Seconds);
    bool NearRoad(FVector Location,double Radius) const;
};
