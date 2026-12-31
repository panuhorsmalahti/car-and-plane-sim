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
    enum class EPhase { Qualifying, Lights, Racing, Over };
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
        double Error = 0;               // chance of a mistake in a lap
        double Rash = 0;                // seconds left of braking too late
        // Qualifying.
        bool Timed = false, Dirty = false, Done = false;
        double Quick = 0;               // best clean lap
        // Pit stops.
        int32 Stops = 0, StopLap = 0;
        bool Pitting = false;           // on the way in, or in the lane
        bool InLane = false;
        bool Speeding = false;
        double Service = 0, Penalty = 0;
        double Shift = 0;               // cm away from the racing line
        double Idle = 0;
        TArray<float> Pace;             // m/s the bends allow on fresh tyres
        double Grip = 1;                // share of fresh tyre grip the driver feels now
        FRaceTrack::FPlace Place;       // this tick
        int32 Rescues = 0;
        double Best() const { return Laps.IsEmpty() ? 0 : FMath::Min(Laps); }
    };
    ARace();
    struct FRules { int32 Laps = 3, Level = 1, Qualifying = 0; float Use = 1; bool Stop = false; };
    static FRules Chosen();             // in the settings
    // Puts the player on the grid and lines the rivals up ahead.
    bool Begin(ASkyline& Player,const FRules& Rules);
    virtual void Tick(float Seconds) override;
    void End();

    EPhase Phase = EPhase::Lights;
    int32 LapCount = 3, QualifyingLaps = 0, Level = 1;
    bool MustStop = false;
    float Use = 1;
    static constexpr double PitLimit = 60/3.6, SpeedingCost = 5, MissedCost = 30;     // m/s and seconds
    // What the player asks for at the next stop: Tire::ECompound, or -1 to keep the tyres.
    int32 AskTyres = 0;
    float AskFuel = 0;
    bool AskRepair = true;
    // How long a stop takes.
    double ServiceTime(const FEntrant& Entrant,bool Tyres,float Fuel,bool Mend) const;
    void SkipQualifying();
    double Box(int32 Entrant) const;    // metres along the pit lane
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
    void PlanPace(FEntrant& Driver) const;
    void FormGrid();
    void Qualify();
    void MarkBoxes();
    void PlayerPit(double Seconds);
    void SteerPit(int32 Index,double Seconds);
    bool WantsStop(const FEntrant& Me) const;
    int32 RivalTyres() const;
    void Work(int32 Index);             // the job done when the time is up
    void DrawPit(class AHUD& Hud,class UCanvas& Canvas) const;
    int32 AskRow = 0;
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
