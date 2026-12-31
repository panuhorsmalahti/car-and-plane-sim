#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CareerJob.generated.h"

struct FJob;
class ASkyline;
class AAirliner;

// Watches one job of the career while it is driven or flown, pays for it, and brings the wear back to the career.
UCLASS()
class ACareerJob : public AActor
{
    GENERATED_BODY()
public:
    enum class EPhase { Ready, Under, Done, Failed };
    ACareerJob();
    bool Begin(const FJob& What);
    virtual void Tick(float Seconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    // Back on the road by a truck, for a fee.
    void Tow();
    // Marshals or a truck helped: it goes on the bill.
    void Charge(int32 Euros) { Fees += Euros; }
    void DrawPanel(class AHUD& Hud,class UCanvas& Canvas) const;
    void DrawResult(class AHUD& Hud,class UCanvas& Canvas) const;
    void Keep();                        // hands the wear so far to the career
    // The workshop takes the car between jobs, or when it stands still on a drive without a task.
    bool ShopOpen() const;
    void Collect();                     // gets the car back from it
    bool Over() const { return Phase==EPhase::Done || Phase==EPhase::Failed; }
    // Where to go, for the map.
    TOptional<FVector> Target() const;

    const FJob* Job = nullptr;
    EPhase Phase = EPhase::Ready;
    double Clock = 0;                   // since it began in earnest
    int32 Pay = 0, Fees = 0;            // what came of it
    FString Result;                     // in a few words
    // The landing, as it was.
    double Sink = 0, Aside = 0, Past = 0;

private:
    ASkyline* Car() const;
    AAirliner* Jet() const;
    void Drive(ASkyline& Car,double Seconds);
    void Fly(AAirliner& Jet,double Seconds);
    void Finish(bool Won,const FString& Why,int32 Earned,double Value=0);
    FString Say;                        // what to do now
    bool Aloft = false, Down = false, Helped = false, Failing = false, Counted = false, Known = false;
    double From = 0, Quickest = 0, Still = 0, Age = 0, Height = 0, LandedAt = 0, Fastest = 0, Saved = 0;
    int32 Laps = 0;
    FVector Mark = FVector::ZeroVector, Last = FVector::ZeroVector;
    TArray<FTransform> Trail;           // good places on the road, newest last
    double Dropped = 0;
    TWeakObjectPtr<ASkyline> Driven;
    TWeakObjectPtr<AAirliner> Flown;
};
