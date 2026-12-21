#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HelsinkiTraffic.generated.h"

class UBoxComponent;

// Components belong to this actor for the entire session, independent of player possession.
UCLASS()
class AHelsinkiTraffic : public AActor
{
    GENERATED_BODY()
public:
    AHelsinkiTraffic();
    void Configure(const TArray<FVector>& Road, UMaterialInterface* Surface);
    virtual void Tick(float Seconds) override;
    int32 CarCount() const { return Cars.Num(); }
    FVector CarPosition(int32 Index) const;

private:
    friend class FTrafficSequence;
    struct FCar
    {
        UBoxComponent* Body = nullptr;
        double Distance = 0, Speed = 0, Cruise = 0;
    };
    TArray<FCar> Cars;
    TArray<FVector> Lane;
    TArray<double> Arc;
    double Airport = 0;
    double Wrap(double D) const;
    FVector Point(double D) const;
    void AdvanceCars(double Dt, double Wetness, const TArray<FVector>& Obstacles);
    void Place(FCar& Car);
};
