#pragma once

#include "CoreMinimal.h"

class ASimGameMode;
class UInstancedStaticMeshComponent;

// What grows wild around the camera: tall grass, flowers, ferns, bilberry, bushes, reeds, saplings, stones and dead wood.
// Each 8 m square decides from the map what kind of ground it is, always with the same result, and keeps its own places in the tables.
struct FUndergrowth
{
    enum EKind { TallGrass, Lupin, Flowers, Fern, Bilberry, Bush, Reed, Deadwood, Stone, Sapling, Kinds };
    enum EGround { Bare, Verge, Forest, Shore, Meadow, Open, Yard };
    void Follow(ASimGameMode& Game,FVector Eye);
    static EGround Ground(ASimGameMode& Game,FVector2D P);
    int32 Shown(EKind Kind) const { return Grown[Kind]; }

private:
    static constexpr int32 Side = 34;
    static constexpr double Square = 800;
    TWeakObjectPtr<UInstancedStaticMeshComponent> Groups[Kinds];
    TArray<FIntPoint> At;
    TArray<bool> Full[Kinds];
    FVector Last = FVector(1e12);
    int32 Grown[Kinds] = {}, Next = 0;
    bool Failed = false, Ready = false;
    void Build(ASimGameMode& Game);
};
