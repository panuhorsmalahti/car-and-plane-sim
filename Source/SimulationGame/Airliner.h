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
    TObjectPtr<AWalker> Pilot;
    UPROPERTY()
    TObjectPtr<class UTurbofanSound> EngineSound;
    FlightModel* Model = nullptr;
    FlightInput Controls;
    FlightState State;
    double Pending = 0, PitchTarget = 0, BankTarget = 0;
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
    TArray<TObjectPtr<USceneComponent>> Fans;
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> Horizons;
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> CentreNeedles;
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> Yokes;
    UPROPERTY()
    TArray<TObjectPtr<class UTextRenderComponent>> InstrumentsText;
    double NextDisplay = 0;
    int32 LastSpeed = -1, LastFeet = -1;
    void UpdateDeck(double Seconds);
    void BuildJet();
    void RestartJet();
    void ChangeView();
    void Walk();
    void CycleFlaps();
    void ToggleGear();
    FVector Door() const;
};
