#pragma once

#include "CoreMinimal.h"
#include "ChaosVehicleWheel.h"
#include "GameFramework/Pawn.h"
#include "RoadSystems.h"
#include "R34Suspension.h"
#include "R34SuspensionRig.h"
#include "TyreTrace.h"
#include "CameraFeel.h"
#include "WetGlass.h"
#include "Skyline.generated.h"

class UChaosWheeledVehicleMovementComponent;
class UCameraComponent;
class USpringArmComponent;
class UInstancedStaticMeshComponent;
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
    UPROPERTY()
    TObjectPtr<class UCarDamage> Damage;
    UPROPERTY()
    TObjectPtr<class UCarLamps> Lamps;
    // Automatic headlamps come on in the dark and in heavy weather.
    enum EHeadlamps { Automatic, LampsOn, LampsOff };
    int32 Headlamps = Automatic;
    bool MainBeam = false, Hazard = false;
    int32 Signal = 0;            // -1 left, 1 right
    bool HeadlampsLit() const;
    int32 WiperLever = FSkylineWipers::Automatic;
    FSkylineWipers Wipers;
    // New bodywork and running gear; Patch only makes it drive again.
    void Repair();
    void PatchUp();
    void DrawSystems(class AHUD& Hud,float Width) const;
    // Live tyre temperatures, pressures, wear and grip.
    void DrawTires(class AHUD& Hud,float Width,float Height) const;
    bool Inside() const { return ViewIndex==2; }
    bool ShowsSystems() const { return PanelOpen; }
    bool CleanCabin() const { return Inside() && !CabinHud && !PanelOpen; }
    bool IsClutchHeld() const { return bClutchHeld; }
    float ScreechLevel() const { return TireScreechLevel; }
    float PeakScreechLevel() const { return ScreechPeakLevel; }
    int32 SkidMarkCount() const;
    int32 SmokePuffs() const { return Trace ? Trace->PuffsMade() : 0; }
    int32 MudTrackCount() const;
    float PuddleUnder(int32 Wheel) const { return Puddle[Wheel]; }
    // Share of the wheels on grass or another soft surface.
    float OnGrass() const { return (Soft[0]+Soft[1]+Soft[2]+Soft[3])/4; }
    void NextView() { View(); }
    float GetLookYaw() const { return LookYaw; }
    float GetLookPitch() const { return LookPitch; }
    // Mouse delta in PlayerInput units; also used by automated camera checks.
    void ApplyLookInput(float DeltaX, float DeltaY);
    // A test has set the camera up for a picture: leave it alone.
    bool Posed = false;
    void ApplyFieldOfView();
    void RecenterLook();
    bool CanEnter(const AWalker& Walker) const;
    void Enter(AWalker& Walker);
    FString ExitPrompt() const;
    // A computer driver's inputs, used instead of the keys while On.
    struct FPilot { bool On = false; float Throttle = 0, Brake = 0, Steer = 0; };
    FPilot Pilot;
    // What is fitted now, and how much faster than in life the tyres and the fuel go.
    FR34Setup Setup;
    float Use = 1;
    void Fit(const FR34Setup& New);
    // The one in the player's settings.
    static FR34Setup Chosen();
    // The same with the tyres the job or the owner's purse decides on.
    FR34Setup Wanted() const;
    TOptional<int32> Compound;
    // The player's own car of the career: no free repairs, and it keeps its wear.
    bool Owned = false;
    void Load(const struct FCarWear& Wear);
    void Store(struct FCarWear& Wear) const;
    // Waiting for the start: brakes on, throttle ignored.
    bool Held = false;
    // Opponents use a lighter model without working mirrors, and nobody can get in. Set before BeginPlay.
    bool Rival = false;
    FLinearColor Paint = FLinearColor(0,0,0,0);   // clear keeps Bayside Blue
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    // Set the car down at rest, in first gear.
    void PlaceAt(const FTransform& Pose);
    // Leave the seat and reappear on foot, parking the car where it is.
    void StepOut(FVector Location,FRotator Facing);

private:
    UPROPERTY()
    TObjectPtr<AWalker> Driver;
    bool FindExit(FVector& Location) const;
    bool Stopped() const;
    float LastGrip = 1.f, LastRightGrip = 1.f, LastPower = 1.f;
    bool PanelOpen = false;
    bool CabinHud = true;
    void ToggleCabinHud() { CabinHud = !CabinHud; }
    void TogglePanel() { PanelOpen = !PanelOpen; }
    void Ignition() { Systems.Ignition(); }
    void CycleLamps() { Headlamps = (Headlamps+1)%3; }
    void FlipBeam() { MainBeam = !MainBeam; }
    void SignalLeft() { Signal = Signal<0 ? 0 : -1; SignalTurned = 0; }
    void SignalRight() { Signal = Signal>0 ? 0 : 1; SignalTurned = 0; }
    void FlipHazard() { Hazard = !Hazard; }
    void CycleWipers() { WiperLever = (WiperLever+1)%4; }
    float SprayDue[4] = {};
public:
    // What driving leaves on the car, each 0 clean to 1: road dust, mud, brake dust, fine scratches. Rain washes the first two off.
    float Grime[4] = {.10f,0,.08f,.05f};
private:
    float WearShown[4] = {-1,-1,-1,-1};
    void UpdateGrime(float Dt);
    float SignalTurned = 0;
    void UpdateLamps(float Dt);
    UPROPERTY()
    TArray<TObjectPtr<class UMaterialInstanceDynamic>> Backlit;
    void Puncture() { if (PanelOpen) Systems.Puncture = true; }
    void Leak() { if (PanelOpen) Systems.Leak = true; }
    void Service();
    UFUNCTION()
    void Struck(AActor* Self,AActor* Other,FVector Impulse,const FHitResult& Hit);
    // One contact arrives in several reports a frame; they count together.
    struct FContact { FVector Point = FVector::ZeroVector, Normal = FVector::ZeroVector; double Impulse = 0; bool Ground = false; TWeakObjectPtr<ASkyline> Other; };
    FVector LastVelocity = FVector::ZeroVector, NowVelocity = FVector::ZeroVector, LastSpin = FVector::ZeroVector;   // m/s, rad/s
    TArray<FContact> Contacts;
    static constexpr float Bounce = .1f;
    void WorkClutch(float Dt,float Throttle);
    float RoadRevs = 0, FreeRevs = 900;
    int32 LastGear = 0;
    double Settled = 0;   // world time from which suspension shocks count
    void ApplyDamage(float Dt);
    void ApplySystems(float Dt,float Throttle);
    double BlockedUntil = 0;
    UPROPERTY()
    TObjectPtr<class USkylineSound> MotorSound;
    UPROPERTY()
    TObjectPtr<class UTireScreechSound> ScreechSound;
    UPROPERTY()
    TObjectPtr<class URideSound> RideSound;
    void UpdateRide(float Dt);
    void UseDoor();
    float DoorAjar = 0, JoltRest = 0;
    int32 HeardGear = 1, HeardStroke = 0, HeardStalks = -1;
    bool HeardBlink = false, HeardBrake = true;
    void UpdateMotorSound(float Load);
    float TireScreechLevel = 0.f, ScreechPeakLevel = 0.f;
    float RoadTemperature = 25.f;
    bool bClutchHeld = false;
    int32 ClutchGear = 0;
    float LookYaw = 0.f, LookPitch = 0.f;
    float LookIdle = 0;          // seconds since the mouse last moved the view
    void AimCamera(float Dt);
    // Lag, lean, shake and the wider view at speed, and the same in the controller.
    FCameraFeel Feel;
    int32 FeltGear = 1;
    void FeelMotion(float Dt);
public:
    const FCameraFeel& Felt() const { return Feel; }
private:
    static constexpr float LookSensitivity = 0.25f;
    void PressClutch();
    void ReleaseClutch();
    void UpdateScreech(float DeltaSeconds);
    // Skid marks live on a world-space instanced mesh so they stay behind the car.
    UPROPERTY()
    TObjectPtr<AActor> SkidMarkActor;
    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> SkidMarks;
    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> MudTracks;
    UPROPERTY()
    TObjectPtr<class UMaterialInstanceDynamic> Mud;
    struct FSkidTrail { FVector LastPoint = FVector::ZeroVector; bool bActive = false, Muddy = false; int32 Into = 0; };
    FSkidTrail SkidTrails[4];
    // Smoke once a tread has been dragged long enough to get hot.
    UPROPERTY()
    TObjectPtr<UTyreTrace> Trace;
    float Scorch[4] = {}, SmokeDue[4] = {};
    void UpdateSmoke(int32 Wheel,float Slide,float Load,float Wet,float Dt);
    int32 SkidMarkWriteIndex = 0;
    int32 MudWriteIndex = 0;
    static constexpr int32 MaxSkidMarks = 1600, MaxMudTracks = 3000;
    float Soft[4] = {}, Puddle[4] = {}, Snowy[4] = {}, Icy[4] = {};
    void FeelGround();
    void BuildSkidMarks();
    static void PlaceMark(UInstancedStaticMeshComponent& Marks,const FTransform& Transform,int32 Limit,int32& Next,float Dug=-1);
    void UpdateSkidMarks();
    UPROPERTY()
    TObjectPtr<USpringArmComponent> Boom;
    UPROPERTY()
    TObjectPtr<UCameraComponent> Camera;
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> Wheels;
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> WheelUprights;
    void BuildBody();
    void BuildOpponent(FVector Road);
    FR34SuspensionRig Suspension;
    void BuildMirrors(const class FVehicleArt& Art, FVector Road);
    bool CaptureMirror(int32 Index,const FVector& Eye);
    void UpdateMirrors();
    void Shift(int Direction);
    void Engage(int32 Gear);
    // A wheel, pedals and a shifter, when there are any.
    void WorkWheel(float Dt);
    float Bite = 1, KnockLeft = 0;          // share of the clutch taken up

    
    float WheelForce = 0, RimRate = 0, LastRim = 0;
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
    TObjectPtr<USceneComponent> FuelNeedle;
    UPROPERTY()
    TObjectPtr<USceneComponent> CoolantNeedle;
    UPROPERTY()
    TObjectPtr<USceneComponent> OilNeedle;
    UPROPERTY()
    TObjectPtr<USceneComponent> GearLever;
    UPROPERTY()
    TObjectPtr<USceneComponent> HandbrakeLever;
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> Pedals;     // clutch, brake, throttle
    float SteeringWheelAngle = 0, LeverGate = -1, LeverFore = 1, ClutchTravel = 0;
    void AnimateControls(float Dt);
    int32 SelectedGear() const;
    UPROPERTY()
    TObjectPtr<class UCanvasRenderTarget2D> MfdImage;
    UPROPERTY()
    TObjectPtr<class UTextRenderComponent> Odometer;
    UPROPERTY()
    TObjectPtr<class UMaterialInstanceDynamic> MfdMaterial;
    UFUNCTION()
    void RenderMfd(class UCanvas* Canvas,int32 Width,int32 Height);
    float DistanceKm = 0;
    double NextMfd = 0;
    friend class FDriveSequence;
    friend class FControllerSequence;
    friend class FDamageSequence;
    friend class AFilm;
    friend class FSuspensionSequence;
    friend class FCabinSequence;
    UPROPERTY()
    TObjectPtr<class USceneCaptureComponent2D> RearView;
    UPROPERTY()
    TArray<TObjectPtr<class USceneCaptureComponent2D>> SideMirrors;
    UPROPERTY()
    TArray<TObjectPtr<class UProceduralMeshComponent>> MirrorSurfaces;
    int32 NextSide = 0;
    int32 NextExteriorMirror = 0;
    double NextExteriorCapture = 0;
    double NextSideMirror = 0;
    double NextMirror = 0;
    int32 ViewIndex = 0;
};
