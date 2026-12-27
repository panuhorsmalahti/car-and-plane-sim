#pragma once

#include "CoreMinimal.h"

class ASimGameMode;
class UInstancedStaticMeshComponent;

// Blades of grass around the camera. A fixed set of metre squares is reused as the camera moves, for at most about a millisecond a frame.
struct FLawn
{
    void Follow(ASimGameMode& Game,FVector Eye);
    int32 Shown() const { return Grown; }

private:
    static constexpr int32 Side = 72;
    static constexpr double Square = 100;
    TWeakObjectPtr<UInstancedStaticMeshComponent> Blades;
    TArray<FIntPoint> At;
    TArray<bool> Full;
    FVector Last = FVector(1e12);
    int32 Grown = 0, Next = 0;
    bool Failed = false;
    bool Plant(ASimGameMode& Game,FIntPoint Cell,FTransform& Where) const;
};
