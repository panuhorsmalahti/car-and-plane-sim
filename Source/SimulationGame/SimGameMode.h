#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "SummerWeather.h"
#include "SimGameMode.generated.h"

UCLASS()
class ASimGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ASimGameMode();
    FSummerWeather Weather;
    bool ColdStart = false;
    UPROPERTY()
    TObjectPtr<class AHelsinkiTraffic> Traffic;
    virtual void Tick(float Seconds) override;
    virtual void BeginPlay() override;
    UPROPERTY()
    TObjectPtr<UStaticMesh> Cube;
    virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
    virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;

private:
    void CycleWeather() { Weather.Cycle(); }
    UPROPERTY()
    TObjectPtr<class UDirectionalLightComponent> Sunlight;
    UPROPERTY()
    TObjectPtr<class USkyLightComponent> Ambient;
    UPROPERTY()
    TObjectPtr<class UExponentialHeightFogComponent> Haze;
    UPROPERTY()
    TObjectPtr<class UVolumetricCloudComponent> Clouds;
    UPROPERTY()
    TObjectPtr<class UMaterialInstanceDynamic> Pavement;
    void MarkCourse();
    void BuildHelsinki();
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
    void DrawWeather(const FSummerWeather& Sky);
};
