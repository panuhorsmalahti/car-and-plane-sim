#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Components/BoxComponent.h"
#include "CarDamage.generated.h"

class UProceduralMeshComponent;
class UInstancedStaticMeshComponent;
struct FProcMeshVertex;
struct FR34Damage;

// One blow to the body, in the model's own centimetres (x forward, y right, z up from the road).
// The obstacle's shape is pressed into the car along Push: every line across the contact has its
// own depth, the metal there is squeezed against what lies behind it, and it buckles as it folds.
struct FCrush
{
    FVector Push = FVector::ForwardVector;  // from the car towards the obstacle
    FVector Across = FVector::RightVector, Up = FVector::UpVector;
    double Face = 226;                      // how far out the skin reached along Push
    double Depth = 0;                       // deepest dent, cm
    double Scuff = 0;                       // paint damage, 0 to 1
    static constexpr double Cell = 14;
    int32 Columns = 0, Rows = 0;
    double Left = 0, Bottom = 0;
    TArray<float> Dent;                     // cm, per cell
    TArray<float> Touch;                    // 0 to 1, per cell

    double Sample(const TArray<float>& Field,const FVector& P) const;
    // Where a point of the body ends up, relative to where it was.
    FVector Move(const FVector& P) const;
    double Squeeze(const FVector& P) const;   // cm along the push alone
    double Mark(const FVector& P) const;      // paint damage at a point
    // Crush depth in cm from the speed lost at the contact, for the share of the face that was hit.
    static double DepthFor(double Speed,double Overlap,const FVector& Push);
    static double Limit(const FVector& Push);
};

// The body tub with the roof and pillars on top as a second shape of the same rigid body. The roof
// lets the car roll over without sinking into the ground; it does not change mass or inertia.
UCLASS()
class UChassisBox : public UBoxComponent
{
    GENERATED_BODY()
public:
    // Shapes shared between cars would be checked for having one box only.
    UChassisBox() { bUseArchetypeBodySetup = false; }
    virtual void UpdateBodySetup() override;
};

// Crash damage of one R34: what is bent, broken and leaking, and how the body looks for it.
UCLASS()
class UCarDamage : public UActorComponent
{
    GENERATED_BODY()
public:
    UCarDamage();
    struct FCorner
    {
        float Toe = 0, Camber = 0;     // degrees added to the healthy geometry
        float Back = 0, In = 0;        // cm the hub has been pushed back and inboard
        float Weak = 0;                // 0 healthy, 1 no spring or damper left to speak of
        float Rub = 0;                 // N m, bodywork against the tyre
        float Leak = 0;                // bar per second
        float Gas = 1;                 // share of the tyre's gas still there
        bool Broken = false;           // the wheel hangs on by its links; no drive
        bool Hurt() const { return FMath::Abs(Toe)>.15f || FMath::Abs(Camber)>.3f || Weak>.05f || Rub>20 || Leak>0 || Gas<.95f || Broken; }
    };
    enum EZone { FrontLeft, Front, FrontRight, SideLeftFront, SideLeftRear, SideRightFront, SideRightRear, RearLeft, Rear, RearRight, Roof, ZoneCount };
    enum ELoose { MirrorLeft, MirrorRight, Wing, GlassLeft, GlassRight, GlassRear, LooseCount };

    FCorner Corners[4];
    float Zones[ZoneCount] = {};       // cm crushed
    float Radiator = 0, Intercooler = 0, Engine = 0;   // 0 fine to 1 destroyed
    float DragShare = 0, FrontAero = 0, RearAero = 0;  // extra drag, lost downforce shares
    float Windscreen = 0;              // reach of the cracks, m
    bool Lamps[4] = {};                // broken, FL FR RL RR
    bool Lost[LooseCount] = {};
    float Worst = 0;                   // m/s, the hardest blow so far
    int32 Blows = 0;

    bool Any() const { return Blows>0; }
    // Something that changes the drive, not just the looks.
    bool Mechanical() const;
    // Up to four short fault names for the panel.
    TArray<FString> Faults() const;
    void DrawHud(class AHUD& Hud,float X,float Y) const;

    // The deformable skin, the mirror glass and where the model's origin sits on the chassis.
    // The undamaged static copy of a skin, shown until the first dent.
    void Cover(UProceduralMeshComponent* Skin,const TArray<class UMeshComponent*>& Rigid);
    void Fit(const TArray<UProceduralMeshComponent*>& Skins,const TArray<UProceduralMeshComponent*>& Mirrors,FVector Origin);
    // A contact with something solid. Speeds in m/s, world space positions.
    void Strike(double Speed,double Sliding,const FVector& Point,const FVector& Normal,bool Ground,double Closing);
    // Shock through a wheel that ran out of suspension travel, N s.
    void Shock(int32 Wheel,float Impulse);
    // Revs forced past the red line by the wheels. It costs power but never stops the engine.
    void OverRev(float Dt,float Rpm);
    void Advance(float Dt,float Speed,bool Running,float Coolant);
    // Everything as new.
    void Repair();
    // What marshals can do at the roadside: it drives again, but still looks like it feels.
    void Patch();
    void Publish(FR34Damage& Out) const;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

    double LastUpdateMs = 0;           // cost of the latest dent, for the checks
    double Displaced(FVector Local) const;   // cm the skin nearest to a chassis point has moved, for the checks

private:
    struct FPanel
    {
        TWeakObjectPtr<UProceduralMeshComponent> Mesh;
        int32 Section = 0;
        TArray<FProcMeshVertex> Fresh;       // before the first blow
        TArray<uint32> Indices;
        bool Glass = false, Paint = false, Lamp = false;
        bool Dirty = false;
    };
    TArray<FPanel> Panels;
    TArray<TWeakObjectPtr<UProceduralMeshComponent>> MirrorGlass;
    TMap<TWeakObjectPtr<UProceduralMeshComponent>,TArray<TWeakObjectPtr<UMeshComponent>>> Covers;
    void Bare(UProceduralMeshComponent* Skin,bool Dented);
    FVector Offset = FVector::ZeroVector;


    bool Imprint(FCrush& Crush,const FVector& Point,bool Ground,double Speed,double& Overlap) const;
    void Dent(const FCrush& Crush);
    void Suffer(const FCrush& Crush,double Speed,const FVector& At);
    void Shed(ELoose Part,const FVector& Velocity);
    void Crack(const FVector& At,float Reach);
    void Show();

    // Loose pieces, glass and sparks, steam.
    struct FShard { FVector At, Speed; FRotator Turn, Spin; float Size, Age, Life; int32 Kind; };
    struct FPuff { FVector At, Speed; float Size, Age, Life, Dark; };
    TArray<FShard> Shards;
    TArray<FPuff> Puffs;
    void Scatter(const FVector& At,const FVector& Away,int32 Count,int32 Kind);
    void Animate(float Dt);
    double Due = 0;
    UPROPERTY()
    TObjectPtr<AActor> Scene;
    UPROPERTY()
    TArray<TObjectPtr<UInstancedStaticMeshComponent>> Bits;
    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> Smoke;
    UPROPERTY()
    TArray<TObjectPtr<AActor>> Debris;
    UPROPERTY()
    TObjectPtr<class UCrashSound> Sound;

    // The blow in progress. One crash arrives as several contacts in a row.
    struct FPulse { double Time = -10, Start = -10, Speed = 0, Shown = 0, Most = 0; FVector Push = FVector::ZeroVector; } Pulse;
    double LastScuff = -10, LastSpark = -10;
};
