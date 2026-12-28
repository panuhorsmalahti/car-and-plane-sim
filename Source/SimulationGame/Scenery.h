#pragma once
#include "CoreMinimal.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
struct FRaceTrack;
struct FLakeRoad;

// Modelled parts of the world (Tools/Art/buildings.py and props.py), one batch for each mesh and wall finish.
struct FScenery
{
    enum ECoat { RedBrick, Ochre, Grey, Cream };
    void Begin(AActor* Region,UMaterialInterface* Surface);
    void Place(const TCHAR* Name,FVector At,double Yaw=0,int32 Coat=0,FVector Size=FVector::OneVector);
    // The same with something to walk or drive into, as large as the mesh.
    void Solid(const TCHAR* Name,FVector At,double Yaw=0);
    // Signs, benches, ground vehicles, stands. Keeps clear of the taxi routes.
    void Furnish(const FRaceTrack& Track,const FLakeRoad& Lake,const TArray<FVector>& Road);
    // Put everything placed so far into the world.
    void Finish();

private:
    AActor* Region = nullptr;
    TArray<UMaterialInterface*> Coats;
    TMap<FString,UInstancedStaticMeshComponent*> Kits;
    UInstancedStaticMeshComponent* Shield = nullptr;
    UStaticMesh* Mesh(const TCHAR* Name) const;
    void Street();
    void Airport();
    void Circuit(const FRaceTrack& Track);
};
