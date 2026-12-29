#pragma once

#include "CoreMinimal.h"

class ASimGameMode;
class APostProcessVolume;
class ULightComponent;
class URectLightComponent;

// How bright it really is, and what the eye makes of it.
// The scene is lit in units of its own, in which a clear afternoon and a moonlit night both fit a screen. Unit says how many
// of them one real lux is at this hour; it runs from about one ten-thousandth at noon to one at night. Lamps are given in
// real candelas and lumens and shine with Lamp times that: the root of Unit, so half of the real gap in stops is kept, and
// headlamps vanish in sunlight without garages turning black.
struct FEyesight
{
    static constexpr float Base = -.25f;                // exposure in the open, in stops
    // What falls on open ground under a sky with the sun so many degrees up, in lux.
    static float OpenGround(float Height,float Cover);
    static float Exposure(float Lux) { return FMath::Log2(FMath::Max(Lux,1e-4f)/2.5f); }    // EV at ISO 100, incident light

    float Unit = 1e-4f, Lamp = .01f;
    float Lux = 0;               // on what is looked at, for real
    float Stops = 0, Want = 0;   // how far the eye has opened, and where it is heading
    float Extra = 0;             // for pictures
    float Indoors = 0;           // 1 once used to the light of a lit room

    struct FRoom
    {
        FBox Box = FBox(ForceInit);
        TArray<TWeakObjectPtr<URectLightComponent>> Lights;
        TWeakObjectPtr<URectLightComponent> Whole;      // stands for all of them while nobody is near
        float Near = 1;         // 1 when the lamps shine one by one
        TWeakObjectPtr<URectLightComponent> Floor;      // what the floor and walls send back up
        float Lumens = 0;
        bool On() const;
        float Lux() const;      // on the floor
    };
    TArray<FRoom> Rooms;

    // Light on open ground now, in the units of the scene.
    void Outside(float Height,float Cover,float Sun,float Sky);
    void Meter(ASimGameMode& Game);
    void Advance(float Seconds,APostProcessVolume& Lens);
    const FRoom* Room(FVector At) const { return Rooms.FindByPredicate([&](const FRoom& R) { return R.Box.IsInside(At); }); }

private:
    float SunOn = 0, SkyOn = 0, Night = 0, Hour = 0;
    bool InLit = false;
    FVector Was = FVector(1e9);
    bool Jump = true;
    float At(ASimGameMode& Game,FVector Point,const class AActor* Own,float& Real) const;
};
