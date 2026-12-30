#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GhostCar.generated.h"

// The player's quickest lap of the circuit, driven again beside them. It has no weight and hits nothing.
UCLASS()
class AGhostCar : public AActor
{
    GENERATED_BODY()
public:
    AGhostCar();
    virtual void BeginPlay() override;
    virtual void Tick(float Seconds) override;
    bool Shown() const { return !IsHidden(); }
private:
    UPROPERTY()
    TObjectPtr<class UMaterialInstanceDynamic> Look;
};
