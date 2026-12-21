#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Walker.generated.h"

class AUseTarget;
class UInputMappingContext;
struct FInputActionValue;

UCLASS()
class AWalker : public ACharacter
{
    GENERATED_BODY()
public:
    AWalker();
    AUseTarget* Focus() const;
    class ASkyline* NearbyCar() const;
    class AAirliner* NearbyJet() const;
    virtual void UnPossessed() override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    UPROPERTY()
    TObjectPtr<UInputMappingContext> Controls;

    void RemoveControls();
    void Move(const FInputActionValue& Value);
    void Look(const FInputActionValue& Value);
    void Use();
    void EnterVehicle();
};
