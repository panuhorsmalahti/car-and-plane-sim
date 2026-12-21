#pragma once

#include "CoreMinimal.h"
#include "ChaosVehicleWheel.h"
#include "GameFramework/Pawn.h"
#include "Skyline.generated.h"

class UChaosWheeledVehicleMovementComponent;
class UCameraComponent;
class USpringArmComponent;

UCLASS()
class UR34RearWheel : public UChaosVehicleWheel
{
    GENERATED_BODY()
public:
    UR34RearWheel(const FObjectInitializer& Init);
};

UCLASS()
class UR34FrontWheel : public UR34RearWheel
{
    GENERATED_BODY()
public:
    UR34FrontWheel(const FObjectInitializer& Init);
};

UCLASS()
class ASkyline : public APawn
{
    GENERATED_BODY()
public:
    ASkyline();
    virtual UPawnMovementComponent* GetMovementComponent() const override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    UPROPERTY()
    TObjectPtr<UChaosWheeledVehicleMovementComponent> Drive;

private:
    UPROPERTY()
    TObjectPtr<class USkylineSound> MotorSound;
    UPROPERTY()
    TObjectPtr<USpringArmComponent> Boom;
    UPROPERTY()
    TObjectPtr<UCameraComponent> Camera;
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> Wheels;
    void BuildBody();
    void Shift(int Direction);
    void Up() { Shift(1); }
    void Down() { Shift(-1); }
    void View();
    void ResetCar();
    void Walk();
    bool Hood = false;
};
