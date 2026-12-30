#pragma once
#include "CoreMinimal.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Lamps.generated.h"

// The glow seen around lamps (Tools/Art/light_materials.py). Each is one card in a shared draw call.
UCLASS()
class UGlowCards : public UInstancedStaticMeshComponent
{
    GENERATED_BODY()
public:
    // Night: only shine as far as it is dark.
    static UGlowCards* Make(USceneComponent* Parent,bool Night);
    // Facing 1 is seen only from ahead, 0 from everywhere. Colour carries the brightness.
    int32 Put(FVector At,FLinearColor Colour,float Size,FVector Way=FVector::ForwardVector,float Facing=0);
    void Shine(int32 Index,FLinearColor Colour);
    void Move(int32 Index,FVector At);
private:
    TArray<FLinearColor> Shown;
};

// Street, apron and building lights. All of them are drawn; the ones that matter most to the picture get one of a
// few real lights, handed on as the camera moves.
USTRUCT()
struct FLamplight
{
    GENERATED_BODY()
    struct FPost
    {
        FVector At, Way;
        FLinearColor Colour;
        float Candela, Radius, Cone;
        float Weight = 1;       // counts as this much nearer
        double Floor = 0;       // height of the ground it lights
    };
    void Build(USceneComponent* Root);
    // Pool is the radius of the patch it lights on the ground, seen from afar. Zero for none.
    void Add(const FPost& Post,float Pool,float Size=26);
    void Finish();
    void Follow(FVector Eye,FVector Look,float Dark,float Real);
    int32 Count() const { return Posts.Num(); }
    int32 Lit() const { return Shining; }
    UGlowCards* Cards() const { return Glow; }
    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> Pools;
    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> SmallPools;
    void Patch(FVector At,float Radius,FLinearColor Colour,bool Small);
private:
    TArray<FPost> Posts;
    UPROPERTY()
    TObjectPtr<UGlowCards> Glow;
    UPROPERTY()
    TArray<TObjectPtr<class USpotLightComponent>> Lights;
    TArray<int32> Holds;
    int32 Shining = 0;
};

// The lamps of a car: which are on, the light they throw and the glow around them.
UCLASS()
class UCarLamps : public USceneComponent
{
    GENERATED_BODY()
public:
    UCarLamps();
    enum ELamp { Dip, High, Side, Tail, Brake, Stop, Turn, Fog, Back, Kinds };
    struct FState { bool On = false, Main = false, Brake = false, Back = false, Left = false, Right = false, Fog = false; };
    // Finishes named lamp:<kind><side> light up. Beams: 2 for lights with shadows, 1 for a single plain one.
    void Fit(const TArray<TPair<FName,class UMaterialInstanceDynamic*>>& Finishes,FVector Origin,int32 Beams);
    void Set(const FState& State,float Dt);
    // Front left, front right, rear left, rear right.
    bool Dead[4] = {};
    bool Blinking() const { return Flash; }
    float Shining(ELamp Kind,bool Right) const { return Heat[Right][Kind]; }
private:
    struct FPart { TWeakObjectPtr<UMaterialInstanceDynamic> Look; int32 Kind; int32 Side; FLinearColor Cold; float Share, Shown = -1; };
    TArray<FPart> Parts;
    struct FHalo { int32 Card, Kind, Side; FLinearColor Colour; };
    TArray<FHalo> Halos;
    UPROPERTY()
    TObjectPtr<UGlowCards> Glow;
    UPROPERTY()
    TArray<TObjectPtr<class USpotLightComponent>> Beams;
    UPROPERTY()
    TArray<TObjectPtr<UMaterialInstanceDynamic>> Patterns;
    UPROPERTY()
    TArray<TObjectPtr<class UPointLightComponent>> Rear;
    float Heat[2][Kinds] = {};
    float BlinkClock = 0;
    bool Flash = false;
};
