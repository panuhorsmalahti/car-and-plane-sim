#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "SimWeather.h"
#include "SunClock.h"
#include "Lamps.h"
#include "Rainfall.h"
#include "Surroundings.h"
#include "SynthSound.h"
#include "LakeRoad.h"
#include "RaceTrack.h"
#include "MainMenu.h"
#include "SettingsMenu.h"
#include "WorldMap.h"
#include "Lawn.h"
#include "Trodden.h"
#include "Eyesight.h"
#include "Rehearsal.h"
#include "Undergrowth.h"
#include "Woods.h"
#include "Land.h"
#include "SimGameMode.generated.h"

namespace VehicleMesh { struct FPanelMesh; }

UCLASS()
class ASimGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ASimGameMode();
    FLakeRoad Lake;
    FRaceTrack Track;
    FWoods Woods;
    FLand Land;
    // What an aircraft would come down on, pavement included, in cm.
    double GroundTop(FVector2D P) const;
    // Everyone who needs solid ground: the camera, cars, people and aircraft low down.
    void Tread(bool Force=false);
    FSimWeather Weather;
    void MapClouds();
    double CloudsMapped = -10;
    int32 SeasonAsked = -1;   // by the launcher or a test, instead of the setting
    FSunClock Clock;
    // 1 when street lamps and headlamps are lit.
    float LampsLit() const { return LampLevel; }
    // A jet of hot gas this frame: its mouth, the way it blows, how far in cm, 0 to 1. The three that matter most are shown.
    void Warm(const FVector& At,const FVector& Way,float Length,float Strength) { Jets.Add({At,Way,Length,Strength}); }
    const FRainfall& Falling() const { return Rainfall; }
    const FSoundStage& Ears() const { return Soundscape.Stage; }
    int32 LampsShining() const { return Lamplight.Lit(); }
    bool ShowStats = false;
    bool ColdStart = false;
    // Start the 737 set up for departure, seen from the captain's seat.
    bool Depart = false;
    // Where the 737 starts and where its flight computer is told to go; the same place for circuits.
    const struct FRunwayEnd* Origin = nullptr;
    const FRunwayEnd* Goal = nullptr;
    UPROPERTY()
    TObjectPtr<class AHelsinkiTraffic> Traffic;
    UPROPERTY()
    TObjectPtr<class AGhostCar> Ghost;
    virtual void Tick(float Seconds) override;
    virtual void BeginPlay() override;
    UPROPERTY()
    TObjectPtr<UStaticMesh> Cube;
    virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
    virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;

private:
    void CycleWeather() { Weather.Cycle(); }
    void StepClock() { Clock.Step(); }
public:
    // Testing shortcut: put the player on foot beside the 737's forward left door.
    void TeleportToAircraft();
    // Put the driver and the car on the grid at the Ahvenisto circuit.
    void TeleportToTrack();
    // Line up against the computer drivers. The race ends itself when the player leaves.
    void StartRace(class ASkyline& Car);
    UPROPERTY()
    TObjectPtr<class ARace> Race;
    // The career's work in hand, if any.
    UPROPERTY()
    TObjectPtr<class ACareerJob> Job;
    // Esc opens the main menu, which pauses the game and frees the mouse. Inside, it steps back.
    void ToggleMenu();
    void OpenOptions(const TCHAR* Title=nullptr);
    void OpenCareer();
    // Shows the loading screen, then builds a fresh world with these start options.
    void StartGame(const FString& Options);
    // N opens the map over the running game and frees the mouse for it.
    void ToggleMap();
    // F10 stops the game and hands over a free camera.
    void TogglePhoto();
    UPROPERTY()
    TObjectPtr<class APhotoMode> Photo;
    FWorldMap Map;
    FTrodden Trod;               // grass that is pressed down
    FEyesight Sight;             // real light levels and the exposure
    FRehearsal Rehearsal;        // while loading
    FMainMenu Front;
    FSettingsMenu Menu;
private:
    // Takes the mouse from the vehicles while the map is open.
    UPROPERTY()
    TObjectPtr<class UInputComponent> MapInput;
    void MapZoom(double Steps);
    void MapCloser() { MapZoom(1); }
    void MapFarther() { MapZoom(-1); }
    void MapFollow() { Map.Follow = true; }
    void MapGrab() {}
    UPROPERTY()
    TObjectPtr<class UDirectionalLightComponent> Sunlight;
    UPROPERTY()
    TObjectPtr<class UDirectionalLightComponent> Moonlight;
    // What every material can ask about the world: rain, wind, darkness (Tools/Art/material_graph.py).
    UPROPERTY()
    TObjectPtr<class UMaterialParameterCollection> WorldState;
    UPROPERTY()
    TObjectPtr<class USkyLightComponent> Ambient;
    UPROPERTY()
    TObjectPtr<class UExponentialHeightFogComponent> Haze;
    UPROPERTY()
    TObjectPtr<class UVolumetricCloudComponent> Clouds;
    // The photographed sky, its two light maps (clear, overcast) and how far they are blended.
    UPROPERTY()
    TObjectPtr<class UStaticMeshComponent> Backdrop;
    UPROPERTY()
    TObjectPtr<class UMaterialInstanceDynamic> SkyLook;
    UPROPERTY()
    TObjectPtr<class UTextureCube> SkyLight[2];
    UPROPERTY()
    TObjectPtr<class APostProcessVolume> Grade;
    FVector2D CloudDrift = FVector2D(120000,-340000);
    double DriftAt = 0;
    float Aloft = 0;
    FLawn Sward;
    FUndergrowth Wild;
    friend class FTrodden;
    float SkyBlend = 0, SkyTurn = 0;
    int32 LightKind = -1;
    struct FHotJet { FVector At, Way; float Length, Strength; };
    TArray<FHotJet> Jets;
    UPROPERTY()
    TObjectPtr<class UMaterialInstanceDynamic> Shimmer;
    float Baked = 0;             // how hot the asphalt is, 0 to 1
    void ShowHeat(float Sun);
    void BuildDaylight();
    UPROPERTY()
    FLamplight Lamplight;
    UPROPERTY()
    FRainfall Rainfall;
    friend struct FRainfall;
    UPROPERTY()
    FSoundscape Soundscape;
    friend struct FSoundscape;
    friend class AUseTarget;
    UPROPERTY()
    FSurroundings Surroundings;
    friend struct FSurroundings;
    FDelegateHandle BeforeFrame, EachFrame, AfterFrame;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    void BuildLamplight(TFunctionRef<void(FVector,FVector)> Metal);
    void StreetLamp(FVector At,FVector Over,bool City);
    float LampLevel = 0;
    TWeakObjectPtr<class UPointLightComponent> Bounced;     // daylight in the garage
    TWeakObjectPtr<AActor> GarageDoor;
    double DoorShut = 0;
    // Lights a room from fittings in the ceiling: rectangles that shine down, in lumens and kelvin.
    TArray<class ULightComponent*> Ceiling(const FBox& Room,TConstArrayView<FVector> Places,FVector2D Size,float Lumens,float Kelvin);
    struct FFitting { TWeakObjectPtr<class URectLightComponent> Light; TWeakObjectPtr<class UMaterialInstanceDynamic> Tube; float Lumens = 0; int32 Room = 0; bool Sharp = true; };
    TArray<FFitting> Fittings;
    void ShineInside(float Seconds);
    friend struct FEyesight;
    friend class AFilm;
    friend class APhotoMode;
    void UpdateDaylight();
    TWeakObjectPtr<class USkyAtmosphereComponent> Planet;
    TWeakObjectPtr<USceneComponent> Dome;
    UPROPERTY()
    TObjectPtr<class UMaterialInstanceDynamic> Pavement;
    void ToggleStats() { ShowStats = !ShowStats; }
    void SetMouseFree(bool Free);
    void BindMenuKeys();
    void MenuUp() { if (Front.Active()) Front.Move(-1); else if (Menu.Open) Menu.MoveRow(-1); }
    void MenuDown() { if (Front.Active()) Front.Move(1); else if (Menu.Open) Menu.MoveRow(1); }
    // The two starts stand side by side; the main items do not.
    void MenuLeft() { if (Front.Screen==FMainMenu::EScreen::Career) Front.Turn(*this,-1); else if (Front.Screen==FMainMenu::EScreen::NewGame) Front.Move(-1); else if (Menu.Open) Menu.Adjust(-1); }
    void MenuRight() { if (Front.Screen==FMainMenu::EScreen::Career) Front.Turn(*this,1); else if (Front.Screen==FMainMenu::EScreen::NewGame) Front.Move(1); else if (Menu.Open) Menu.Adjust(1); }
    void MenuPrevious() { if (Front.Screen==FMainMenu::EScreen::Career) Front.Turn(*this,-1); else if (Menu.Open) Menu.MovePage(-1); }
    void MenuNext() { if (Front.Screen==FMainMenu::EScreen::Career) Front.Turn(*this,1); else if (Menu.Open) Menu.MovePage(1); }
    void MenuActivate() { if (Front.Active()) Front.Activate(); else if (Menu.Open) Menu.Activate(); else HideResults(); }
    void HideResults();
    bool RaceStart = false;
    void MenuClick();
    void ApplyViewSettings();
    TWeakObjectPtr<APawn> ViewedPawn;
    bool bViewStale = false;
    UPROPERTY()
    TObjectPtr<AActor> RegionActor;
    UPROPERTY()
    TObjectPtr<UStaticMesh> TreeShape;
    void MarkCourse();
    void BuildHelsinki();
    void BuildPirkkala();
    FBox2D FarField = FBox2D(ForceInit);        // of Tampere-Pirkkala
    void DressTerrain(class UProceduralMeshComponent* Terrain);
    void RunwayDetail(AActor* Region,USceneComponent* Root,VehicleMesh::FPanelMesh& Ground);
    UPROPERTY()
    TObjectPtr<UMaterialInterface> Surface;

    UPROPERTY()
    TObjectPtr<AActor> DrivewayStart;
};

UCLASS()
class ASimHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
private:
    double SampleStart = 0, FPS = 0;
    int Frames = 0;
    void DrawWeather(const FSimWeather& Sky,bool Readout);
    FVector2D MenuPointer = FVector2D::ZeroVector;
    int32 DrawnFrames = 0;
};
