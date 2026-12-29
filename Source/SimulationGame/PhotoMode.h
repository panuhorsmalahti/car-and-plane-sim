#pragma once
#include "CoreMinimal.h"
#include "Camera/CameraActor.h"
#include "PhotoMode.generated.h"

class ASimGameMode;

// A free camera in the paused game, with the controls of a real one. F10 or the main menu opens it.
UCLASS()
class APhotoMode : public ACameraActor
{
    GENERATED_BODY()
public:
    APhotoMode(const FObjectInitializer& Init);
    enum EDial { Focal, Aperture, Focus, Exposure, Tilt, Vignette, Grain, Glow, Guides, Dials };

    static bool Begin(ASimGameMode& Game);
    void End();
    virtual void Tick(float Seconds) override;
    void Draw(class AHUD& Hud,class UCanvas& Canvas);
    // One step of a dial, or a part of one while a key is held.
    void Turn(EDial Dial,float Steps);
    void Shoot();
    void Point(FVector At) { Aim = (At-GetActorLocation()).Rotation(); }

    float Values[Dials];
    int32 Row = 0;
    bool AutoFocus = true, Hidden = false;
    float Distance = 500;                       // cm, what is sharp
    FString Saved;                              // the last photo
    static constexpr float Sensor = 36;         // mm, full frame
    static float Angle(float Millimetres) { return FMath::RadiansToDegrees(2*FMath::Atan(Sensor/2/Millimetres)); }
    static constexpr double Reach = 8000;       // cm, how far it may go from where it was opened

private:
    void Apply();
    void Measure();
    FString Text(EDial Dial) const;
    UPROPERTY()
    TObjectPtr<ASimGameMode> Game;
    UPROPERTY()
    TObjectPtr<class APlayerController> PC;
    UPROPERTY()
    TObjectPtr<class USceneCaptureComponent2D> Finder;
    UPROPERTY()
    TObjectPtr<class UTextureRenderTarget2D> Depth;
    FVector Home = FVector::ZeroVector, Pace = FVector::ZeroVector;
    FRotator Aim = FRotator::ZeroRotator;
    int32 Shutter = 0;                          // frames until the picture is taken and the panel is back
    double Flash = -10, Measured = -10, Held = 0;
    int32 Blur = 0;                             // the quality of depth of field before
};
