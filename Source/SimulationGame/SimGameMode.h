#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "SimGameMode.generated.h"

UCLASS()
class ASimGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ASimGameMode();
    UPROPERTY()
    TObjectPtr<UStaticMesh> Cube;
    virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
    virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;

private:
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
};
