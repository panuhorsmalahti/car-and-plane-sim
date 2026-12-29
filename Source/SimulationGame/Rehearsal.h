#pragma once
#include "CoreMinimal.h"
#include "SummerWeather.h"
#include "SunClock.h"

class ASimGameMode;
class ACameraActor;

// Behind the loading screen every effect and view is drawn once, so that the graphics card has its shaders ready
// and nothing stutters the first time it is needed. The clock almost stands still meanwhile.
struct FRehearsal
{
    // Not for films and automated checks, unless they ask with -Rehearse.
    void Begin(ASimGameMode& Game);
    void Advance(ASimGameMode& Game);
    bool Busy() const { return On; }
    float Share() const { return FMath::Clamp((Step+FMath::Min(1.f,Frames/12.f))/(Last+1),0.f,1.f); }

private:
    enum EStep { Settle, Effects, Shower, Night, Views, Folk, Car, Deck, Lens, Back, Last = Back };
    bool On = false;
    int32 Step = 0, Frames = 0, Turned = 0;
    double Began = 0, Start = 0;
    float Interval = 0;
    FVector Place = FVector::ZeroVector;
    FSummerWeather Weather;
    FSunClock Clock;
    TWeakObjectPtr<ACameraActor> Eye;
    TWeakObjectPtr<AActor> Seat;
    void Enter(ASimGameMode& Game);
    void Look(ASimGameMode& Game,const FTransform& From,bool Deep=false);
    void Finish(ASimGameMode& Game);
};
