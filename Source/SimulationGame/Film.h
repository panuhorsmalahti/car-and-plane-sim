#pragma once
#include "CoreMinimal.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraModifier.h"
#include "Scalability.h"
#include "TyreTrace.h"
#include "Film.generated.h"

class ASkyline;
class AAirliner;
class ASimGameMode;

// Shows one part of the picture only, with the same perspective, for pictures too large for the graphics card.
UCLASS()
class UFilmTile : public UCameraModifier
{
    GENERATED_BODY()
public:
    virtual bool ModifyCamera(float Seconds,struct FMinimalViewInfo& View) override;
    FVector2D Centre = FVector2D::ZeroVector;   // of the part, from -1 to 1 across the whole picture
    double Part = 1;                            // of the width
};

// Records demo footage: start the map with ?Film=city, race, crash, fly, weather or studio.
// The game clock advances a fixed step for every drawn frame, however long the frame takes, so the
// pictures can be as slow and as good as wanted. The frames and the sound of the game's own
// generators go to Saved/Film/<scene>/<shot>, for Tools/Film/cut.py to put together.
// -FilmShots=a,b records only those shots (with -FilmAlone when a race has to be started for them), -FilmStills keeps one frame in thirty without sound.
UCLASS()
class AFilm : public ACameraActor
{
    GENERATED_BODY()
public:
    AFilm(const FObjectInitializer& Init);
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float Seconds) override;

private:
    struct FShot
    {
        FString Name;
        double Length = 5;                      // seconds of film
        TFunction<void()> Begin;                // sets the scene, then waits for Ready
        TFunction<bool()> Ready;
        TFunction<void(double)> Frame;          // every frame, with the film time; negative while settling
        double Settle = 1.2;                    // drawn but not recorded, for the picture to settle after a cut
        double Slow = 1;                        // game seconds per film second
        bool Hud = false;
    };
    TArray<FShot> Shots;
    int32 Current = -1;
    double Clock = 0, Waited = 0;
    bool Waiting = false, Stills = false, Fixed = false;
    int32 Recorded = 0;
    Scalability::FQualityLevels Levels;
    FString Folder;
    TArray<float> Mixed;
    TSharedPtr<TAtomic<int32>> Pending;

    FShot& Add(const TCHAR* Name,double Length,TFunction<void(double)> Frame);
    void NextShot();
    void FinishShot();
    void Picture(int32 Width,int32 Height,const TArray<FColor>& Colours);
    void Sound(bool Keep);
    void Draw(bool World);

    // Camera
    void Look(FVector From,FVector To,double Fov=50);
    void Cut(AActor* Subject);                  // the game's own camera on this pawn
    void Adapt(float Stops);                    // eyes used to the shade of a cabin
    void Mine();                                // this camera
    double Floor(FVector Where) const;
    FVector Side(const AActor& Of,FVector Offset) const;    // level with the horizon, turned with the actor

    // A driver for the open road: follows Road at the speed Pace.
    void Drive(double Seconds);
    void SetOff(int32 From,double Speed);
    TArray<FVector> Road;
    int32 Along = 0;
    double Pace = 14;
    bool Driving = false;

    void Studio();
    void City();
    void Weather();
    void Race();
    void Crash();
    void Fly();
    void Inspect();
    void InspectJet();
    void InspectWorld();
    void Pirkkala();                               // the airport at Tampere
    void InspectCar();                             // stills for checking models and effects, not in the film
    void People();                                 // those on foot, close up
    void Portrait();                               // the car in parts, for Tools/Film/portrait.py to join
    void Key(FKey Button);
    ASkyline* Car = nullptr;
    AAirliner* Jet = nullptr;
    ASimGameMode* Game = nullptr;
    class APlayerController* PC = nullptr;
    FVector Held = FVector::ZeroVector, Smooth = FVector::ZeroVector;
    UTyreTrace::FLandingGear FurrowTest;
};
