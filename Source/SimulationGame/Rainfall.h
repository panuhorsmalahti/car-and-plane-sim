#pragma once
#include "CoreMinimal.h"
#include "Rainfall.generated.h"

class ASimGameMode;

// Rain in the world around the camera (Tools/Art/rain_materials.py), kept out of the vehicle the player sits in and
// from under roofs, whose heights are traced onto a small map that every wet surface reads too.
USTRUCT()
struct FRainfall
{
    GENERATED_BODY()
    void Update(ASimGameMode& Game,float Dt);
    // Over the ground at this place, as far as the map has been traced.
    bool Covered(FVector Where) const;
    int32 Falling() const { return Shown; }

private:
    static constexpr int32 Side = 128;
    static constexpr double Cell = 80;
    void Prepare(ASimGameMode& Game);
    void MapRoofs(ASimGameMode& Game,FVector Eye);
    void Shelter(ASimGameMode& Game);
    UPROPERTY()
    TObjectPtr<class UTextureRenderTarget2D> Roofs;
    UPROPERTY()
    TObjectPtr<class UInstancedStaticMeshComponent> Drops;
    UPROPERTY()
    TObjectPtr<class UInstancedStaticMeshComponent> Splashes;
    UPROPERTY()
    TObjectPtr<class UMaterialInstanceDynamic> DropLook;
    UPROPERTY()
    TObjectPtr<class UMaterialInstanceDynamic> SplashLook;
    TArray<float> Height;
    TArray<FIntPoint> At;            // which square of the world each entry holds
    FIntPoint Corner = FIntPoint(MAX_int32,0);
    double Base = 0;
    bool Changed = false;
    FVector Shift = FVector::ZeroVector, LastEye = FVector::ZeroVector, Pace = FVector::ZeroVector;
    int32 Shown = 0;
    bool Failed = false;
};
