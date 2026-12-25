#pragma once
#include "CoreMinimal.h"

// Player preferences that the engine's own user settings do not cover.
struct FSimSettings
{
    float Master = 1, Engine = 1, Tires = 1, Jet = 1;
    float Sensitivity = 1;
    bool InvertY = false;
    float DriverFov = 92, ChaseFov = 78, WalkFov = 90, CockpitFov = 94;
    bool Hud = true, ControlHints = true, Mph = false, Mirrors = true;
    float Gamma = 2.2f;

    static FSimSettings& Get();
    void Load();
    void Save() const;
    // Pushes the values that live in engine globals and the sound generators.
    void Apply() const;
    // High rather than Epic lighting, upscaled from a lower resolution: far faster, much the same look.
    static void UsePerformanceGraphics(class UGameUserSettings& User);
    // Moves settings saved before the performance defaults over to them, once.
    static void UpgradeGraphics();

private:
    template<typename VisitorType> static void Visit(FSimSettings& Settings,VisitorType&& Visitor);
};
