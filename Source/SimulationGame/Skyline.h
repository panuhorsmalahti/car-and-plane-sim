#pragma once

#include "CoreMinimal.h"
#include "ChaosVehicleWheel.h"
#include "GameFramework/Pawn.h"
#include "RoadSystems.h"
#include "Skyline.generated.h"

class UChaosWheeledVehicleMovementComponent;
class UCameraComponent;
class USpringArmComponent;
class AWalker;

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
    FRoadSystems Systems;
    void DrawSystems(class AHUD& Hud,float Width) const;
    bool Inside() const { return ViewIndex==2; }
    bool CanEnter(const AWalker& Walker) const;
    void Enter(AWalker& Walker);
    FString ExitPrompt() const;

private:
    UPROPERTY()
    TObjectPtr<AWalker> Driver;
    bool FindExit(FVector& Location) const;
    bool Stopped() const;
    float LastGrip = 1.f, LastRightGrip = 1.f, LastPower = 1.f;
    bool PanelOpen = false;
    void TogglePanel() { PanelOpen = !PanelOpen; }
    void Ignition() { Systems.Ignition(); }
    void Puncture() { if (PanelOpen) Systems.Puncture = true; }
    void Leak() { if (PanelOpen) Systems.Leak = true; }
    void Service();
    void ApplySystems(float Dt,float Throttle,float Brake);
    double BlockedUntil = 0;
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
    void UpdateInstruments();
    UPROPERTY()
    TObjectPtr<USceneComponent> Steering;
    UPROPERTY()
    TObjectPtr<USceneComponent> Tach;
    UPROPERTY()
    TObjectPtr<USceneComponent> Speedometer;
    UPROPERTY()
    TObjectPtr<class USceneCaptureComponent2D> RearView;
    double NextMirror = 0;
    int32 ViewIndex = 0;
};
