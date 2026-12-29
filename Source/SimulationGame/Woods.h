#pragma once
#include "CoreMinimal.h"

class AActor;
class UInstancedStaticMeshComponent;

// The forests, planted in groves of sixteen (GrovePatterns.h). The land is divided into regions. Those around the player are
// loaded with single trees that sway. In the rest a grove is one light mesh with the same trees in the same places.
struct FWoods
{
    enum EKind { Pine, Spruce, Birch };
    static constexpr double RegionSize = 100000, Load = 70000, Drop = 90000, Sight = 900000, Blind = 1000000;
    void Begin(AActor* Owner);
    // A grove of mostly one kind. The variant picks one of the patterns.
    // A sparse one has only the first few of its trees. Up is square to the slope it stands on.
    void Plant(FVector At,double Turn,float Size,int32 Main,int32 Variant,bool Sparse=false,FVector Up=FVector::UpVector);
    // Moves a single tree onto its ground, or says that it cannot stand there.
    TFunction<bool(FVector&)> Settle;
    // Loads what lies around the eye and a few seconds ahead of it, nearest first and one region a call, and unloads what is far behind.
    // The first call and every jump load all of it at once.
    void Stream(FVector Eye,double Seconds);

    int32 Regions() const { return Land.Num(); }
    int32 Loaded() const;
    int32 Trees() const;            // drawn one by one now
    int32 Groves() const { return Planted; }
    // Distance from a point to the nearest region without its single trees, in cm.
    double Clear(FVector From) const;
private:
    struct FGrove { FTransform Where; int32 Pattern; bool Sparse; };
    struct FRegion
    {
        FBox Bounds = FBox(ForceInit);
        TArray<FGrove> Groves;
        TArray<TWeakObjectPtr<UInstancedStaticMeshComponent>> Far, Near;
        bool Seen = false;
    };
    TMap<FIntPoint,FRegion> Land;
    TWeakObjectPtr<AActor> Owner;
    FVector LastEye = FVector::ZeroVector;
    bool Started = false;
    int32 Planted = 0;
    UInstancedStaticMeshComponent* Batch(const TCHAR* Mesh) const;
    void Sketch(FRegion& Region);
    void Raise(FRegion& Region);
    void Fell(FRegion& Region);
};
