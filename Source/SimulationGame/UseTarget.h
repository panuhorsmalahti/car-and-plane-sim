#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GarageState.h"
#include "UseTarget.generated.h"

class UPointLightComponent;

UCLASS()
class AUseTarget : public AActor
{
    GENERATED_BODY()
public:
    AUseTarget();
    void Configure(AActor* Panel, UPointLightComponent* Lamp);
    void ConfigureHangar(AActor* Panel);
    void ActivateTarget();
    FString Prompt() const;
    virtual void Tick(float Seconds) override;

private:
    UPROPERTY()
    TObjectPtr<AActor> Door;
    UPROPERTY()
    TObjectPtr<UPointLightComponent> Light;
    FVector ClosedPosition = FVector::ZeroVector;
    FGarageState State;
    bool Hangar = false, Moving = false;
};
