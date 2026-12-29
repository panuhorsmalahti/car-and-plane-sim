#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CrashShards.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;

// What one car leaves on the road: sparks, crumbled glass, broken lamps, plastic, painted pieces, and the dust of the blow.
UCLASS()
class ACrashShards : public AActor
{
    GENERATED_BODY()
public:
    enum EKind { Spark, Glass, Plastic, Painted, ClearLens, RedLens, AmberLens, Steel };
    ACrashShards();
    // Spread is how far apart they start, in cm. Drift is the speed they already have.
    void Scatter(const FVector& At,const FVector& Away,const FVector& Drift,int32 Count,EKind Kind,float Spread=9);
    // Dust and flakes of paint knocked off by a blow of so many m/s.
    static void Dust(class UTyreTrace* Trace,const FVector& At,const FVector& Away,const FVector& Drift,float Speed);
    virtual void Tick(float Dt) override;
    int32 Count() const { return Shards.Num(); }
    int32 Lying() const;

    FLinearColor Paint = FLinearColor(.013f,.112f,.47f);
    TWeakObjectPtr<AActor> Car;

private:
    struct FShard { FVector At, Speed; FQuat Turn; FVector Spin; FVector3f Size; FLinearColor Ink; float Age, Life; uint8 Group; bool Lies; };
    TArray<FShard> Shards;
    // Sparks, two shapes of glass crumbs, three of flat chips, two of lens splinters.
    enum { Sparks, Crumbs, Chips = Crumbs+2, Splinters = Chips+3, Groups = Splinters+2 };
    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> Bits[Groups];
    bool Stale = false;
    static constexpr int32 Most = 1600;
    UStaticMesh* Break(int32 Salt,int32 Corners,float Thick,float Rough,float Bow);
};
