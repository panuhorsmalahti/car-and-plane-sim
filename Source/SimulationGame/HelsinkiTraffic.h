#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GearRig.h"
#include "AirframeRig.h"
#include "TyreTrace.h"
#include "HelsinkiTraffic.generated.h"

class UBoxComponent;

// Components belong to this actor for the entire session, independent of player possession.
UCLASS()
class AHelsinkiTraffic : public AActor
{
    GENERATED_BODY()
public:
    AHelsinkiTraffic();
    void Configure(const TArray<FVector>& Road, UMaterialInterface* Surface);
    virtual void Tick(float Seconds) override;
    FString ArrivalStatus() const;
    uint64 UpdateCount() const { return RoadUpdates; }
    int32 CarCount() const { return Cars.Num(); }
    FVector CarPosition(int32 Index) const;
    TArray<FTransform> FlightPlaces() const;
    // How deep a car at this place and heading sits in the slipstream of traffic, 0 to 1.
    float Wake(const FVector& Where,const FVector& Heading) const;

private:
    friend class FTrafficSequence;
    friend class AFilm;
    struct FFlight
    {
        USceneComponent* Root = nullptr;
        FGearRig Gear;
        double GearDown = 1, Flaps = .75;
        FAirframeRig Surfaces;
        TArray<TWeakObjectPtr<UMeshComponent>> Fans;
        class UAirframeSound* Airframe = nullptr;
        double Distance = 0, Height = 0, Bank = 0;
        bool Abort = false;
        UTyreTrace::FLandingGear Bogies;
        class UTurbofanSound* Engines = nullptr;
        double Power = .3, Clock = 0;
        class UGlowCards* Glow = nullptr;
        class USpotLightComponent* Beam = nullptr;
    };
    TArray<FFlight> Flights;
    UPROPERTY()
    TArray<TObjectPtr<class USoundWaveProcedural>> JetSounds;
    UPROPERTY()
    TObjectPtr<UTyreTrace> Trace;
    void BuildFlights();
    void Fly(double Dt,const struct FSummerWeather& Weather,const TArray<FVector>& Players);

    struct FPedestrian
    {
        UBoxComponent* Body = nullptr;
        FVector A, B;
        double Distance = 0, Speed = 0;
        double Pause = 0;               // seconds left of turning round
        bool Crossing = false;
        class UPersonRig* Figure = nullptr;
    };
    TArray<FPedestrian> People;
    void BuildPeople(UMaterialInterface* Surface);
    void Walk(double Dt,float Rain,TArray<FVector>& Obstacles);

    struct FCar
    {
        UBoxComponent* Body = nullptr;
        USceneComponent* Wheels[4] = {};
        double Distance = 0, Speed = 0, Cruise = 0, Accumulated = 0, Turn = 0;
        float Spray[2] = {};
        double Slowing = 0;             // seconds the brake lamps stay on
        double Nose = 0;                // how far ahead the lamps are
        TArray<UMaterialInstanceDynamic*> Bulbs, Tails;
        UGlowCards* Glow = nullptr;
        float ShownLit = -1, ShownBrake = -1;
    };
    uint64 RoadUpdates = 0;
    FVector Viewer = FVector::ZeroVector;
    TArray<FCar> Cars;
    TArray<FVector> Lane;
    TArray<double> Arc;
    double Airport = 0;
    double Wrap(double D) const;
    FVector Point(double D) const;
    void AdvanceCars(double Dt, double Wetness, const TArray<FVector>& Obstacles);
    void Place(FCar& Car);
    void LightCars(float Lit);
    // The nearest few cars are heard. A voice falls silent before it moves on to another car.
    struct FVoice { class UPasserSound* Sound = nullptr; class UAudioComponent* Player = nullptr; int32 Car = -1; double Last = 0; float Rest = 0; };
    TArray<FVoice> Voices;
    void HearCars(float Dt,float Wetness);
    // Real headlamp light for the nearest few.
    UPROPERTY()
    TArray<TObjectPtr<USpotLightComponent>> CarBeams;
};
