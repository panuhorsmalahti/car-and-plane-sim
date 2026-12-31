#pragma once
#include "CoreMinimal.h"
#include "CameraFeel.h"
#include "GameFramework/Pawn.h"
#include "Circuit.h"
#include "DeckComputer.h"
#include "DeckGuidance.h"
#include "JetElectrics.h"
#include "GearRig.h"
#include "AirframeRig.h"
#include "TyreTrace.h"
#include "WetGlass.h"
#include "Airliner.generated.h"

class AWalker;

UCLASS()
class AAirliner : public APawn
{
    GENERATED_BODY()
public:
    AAirliner();
    static const FVector Start;
    // Of the runway the aircraft starts on.
    const FRunwayEnd& Base() const;
    const FRunwayEnd* Beam(int32 Side) const;
    bool Inside() const { return View==1; }
    void NextView() { ChangeView(); }
    bool ShowsSystems() const { return PanelOpen; }
    bool CleanCockpit() const { return Inside() && !CockpitHud && !PanelOpen; }
    bool UsingCursor() const { return Inside() && CursorMode; }
    void DrawCursor(class AHUD& Hud, float Width, float Height) const;
    // The sight goes without oxygen. Then words heard on the selected radio.
    void DrawFaint(class AHUD& Hud,class UCanvas& Canvas) const;
    void DrawRadio(class AHUD& Hud, float Width) const;
    // Mouse delta in PlayerInput units; also used by automated camera checks.
    void ApplyLookInput(float DeltaX, float DeltaY);
    // A test has set the camera up for a picture: leave it alone.
    bool Posed = false;
    void ApplyFieldOfView();
    const FCameraFeel& Felt() const { return Feel; }
    // Scroll wheel steps: positive narrows the flight deck view.
    void ZoomView(int32 Steps);
    float GetZoom() const { return Zoom; }
    void RecenterLook();
    float GetLookYaw() const { return (float)LookYaw; }
    float GetLookPitch() const { return (float)LookPitch; }
    bool CanBoard(const AWalker& Person) const;
    void Board(AWalker& Person);
    void DrawSystems(class AHUD& Hud,float Width) const;
    void Instruments(class AHUD& Hud, float ScreenHeight) const;
    const FlightState& Readings() const { return State; }
    // The crew or the guided circuit is flying.
    bool Helped() const { return Crewed || Guided; }
    bool Wrecked() const { return Failed; }
    void LoseEngine(int32 Index) { FailEngine(Index); }
    float BrakeShare = 1;           // what worn brakes still do
    // Names of the amber annunciators that light the master caution.
    FString Cautions() const;
    // Speaks to whoever is on the selected radio.
    void Call();
    // The leg of the guided circuit, or -1 when the player flies.
    // Whether the flight computer takes it somewhere else.
    void Route(TArray<FVector2D>& Way) const;       // on the map, from here on
    bool Routed() const { return Computer.Active.Legs.Num()>1 && !Guided; }
    int32 GuidedLeg() const { return Guided ? int32(Guide.leg) : -1; }
    // Whether that frequency is on the headset.
    bool Hears(int32 Frequency) const;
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
    UPROPERTY()
    TObjectPtr<UTyreTrace> Trace;
    UTyreTrace::FLandingGear Bogies;
    FGearRig Rig;
    FAirframeRig Surfaces;
    // Everything on the flight deck. Only drawn for an eye that is in there: the real nose is slimmer than the room inside.
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> DeckParts;
    UPROPERTY()
    TObjectPtr<class UAirframeSound> AirframeSound;
    // The lamps over and under the fuselage while they flash.
    UPROPERTY()
    TObjectPtr<USceneComponent> BeaconLens;
    double HeardFlaps = 0, HeardGear = 1;
    // Parts fixed to the wings that are not in their mesh: the fans, the lamps and the glow around them.
    void BendWings(double Seconds);
    void HangOnWings();
    TArray<FVector> LampPlaces;
    TArray<float> LampPower;       // candelas
    void UpdateAirframeSound(const FVector& Ear,bool OnBoard,double Seconds);
    FlightModel* Model = nullptr;
    FlightInput Controls;
    FlightState State;
    double Pending = 0, PitchTarget = 0, BankTarget = 0;
    double LookYaw = 0, LookPitch = 0;
    // The controls on the desk (YokeFlight.cpp): deflections -1 to 1, right and back positive.
    struct FYoke { bool On = false; double Pitch = 0, Roll = 0, Yaw = 0, Brake = 0, Thrust = -1; int32 Trim = 0; };
    FYoke Yoke;
    bool YokeLive = false, LeverLive = false;
    double YokeTrim = 0, LeverSeen = -1, HeldPitch = 0, HeldBank = 0;
    void ReadYoke(float Dt);
    void FlyYoke();
    float Zoom = 1;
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
    FJetElectrics Power;
    double ElectricDue = 0;
    bool BusPowered() const { return Power.Any(); }
    // Works out the buses again; also right after a switch is thrown.
    void Electrify(double Seconds=0);
    void ResetPower();
    bool DriveGone[2] = {}, PassOxygen = false;
    // Engine start: air to the starter, fuel and spark, and what the engine control does about a bad one.
    bool Cranking[2] = {}, Assisted[2] = {}, FuelCut[2] = {}, Early[2] = {};
    double StartHeat[2] = {}, Unlit[2] = {}, ApuCooling = 0;
    void UpdateStart(int32 Side,double Seconds);
    bool Sparking(int32 Side) const;
    void MoveStartLever(int32 Side);
    FString StartStep() const;
    // Fire switches: pulled they shut everything of their engine, turned they empty a bottle into it.
    bool FirePulled[3] = {}, BottleUsed[3] = {};
    void OperateFire(int32 Unit,int32 Direction);
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> FireHandles;
    double ClackUntil = 0, ShakeUntil = 0, SlatsUntil = 0, Restowing = 0;
    TMap<FName,double> Springs;
    // Other aircraft as the transponder sees them, and how fast they climb.
    TMap<int32,FVector2D> Climbing;
    void DrawTraffic(class UCanvas* Canvas,int32 Side,const FVector2D& Centre,double Radius) const;
    bool Ready() const;
    friend class FCareerSequence;
    friend class FB738Sequence;
    friend class FControllerSequence;
    friend class FRouteSequence;
    friend class FJetStartSequence;
    friend class AFilm;
    enum class EDeckControl { None, Battery, Lights, LeftEngine, RightEngine, Gear, Flaps,
                              Spoiler, Thrust, Circuit, Level, Cdu, CduFocus, Mcp, Efis, Overhead, Trim, Fire, Extra };
    bool CursorMode = false, PanelLights = true, SpoilerLatched = false;
    FVector2D Cursor = FVector2D::ZeroVector;
    FString ClickFeedback;
    double FeedbackUntil = 0;
    void ToggleCursor();
    void ClickControl() { OperateControl(0); }
    void WheelUp() { OperateControl(1); }
    void WheelDown() { OperateControl(-1); }
    void OperateControl(int Direction);
    struct FDeckHit
    {
        EDeckControl Id = EDeckControl::None;
        FString Hint, Key;
        int32 Side = 0;
    };
    FDeckHit PickControl(class AHUD* Hud) const;
    FDeckComputer Computer;
    FDeckGuidance Guidance;
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> McpPointers;
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> McpLamps;
    void UpdateMcp();
    void OperateMcp(const FDeckHit& Hit,int32 Direction);
    void OperateEfis(const FDeckHit& Hit,int32 Direction);
    // Yoke switches, the chronometer and the standby altimeter setting.
    void OperateExtra(const FDeckHit& Hit,int32 Direction);
    int32 ChronoState = 0, StandbyBaro = 1013;
    double ChronoStart = 0, ChronoHeld = 0;
    double ChronoSeconds() const { return ChronoState==1 ? FlightSeconds-ChronoStart : ChronoHeld; }
    int32 Barometer[2] = {1013,1013};
    int32 Minimum[2] = {200,200};
    bool Centered[2] = {};
    bool Airports[2] = {true,true};
    bool Waypoints[2] = {true,true};
    bool MapData[2] = {};
    bool FlightPath[2] = {};
    bool Meters[2] = {};
    bool WeatherRadar[2] = {}, Terrain[2] = {}, ShowStations[2] = {}, ShowPosition[2] = {};
    bool VorPointer[2][2] = {{true,false},{false,true}};
    int32 FocusedCdu = INDEX_NONE;
    FVector2D SavedLook = FVector2D::ZeroVector;
    FVector SavedEye = FVector::ZeroVector;
    void FocusCdu(int32 Side);
    void LeaveFocus();
    static FVector CduPoint(int32 Side,double Y,double Z);
    void DrawCdu(class UCanvas* Canvas,int32 Side);
    UFUNCTION()
    void RenderCduLeft(class UCanvas* Canvas,int32 Width,int32 Height);
    UFUNCTION()
    void RenderCduRight(class UCanvas* Canvas,int32 Width,int32 Height);
    TMap<FName,int32> Settings;
    TSet<FName> OpenGuards;
    int32 Setting(FName Key) const;
    void SetSetting(FName Key,int32 Position);
    // False while a pulled circuit breaker or a dead bus leaves a switch, lamp, gauge, screen or circuit without power.
    bool Fed(FName Key) const;
    bool SwitchOn(FName Key) const;
    bool ApuPower() const;
    bool GroundPower() const;
    bool TransferBus(int32 Side) const { return Power.Live[FJetElectrics::Transfer1+Side]; }
    // Whole while no breaker of it is pulled, whatever the buses do.
    bool Whole(FName Key) const;
    bool ApuReady() const;
    bool IsolationOpen() const;
    bool DuctPressure(int32 Side) const;
    bool PackRunning(int32 Side) const;
    int32 AntiIceCount() const;
    bool LampOn(FName Key) const;
    double GaugeValue(FName Key) const;
    FString WindowText(FName Key) const;
    FString OverheadState(FName Key) const;
    bool OverheadTurns(FName Key) const;
    bool HydraulicPower(int32 Side) const;
    bool GeneratorOnline(int32 Side) const;
    void ResetOverhead();
    void OperateOverhead(FName Key,int32 Direction=0);
    void UpdateOverhead();
    void BuildOverhead(const class FVehicleArt& Art);
    double ApuSpool = 0, CabinAltitude = 0, CabinTemperature = 21;
    double ApuExhaust = 0, FuelTemperature = 12, OutflowValve = 1;
    double HighestAltitude = 0;     // of this flight, ft
    double FlightAltitude = 35000, LandAltitude = 200;
    bool ApuStarted = false;
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> OverheadHandles;
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> OverheadLamps;
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> OverheadGuards;
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> OverheadNeedles;
    UPROPERTY()
    TArray<TObjectPtr<class UTextRenderComponent>> OverheadText;
    UPROPERTY()
    TObjectPtr<USceneComponent> Wipers[2];
    FWiper WiperStrokes[2];
    FWetGlass DeckGlass;
    UPROPERTY()
    TArray<TObjectPtr<class UPointLightComponent>> AircraftLights;
    TArray<FName> AircraftLightKeys;
    UPROPERTY()
    TObjectPtr<class UGlowCards> LampGlow;
    TArray<int32> LampCards;
    TArray<FLinearColor> LampColours;
    UPROPERTY()
    TObjectPtr<USceneComponent> FlapHandle;
    UPROPERTY()
    TObjectPtr<USceneComponent> Tiller;
    UPROPERTY()
    TObjectPtr<USceneComponent> SpoilerHandle;
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> FuelHandles;
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> TrimWheels;
    UPROPERTY()
    TArray<TObjectPtr<class UMaterialInstanceDynamic>> LampMaterials;
    UPROPERTY()
    TObjectPtr<class UPointLightComponent> PedestalLight;
    bool Shows(const class UPointLightComponent& Lamp) const;
    // Printed panels and screens whose brightness the knobs adjust.
    TArray<TPair<FName,class UMaterialInstanceDynamic*>> DeckMaterials;
    // Active and standby pairs for COM 1, COM 2, NAV 1 and NAV 2.
    int32 Frequencies[8] = {};
    TSet<FName> Acknowledged;
    bool Burning[2] = {}, Silenced = false, HornSilenced = false;
    int32 SquawkHigh = 020, SquawkLow = 0;
    double N1Reference = 0, SpeedReference = 0, AileronTrim = 0, RudderTrim = 0, FuelAtReset = 0, IdentUntil = 0;
    void ResetPanels();
    void UpdatePanels();
    bool OperatePanel(FName Key,int32 Direction,bool Value);
    bool PanelLamp(FName Key,bool& Lit) const;
    FString PanelWindow(FName Key) const;
    void ApplyPanelControls(struct FlightInput& Sent) const;
    bool FireAlarm() const;
    UPROPERTY()
    TObjectPtr<class UCockpitSound> DeckAudio;
    // Crew oxygen: bottle pressure, and how far lack of it has dulled the pilot, 1 when unconscious.
    double OxygenPsi = 1500, Hypoxia = 0, OxygenTest = 0;
    void UpdateOxygen(double Seconds);
    bool MaskOn(int32 Side) const { return Setting(Side ? TEXT("OXY MASK R") : TEXT("OXY MASK L"))>0; }
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> OxygenMask;
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> OxygenDoors;
    UPROPERTY()
    TArray<TObjectPtr<class UPointLightComponent>> MapLights;
    double IrsAlign[2] = {1,1}, MessageUntil = 0, MessageRepeat = 0;
    bool IrsFault[2] = {}, Raining = false, CautionSounding = false;
    int32 CabinSigns = 0;
    FString LastMessage;
    bool Listening(const TCHAR* Source) const;
    bool AttitudeValid(int32 Side) const;
    bool NavigationValid(int32 Side) const;
    bool AirspeedUnreliable(int32 Side) const;
    FString RadioMessage(int32 Radio) const;
    void UpdateAvionics(float Seconds);
    // Fog or frost on each forward window, 0 clear to 1 opaque.
    FCameraFeel Feel;
    bool Flown = false;
    float FlameDue[2] = {};
    void UpdateHeat(float Dt);
    double Sinking = 0;
    void FeelMotion(float Dt);
    double WindowFog[2] = {}, SquelchUntil = 0, IgniterClock = 0;
    FString Interphone() const;
    void DrawRadioAids(class UCanvas* Canvas,int32 Side,bool Primary);
    bool GearHorn() const;
    // Six percent above the stalling speed for the weight, flaps and turn.
    bool StickShaker() const { return (!State.onGround && !Failed && State.knots<1.06*Handling::Stall(State.flaps,State.massKg)*FMath::Sqrt(FMath::Max(State.load,.5))) || FlightSeconds<ShakeUntil; }
    void UpdatePedestal();
    bool CockpitHud = false;
    void ToggleCockpitHud() { CockpitHud = !CockpitHud; }
    void TogglePanel() { PanelOpen = !PanelOpen; }
    void ToggleBattery() { Battery = !Battery; PanelOpen = true; Electrify(); }
    void LeftSwitch() { ToggleEngine(0); }
    void RightSwitch() { ToggleEngine(1); }
    void FailLeft() { FailEngine(0); }
    void FailRight() { FailEngine(1); }
    void ToggleEngine(int Index);
    void FailEngine(int Index);
    void Service();
    void UpdatePower();

    void ToggleCircuit();
    // Loads the flight chosen in the menu into the computer, the autopilot panel and the radios.
    void Brief();
    // The crew flies the route from here to the far runway.
    void FlyRoute();
    bool Crewed = false, CrewAloft = false;
    int32 CrewPresses = 0;
    bool Hurries() const;       // the autopilot has it high enough to let time run faster
    void ToggleSpeed();
    UPROPERTY()
    TObjectPtr<class UMeshComponent> BodyMesh;
    UPROPERTY()
    TObjectPtr<USceneComponent> ThrustLevers;
    UPROPERTY()
    TObjectPtr<USceneComponent> GearHandle;
    UPROPERTY()
    TObjectPtr<USceneComponent> DownLocks;
    UPROPERTY()
    TArray<TObjectPtr<class UPointLightComponent>> DeckLights;
    UPROPERTY()
    TArray<TObjectPtr<class UPointLightComponent>> DaylightFill;
    UPROPERTY()
    TObjectPtr<class UTexture2D> WhiteTexture;
    UPROPERTY()
    TArray<TObjectPtr<class UCanvasRenderTarget2D>> Displays;
    void BindDisplay(const TArray<TPair<FName,class UMaterialInstanceDynamic*>>& Materials,
                     FName Finish,FName Callback,int32 Size);
    void DrawFlightScales(class UCanvas* Canvas,int32 Side);
    void DrawNavigation(class UCanvas* Canvas,int32 Side);
    void DrawEnginePage(class UCanvas* Canvas,bool Lower);
    void DrawStandbyDial(class UCanvas* Canvas,int32 Dial);
    UFUNCTION()
    void RenderPfdLeft(class UCanvas* Canvas,int32 Width,int32 Height);
    UFUNCTION()
    void RenderPfdRight(class UCanvas* Canvas,int32 Width,int32 Height);
    void RenderPfd(class UCanvas* Canvas,int32 Width,int32 Height,int32 Side);
    void RenderOutboard(class UCanvas* Canvas,int32 Width,int32 Height,int32 Side);
    void RenderInboard(class UCanvas* Canvas,int32 Width,int32 Height,int32 Side);
    UFUNCTION()
    void RenderStbyAdi(class UCanvas* Canvas,int32 Width,int32 Height);
    UFUNCTION()
    void RenderNdLeft(class UCanvas* Canvas,int32 Width,int32 Height);
    UFUNCTION()
    void RenderNdRight(class UCanvas* Canvas,int32 Width,int32 Height);
    UFUNCTION()
    void RenderUpper(class UCanvas* Canvas,int32 Width,int32 Height);
    UFUNCTION()
    void RenderLower(class UCanvas* Canvas,int32 Width,int32 Height);
    UFUNCTION()
    void RenderAirspeed(class UCanvas* Canvas,int32 Width,int32 Height);
    UFUNCTION()
    void RenderAltimeter(class UCanvas* Canvas,int32 Width,int32 Height);
    UFUNCTION()
    void RenderClock(class UCanvas* Canvas,int32 Width,int32 Height);
    double FlightSeconds = 0;
    int32 MapRange[2] = {10,10};
    UPROPERTY()
    TObjectPtr<class UTextRenderComponent> Compass;
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> Fans;
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> Yokes;
    UPROPERTY()
    TObjectPtr<USceneComponent> YokeClip;
    UPROPERTY()
    TArray<TObjectPtr<class UTextRenderComponent>> InstrumentsText;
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
