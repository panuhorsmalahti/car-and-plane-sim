#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RaceTrack.h"
#include "Race.generated.h"

class ASkyline;
class ASimGameMode;

// A race at Ahvenisto against four computer drivers in identical cars. It owns the rivals and
// removes them, and itself, as soon as the player leaves the circuit or the car.
UCLASS()
class ARace : public AActor
{
    GENERATED_BODY()
public:
    enum class EPhase { Lights, Racing, Over };
    struct FEntrant
    {
        TWeakObjectPtr<ASkyline> Car;
        FString Name;
        FLinearColor Colour = FLinearColor::White;
        double Progress = 0;            // metres since the start line, negative on the grid
        double S = -1;                  // last trusted place round the lap
        bool Lost = false;              // took a shortcut; nothing counts until it is back
        TArray<double> Laps;            // completed lap times
        double LapStart = 0, Finish = 0;
        TArray<float> Marks;            // when each 25 m was reached, for the gaps
        // Computer driver.
        double Skill = 1;
        double Shift = 0;               // cm away from the racing line
        double Idle = 0;
        TArray<float> Pace;             // m/s the bends allow on fresh tyres
        double Grip = 1;                // share of fresh tyre grip the driver feels now
        FRaceTrack::FPlace Place;       // this tick
        int32 Rescues = 0;
        double Best() const { return Laps.IsEmpty() ? 0 : FMath::Min(Laps); }
    };
    ARace();
    // Puts the player on the grid and lines the rivals up ahead.
    bool Begin(ASkyline& Player);
    virtual void Tick(float Seconds) override;
    void End();

    EPhase Phase = EPhase::Lights;
    int32 LapCount = 3;
    TArray<FEntrant> Entrants;          // the player is first
    TArray<int32> Order;                // indices into Entrants, leader first
    int32 Position(int32 Entrant) const { return Order.IndexOfByKey(Entrant)+1; }
    const FEntrant& Winner() const { return Entrants[Order[0]]; }
    bool Holds(const ASkyline* Car) const { return !Entrants.IsEmpty() && Entrants[0].Car.Get()==Car; }
    // Where a lost or stranded car can rejoin without landing on another.
    FTransform Rejoin(const ASkyline* Car) const;
    // Slipstream depth behind the other cars, 0 to 1.
    float Wake(const ASkyline* Car) const;
    // Lets the computer drive the player's car too; for automated checks.
    bool Demonstration = false;
    bool ShowResults = true;

    void DrawPanel(class AHUD& Hud) const;
    void DrawBanners(class AHUD& Hud,class UCanvas& Canvas) const;

private:
    const struct FRaceTrack& Track() const;
    void PlanLine();
    void PlanPace(FEntrant& Driver) const;
    void Follow(FEntrant& Entrant,double Now);
    void Steer(int32 Index,double Seconds);
    void Rank();
    double Around(double Metres) const;  // signed shortest way round the lap
    double Gap(const FEntrant& Behind,const FEntrant& Ahead) const;
    TArray<double> Line;                 // cm right of the centreline, per metre
    double Clock = 0;                    // time under the lights
    double Green = 0;                    // world time of the start
    double Rescue = 0;
    static constexpr double Wide = 135;  // cm kept between a car's centre and the road edge
};
