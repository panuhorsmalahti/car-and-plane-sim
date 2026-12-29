#pragma once
#include "CoreMinimal.h"
#include "SynthSound.h"
#include "Tower.generated.h"

class AAirliner;
class AHelsinkiTraffic;

// Speech as it comes out of an aircraft radio: narrow, clipped and noisy.
UCLASS()
class URadioVoice : public USynthSound
{
    GENERATED_BODY()
public:
    // Speaks through the voices installed in Windows, on a thread of its own. Quiet if there is no English one.
    void Speak(const FString& Text,int32 Speaker);
    void Hush();
    bool Speaking() const { return Busy.Load()>0; }
    // Samples still to be heard.
    int32 Waiting() { FScopeLock Hold(&Lock); return Line.Num()-At; }
    TAtomic<float> Gain{0.f};
protected:
    virtual void Fill(float* Out,int32 Count) override;
private:
    FCriticalSection Lock;
    TArray<float> Line;
    int32 At = 0;
    TAtomic<int32> Busy{0};
    float Low = 0, High = 0, Last = 0;
    uint32 Dice = 1;
};

// Air traffic control: who may use the runway, and what is said about it.
USTRUCT()
struct FTower
{
    GENERATED_BODY()
    enum { Tower = 118600, Ground = 121700 };
    enum class EStage : uint8 { Silent, Taxi, Wait, TakeOff, Flying, Inbound, Landing, Vacate };
    struct FCall { int32 Frequency = 0; FString Text; int32 Speaker = 0; double From = 0, Until = 0; };

    void Update(AHelsinkiTraffic& Traffic,double Dt);
    // The player presses the transmit switch: asks for whatever comes next.
    void Request(const AAirliner& Jet,AHelsinkiTraffic& Traffic);
    // One transmission waits for the other to end.
    void Say(int32 Frequency,const FString& Text,int32 Speaker);
    FString Heard(int32 Frequency) const;
    // Whether the runway is promised to the player.
    bool Promised() const { return Stage==EStage::TakeOff || Stage==EStage::Landing; }
    EStage Stage = EStage::Silent;
    int32 Incursions = 0;
    double Clock = 0;
    const TArray<FCall>& Calls() const { return Log; }
    static FString Winds(const UWorld* World);
private:
    TArray<FCall> Log;
    double Free = 0, Warned = -1000, Alerted = -1000, Idle = 0;
    bool Trespass = false;
    int32 Spoken = 0;
    UPROPERTY()
    TObjectPtr<URadioVoice> Voice;
};
