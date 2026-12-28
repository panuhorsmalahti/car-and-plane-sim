#pragma once
#include "CoreMinimal.h"
#include "Surroundings.generated.h"

class ASimGameMode;

// What car paint, glass and wet roads mirror beyond the edge of the screen: views of the world caught from a few places
// around the player, left behind along the way. The engine draws one side of one view per frame and fades it in
// (r.ReflectionCapture.Runtime in DefaultEngine.ini). Vehicles and people are left out, or a car would mirror itself.
USTRUCT()
struct FSurroundings
{
    GENERATED_BODY()
    void Update(ASimGameMode& Game,float Dt);
    void Draw(UWorld* World);
    int32 Views() const { return Places.Num(); }

private:
    static void Prepare(ASimGameMode& Game);
    static class AActor* Catch(ASimGameMode& Game,FVector At,float Reach);
    UPROPERTY()
    TArray<TObjectPtr<AActor>> Places;    // oldest first; the engine looks from where the actor is
    FVector LastAt = FVector::ZeroVector;
    double Since = 1000;
    TArray<FVector4f> Seen;    // the light each place was caught in: hour, lamps, cloud and wet
    double Retaken = 0;
};
