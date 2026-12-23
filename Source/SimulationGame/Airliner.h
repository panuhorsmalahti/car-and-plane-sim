#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "Circuit.h"
#include "Airliner.generated.h"

class AWalker;

UCLASS()
class AAirliner : public APawn
{
    GENERATED_BODY()
public:
    AAirliner();
    static const FVector Start;
    bool Inside() const { return View==1; }
    bool CleanCockpit() const { return Inside() && !CockpitHud && !PanelOpen; }
    bool UsingCursor() const { return Inside() && CursorMode; }
    void DrawCursor(class AHUD& Hud, float Width, float Height) const;
    // Mouse delta in PlayerInput units; also used by automated camera checks.
    void ApplyLookInput(float DeltaX, float DeltaY);
    void RecenterLook();
    float GetLookYaw() const { return (float)LookYaw; }
    float GetLookPitch() const { return (float)LookPitch; }
    bool CanBoard(const AWalker& Person) const;
    void Board(AWalker& Person);
    void DrawSystems(class AHUD& Hud,float Width) const;
    void Instruments(class AHUD& Hud, float ScreenHeight) const;
    const FlightState& Readings() const { return State; }
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float Seconds) override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
private:
    UPROPERTY()
    TObjectPtr<class UCameraComponent> Camera;
    UPROPERTY()
    TObjectPtr<USceneComponent> Wheels;
    UPROPERTY()
    TObjectPtr<USceneComponent> Windshield;
    UPROPERTY()
    TObjectPtr<AWalker> Pilot;
    UPROPERTY()
    TObjectPtr<class UTurbofanSound> EngineSound;
    FlightModel* Model = nullptr;
    FlightInput Controls;
    FlightState State;
    double Pending = 0, PitchTarget = 0, BankTarget = 0;
    double LookYaw = 0, LookPitch = 0;
    static constexpr float LookSensitivity = 0.25f;
    static constexpr float CockpitBasePitch = -18.f;
    int View = 0;
    bool Failed = false;
    bool Parked = true;
    double EastOffset = 0;
    Circuit Guide;
    bool Guided = false;
    bool Accelerated = false;
    bool Battery = true, PanelOpen = false;
    bool Requested[2] = {true,true}, Fault[2] = {};
    double Charge = 100;
    bool BusPowered() const;
    bool Ready() const;
    friend class FB738Sequence;
    enum class EDeckControl { None, Battery, Lights, LeftEngine, RightEngine, Gear, Flaps,
                              Spoiler, Thrust, Circuit, Level };
    bool CursorMode = false, PanelLights = true, SpoilerLatched = false;
    FVector2D Cursor = FVector2D::ZeroVector;
    FString ClickFeedback;
    double FeedbackUntil = 0;
    void ToggleCursor();
    void ClickControl() { OperateControl(0); }
    void WheelUp() { OperateControl(1); }
    void WheelDown() { OperateControl(-1); }
    void OperateControl(int Direction);
    EDeckControl PickControl(class AHUD* Hud, FString& Hint) const;
    UPROPERTY()
    TObjectPtr<USceneComponent> BatterySwitch;
    UPROPERTY()
    TObjectPtr<USceneComponent> LightSwitch;
    bool CockpitHud = false;
    void ToggleCockpitHud() { CockpitHud = !CockpitHud; }
    void TogglePanel() { PanelOpen = !PanelOpen; }
    void ToggleBattery() { Battery = !Battery; PanelOpen = true; }
    void LeftSwitch() { ToggleEngine(0); }
    void RightSwitch() { ToggleEngine(1); }
    void FailLeft() { FailEngine(0); }
    void FailRight() { FailEngine(1); }
    void ToggleEngine(int Index);
    void FailEngine(int Index);
    void Service();
    void UpdatePower();

    void ToggleCircuit();
    void ToggleSpeed();
    UPROPERTY()
    TObjectPtr<class UProceduralMeshComponent> BodyMesh;
    UPROPERTY()
    TObjectPtr<USceneComponent> ThrustLevers;
    UPROPERTY()
    TObjectPtr<USceneComponent> GearHandle;
    UPROPERTY()
    TObjectPtr<USceneComponent> DownLocks;
    UPROPERTY()
    TArray<TObjectPtr<class UPointLightComponent>> DeckLights;
    UPROPERTY()
    TObjectPtr<class UCanvasRenderTarget2D> PfdImage;
    UPROPERTY()
    TObjectPtr<class UTexture2D> PfdBaseTexture;
    UPROPERTY()
    TObjectPtr<class UTexture2D> WhiteTexture;
    UPROPERTY()
    TArray<TObjectPtr<class UMaterialInstanceDynamic>> PfdMaterials;
    UPROPERTY()
    TObjectPtr<class UCanvasRenderTarget2D> StbyImage;
    UPROPERTY()
    TObjectPtr<class UTexture2D> StbyBaseTexture;
    UPROPERTY()
    TArray<TObjectPtr<class UMaterialInstanceDynamic>> StbyMaterials;
    UFUNCTION()
    void RenderPfd(class UCanvas* Canvas, int32 Width, int32 Height);
    UFUNCTION()
    void RenderStbyAdi(class UCanvas* Canvas, int32 Width, int32 Height);
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> Fans;
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> CentreNeedles;
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> Yokes;
    UPROPERTY()
    TObjectPtr<USceneComponent> YokeClip;
    UPROPERTY()
    TArray<TObjectPtr<class UTextRenderComponent>> InstrumentsText;
    UPROPERTY()
    TArray<TObjectPtr<class UTextRenderComponent>> PfdSpeed;
    UPROPERTY()
    TArray<TObjectPtr<class UTextRenderComponent>> PfdAlt;
    UPROPERTY()
    TArray<TObjectPtr<class UTextRenderComponent>> PfdVs;
    UPROPERTY()
    TArray<TObjectPtr<class UTextRenderComponent>> PfdHdg;
    UPROPERTY()
    TArray<TObjectPtr<class UTextRenderComponent>> NdTrk;
    UPROPERTY()
    TArray<TObjectPtr<class UTextRenderComponent>> EicasN1;
    UPROPERTY()
    TArray<TObjectPtr<class UTextRenderComponent>> AuxN2;
    UPROPERTY()
    TArray<TObjectPtr<class UTextRenderComponent>> McpDisplays;
    double NextDisplay = 0;
    void UpdateDeck(double Seconds);
    void BuildJet();
    void RestartJet();
    void ChangeView();
    void Walk();
    void CycleFlaps();
    void ToggleGear();
    FVector Door() const;
};
