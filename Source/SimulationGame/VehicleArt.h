#pragma once
#include "CoreMinimal.h"

// Import geometry once, then instance individual layers on simulation pivots.
//
// Every layer has a static mesh made from the .vmesh by the VehicleMeshes commandlet (VehicleMeshes.cpp), with Nanite
// and distance fields. A layer whose static mesh is missing or older than the model is drawn procedurally instead.
class FVehicleArt
{
public:
    using FFinishes = TArray<TPair<FName,class UMaterialInstanceDynamic*>>;
    bool Read(const FString& Name);
    class UMeshComponent* Mount(FName Layer,USceneComponent* Parent,
        FVector Position=FVector::ZeroVector,FRotator Rotation=FRotator::ZeroRotator,FFinishes* OutMaterials=nullptr) const;
    // Geometry that can be bent. Rigid gets a static copy with the same materials, to be shown until then.
    class UProceduralMeshComponent* MountSoft(FName Layer,USceneComponent* Parent,
        FVector Position=FVector::ZeroVector,FRotator Rotation=FRotator::ZeroRotator,FFinishes* OutMaterials=nullptr,
        TArray<UMeshComponent*>* Rigid=nullptr) const;
#if WITH_EDITOR
    // Writes the static meshes of the model that was read.
    bool Bake() const;
#endif
    static bool Glassy(const class UMeshComponent& Mesh);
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
    uint32 Stamp = 0;            // checksum of the .vmesh
    bool Baked = false;          // the static meshes were made from this very file
    // Glass is sorted by itself, and the engine draws brushed metal only on meshes without Nanite: each has its own mesh.
    enum EKind { Solid, Glass, Brushed, Kinds };
    static EKind Kind(const FSurface& S);
    FString MeshPath(FName Layer,int32 Kind) const;
#if WITH_EDITOR
    // What is near each point and shuts out the light: a colour per vertex, for Tools/Art/material_graph.py to read.
    TMap<const FSurface*,TArray<FColor>> Occlusion() const;
#endif
    static class UMaterialInterface* Family(const FSurface& S);
    static bool Clear(const FSurface& S);
    bool Rained(FName Layer) const;
    static bool Bends(FName Layer);      // part of a wing
    static TArray<struct FProcMeshTangent> Tangents(const FSurface& S);
    void Dress(const FSurface& S,class UMaterialInstanceDynamic& Material,bool Outside) const;
    TArray<UMeshComponent*> MountRigid(FName Layer,USceneComponent* Parent,FVector Position,FRotator Rotation,
        FFinishes* OutMaterials,const UMeshComponent* Like) const;
};
