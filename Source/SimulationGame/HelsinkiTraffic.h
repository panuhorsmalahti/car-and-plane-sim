#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GearRig.h"
#include "AirframeRig.h"
#include "TyreTrace.h"
#include "Tower.h"
#include "HelsinkiTraffic.generated.h"

class UBoxComponent;

// Components belong to this actor for the entire session, independent of player possession.
UCLASS()
class AHelsinkiTraffic : public AActor
{
    GENERATED_BODY()
public:
    AHelsinkiTraffic();
    void Configure(const TArray<FVector>& Road, UMaterialInterface* Surface,const struct FLand* Land=nullptr);
    virtual void Tick(float Seconds) override;
    FString ArrivalStatus() const;
    // Holds the marks of everybody but the player's own vehicles.
    UTyreTrace* Tracks() const { return Trace; }
    uint64 UpdateCount() const { return RoadUpdates; }
    int32 CarCount() const { return Cars.Num(); }
    FVector CarPosition(int32 Index) const;
    TArray<FTransform> FlightPlaces() const;
    UPROPERTY()
    FTower Tower;
    // Aircraft that land before one at this place.
    int32 Arrivals(const FVector& P) const;
    // The runway is empty and stays so: nobody lands within this many metres, or before one that far out itself.
    bool Free(const AActor* But,double Away,double Theirs=0) const;
    bool Conflict(const class AAirliner& Jet,FString& Text) const;
    // How deep a car at this place and heading sits in the slipstream of traffic, 0 to 1.
    float Wake(const FVector& Where,const FVector& Heading) const;

private:
    friend class FTrafficSequence;
    friend class FTowerTest;
    friend class FRoadTest;
    friend class AFilm;
    struct FFlight
    {
        USceneComponent* Root = nullptr;
        FGearRig Gear;
        double GearDown = 1, Flaps = .75;
        FAirframeRig Surfaces;
        TArray<TWeakObjectPtr<UMeshComponent>> Fans;
        class UAirframeSound* Airframe = nullptr;
        // Away covers the time at another airport. Out goes from the taxiway into the climb.
        enum EPhase : uint8 { Away, Inbound, AtGate, Push, Out } Phase = Away;
        int32 Gate = 0, Number = 0;
        TArray<FVector2D> Way;          // metres from the runway's south end
        TArray<double> Arc;
        double Touch = 0;               // where along the way it lands
        double Speed = 0, Pitch = 0, Blink = 0;
        bool Cleared = false, Called = false, Missed = false, Evading = false;
        FVector2D At(double D) const;
        double To(FVector2D P) const;
        double Distance = 0, Height = 0, Bank = 0;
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
    void Approach(FFlight& F,double Left);
    void Depart(FFlight& F);
    const FFlight* Asking = nullptr;
    TArray<FVector> Strip;
    double Trailing = 1e9;              // closest two arrivals have come
    int32 GoneAround = 0, Avoided = 0;
    void Fly(double Dt,const struct FSimWeather& Weather,const TArray<FVector>& Players);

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
        FVector Rut[2] = {FVector::ZeroVector,FVector::ZeroVector};     // where each side last marked the snow
        double Side = 0, Aim = 0;       // to the left of its own lane, and where it is going
        double Turned = 0;              // its nose from its course, degrees
        double Itch = 0;                // seconds behind somebody slower; below 0 right after passing
        double Blocked = 0;             // seconds behind something parked
        float Blink = 0, ShownBlink = 0;    // indicator, -1 left, 1 right
        // On the real roads: the way it is on and the next one, and the distance along it.
        int32 Way = -1, Next = -1;
        bool Back = false, NextBack = false;
        double S = 0, Bend = 0, Wait = 0;
        FVector Curve[3];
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
    FVector Left(double D) const;
    const FLand* Land = nullptr;
    bool Afoot = false;
    void AdvanceCars(double Dt, double Wetness, const TArray<FVector>& Obstacles);
    void Place(FCar& Car);
    void LightCars(float Lit);
    // Is there room to pass, on the other side of the road, for this many metres and seconds?
    bool Clear(const FCar& Car,double Reach,double Time,const TArray<FVector>& Obstacles) const;
    static constexpr int32 Loop = 36, Roaming = 44;
    int32 Passes = 0, Turns = 0;
    TMap<FIntPoint,TArray<int32>> Junctions;    // twice the road's number, plus one for its far end
    struct FRoute { TArray<double> Arc; };
    TMap<int32,FRoute> Routes;
    const FRoute& Route(int32 Way);
    double Along(int32 Way) { return Route(Way).Arc.Last(); }
    FVector On(int32 Way,bool Back,double S,FVector* Course=nullptr);
    double Offset(int32 Way) const;
    double Limit(int32 Way) const;
    bool Choose(FCar& Car);
    void Bend(FCar& Car);
    bool Settle(FCar& Car,bool Anywhere);
    void Roam(double Dt,double Wetness,const TArray<FVector>& Obstacles);
    FVector RoamSeen = FVector(1e12);
    FRandomStream Luck{4711};
    int32 Abroad() const;
    // The nearest few cars are heard. A voice falls silent before it moves on to another car.
    struct FVoice { class UPasserSound* Sound = nullptr; class UAudioComponent* Player = nullptr; int32 Car = -1; double Last = 0; float Rest = 0; };
    TArray<FVoice> Voices;
    void HearCars(float Dt,float Wetness);
    // Real headlamp light for the nearest few.
    UPROPERTY()
    TArray<TObjectPtr<USpotLightComponent>> CarBeams;
};
