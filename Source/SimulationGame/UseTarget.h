#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GarageState.h"
#include "UseTarget.generated.h"

class ULightComponent;

UCLASS()
class AUseTarget : public AActor
{
    GENERATED_BODY()
public:
    AUseTarget();
    void Configure(AActor* Panel, TConstArrayView<ULightComponent*> Lamps);
    void ConfigureHangar(AActor* Panel);
    void ActivateTarget();
    FString Prompt() const;
    virtual void Tick(float Seconds) override;

private:
    UPROPERTY()
    TObjectPtr<AActor> Door;
    UPROPERTY()
    TArray<TObjectPtr<ULightComponent>> Lights;
    FVector ClosedPosition = FVector::ZeroVector;
    FGarageState State;
    bool Hangar = false, Moving = false;
};
