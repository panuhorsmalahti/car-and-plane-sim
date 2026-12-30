#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TyreTrace.generated.h"

class UInstancedStaticMeshComponent;

// What tyres leave behind when they burn: drifting smoke, and rubber from aircraft wheels spun up on landing.
UCLASS()
class UTyreTrace : public UActorComponent
{
    GENERATED_BODY()
public:
    UTyreTrace();
    virtual void TickComponent(float Dt,ELevelTick Type,FActorComponentTickFunction* Self) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

    // Size is the final width in cm, Thick 0 to 1, Tone 0 white to 1 black, 2 dust, 3 flames that turn to soot.
    void Smoke(FVector At,FVector Speed,float Size,float Life,float Thick,float Tone=.04f,float Lift=45);
    // Water or dust off a turning tyre. Speed in cm/s, Water and Dust 0 to 1, Scale 1 for a car.
    void Fling(FVector At,FVector Going,float Speed,float Water,float Dust,float Scale,float& Due,float Dt);
    // Burning fuel: tongues of flame and the soot they leave. Scale 1 is a fire a metre wide.
    void Burn(FVector At,FVector Going,float Scale,float Fierce,float& Due,float Dt);
    void Rubber(FVector From,FVector To,float Width);
    // What a wheel or a foot goes into. M_Mud reads it off the same number as the depth.
    enum EGround { Earth = 0, RoadSnow = 2, FieldSnow = 4, Foot = 6 };
    // A furrow in grass, soil or snow.
    void Furrow(FVector From,FVector To,float Width,float Dug,EGround Into=Earth);

    // Nose and main bogies of a 737: how fast each turns, in m/s at the tread.
    struct FLandingGear
    {
        double Spin[3] = {};
        FVector Last[3], Furrow[3];
        bool Soft[3] = {};
        float SprayDue[3] = {};
        bool Down[3] = {};
        bool Known = false;
        // For the sound: how far each tread lags behind the road, 0 to 1, and how many bogies have touched down.
        float Slip[3] = {}, Hard = 0;
        int32 Touches = 0;
    };
    // Ground is the height of the runway, in cm. The wheels are heavy: they take a moment to reach road speed.
    void Roll(FLandingGear& Gear,const FTransform& Body,double Speed,bool Touching,double Ground,float Dt);

    int32 PuffCount() const { return Puffs.Num(); }
    int32 PuffsMade() const { return Made; }
    int32 RubberCount() const;
    int32 FurrowCount() const { return Furrows; }
    // How far a point lies outside a car's body, in cm; below zero inside it. Measured in the car's own axes, up from the road.
    static double Outside(const FVector& Local);

private:
    struct FPuff { FVector At, Speed; float Size, Age, Life, Thick, Tone, Turn, Lift, Seed; double Floor; };
    TArray<FPuff> Puffs;
    int32 Made = 0, NextRubber = 0, NextFurrow = 0, Furrows = 0;
    void Prepare();
    // Smoke flows round the cars that stand in it.
    void GoRound(float Dt,const FVector& Eye);
    UPROPERTY()
    TObjectPtr<AActor> Scene;
    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> Cloud;
    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> Marks;
    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> Soil;
    UPROPERTY()
    TObjectPtr<class UMaterialInstanceDynamic> Haze;
    UPROPERTY()
    TObjectPtr<class UPointLightComponent> Glow;
    FVector GlowAt = FVector::ZeroVector;
    float GlowWanted = 0;
};
