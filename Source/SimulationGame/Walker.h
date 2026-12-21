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
    virtual void RecalculateBaseEyeHeight() override;
    virtual void UnPossessed() override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    UPROPERTY()
    TObjectPtr<UInputMappingContext> Controls;

    static constexpr float RunSpeed = 500.f;
    static constexpr float WalkSpeed = 145.f;
    // Degrees applied per Mouse2D unit; 0.1 felt sluggish at desktop mouse speeds.
    static constexpr float LookSensitivity = 0.25f;
    void RemoveControls();
    void BeginCrouch();
    void EndCrouch();
    void Move(const FInputActionValue& Value);
    void Look(const FInputActionValue& Value);
    void Use();
    void EnterVehicle();
};
