#pragma once
#include "CoreMinimal.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "PersonRig.generated.h"

// Somebody on foot. The feet are planted in the world and the body moves over them, so they never slide; legs are solved from
// the hips to the feet, and the ground is felt under every step. Walking, stopping, turning and standing run into each other.
UCLASS()
class UPersonRig : public UPoseableMeshComponent
{
    GENERATED_BODY()
public:
    UPersonRig(const FObjectInitializer& Init);
    static const TArray<FString>& Names();
    bool Dress(const FString& Name,float Seed);
    // Where the body is over the ground, the way it wants to face, and how fast it goes in cm/s.
    // Puts the umbrella up at once.
    void Shelter() { Raised = 1; if (Umbrella) Umbrella->SetVisibility(true); }
    void Advance(float Dt,const FVector& Place,const FVector& Facing,float Speed,bool Rain);

    struct FFoot
    {
        FVector Plant = FVector::ZeroVector;    // the ankle over a flat foot, in the world
        FVector From = FVector::ZeroVector, Now = FVector::ZeroVector;
        float Yaw = 0, Pitch = 0;               // degrees, toes up positive
        float Step = 0;                         // through a step taken while standing, 0 to 1
        bool Swinging = false;
    };
    FFoot Feet[2];                              // left, right
    float Walking = 0;                          // 0 standing to 1 walking
    float Facing() const { return Turned; }
    FVector Joint(FName Bone) const;            // in the world, for the checks
    int32 Steps = 0;

private:
    enum EBone { Root, Pelvis, Spine1, Spine2, Spine3, Neck, Head, ThighL, CalfL, FootL, BallL, ThighR, CalfR, FootR, BallR,
        ArmL, ForeL, HandL, ArmR, ForeR, HandR, Known };
    int32 Index[Known];
    TArray<FTransform> Rest;                    // in component space
    TArray<int32> Parent;
    TArray<FQuat> Turn;                         // from the rest pose, in component space
    TArray<FVector> At;
    TArray<uint8> Curl;                         // 1 to 3 along a finger
    TArray<FVector> CurlAxis;
    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> Umbrella;
    float Sole = 0, Height = 175, Cycle = 0, Turned = 0, Ground = 0, Clock = 0, Seed = 0, Raised = 0, Drop = 0;
    bool Placed = false;
    float Feel(const FVector& Where) const;
    void Stride(float Dt,const FVector& Place,const FVector& Ahead,float Speed);
    void Stand(float Dt,const FVector& Place,const FVector& Ahead);
    void Pose(float Dt,const FVector& Place);
};
