#pragma once
#include "CoreMinimal.h"

// Import geometry once, then instance individual layers on simulation pivots.
class FVehicleArt
{
public:
    bool Read(const FString& Name);
    class UProceduralMeshComponent* Mount(FName Layer,USceneComponent* Parent,
        FVector Position=FVector::ZeroVector,FRotator Rotation=FRotator::ZeroRotator,
        TArray<TPair<FName,class UMaterialInstanceDynamic*>>* OutMaterials=nullptr) const;
private:
    struct FSurface
    {
        FName Layer;
        FString FinishKey;
        bool Grain = false;
        FLinearColor Tint;
        float Metal, Roughness, Glow, Density;
        TArray<FVector> Positions, Normals;
        TArray<FVector2D> UVs;
        TArray<int32> Indices;
    };
    TArray<FSurface> Surfaces;
    FString Model;
};
