#pragma once
#include "CoreMinimal.h"

// Player preferences that the engine's own user settings do not cover.
struct FSimSettings
{
    float Master = 1, Engine = 1, Tires = 1, Jet = 1, Road = 1, World = 1;
    bool Headphones = true;   // two ears for stereo; surround speakers place sounds themselves
    float Sensitivity = 1;
    bool InvertY = false;
    float DriverFov = 92, ChaseFov = 78, WalkFov = 90, CockpitFov = 94;
    bool Hud = true, Radar = true, ControlHints = true, Mph = false, Mirrors = true;
    bool CarPanels = false;   // tyre and damage panels beside the speed
    float Gamma = 2.2f;
    float ViewSpeed = 1, ViewTurn = 1, ViewShake = 1, Rumble = 1;   // camera and controller feel, 0 off to 1
    float Light = 0;     // light bounced around: 0 from the sky only, 1 traced (Lumen), 2 traced by the graphics card
    // The card can trace rays, and the game was started with it on.
    static bool CanTraceRays();
    static bool TracesRays();
    float Upscaler = 0;  // 0 Unreal's temporal super resolution, 1 Intel XeSS where its plugin is installed (Tools/GetXeSS.ps1)
    bool FrameGeneration = false;   // XeSS frames in between, taken up by the launcher at the next start
    float HoldRate = 0;  // frames a second that the render scale gives way to, 0 for a fixed scale
    static bool HasXeSS();
    static bool CanGenerateFrames();        // the card and the plugin can
    static bool GeneratesFrames();          // and the game was started for it
    float MotionBlur = .5f;  // outside the cabins, 0 off to 1
    float RaceLaps = 3;
    float Damage = 2;    // crashes: 0 off, 1 bodywork only, 2 full
    float TimeRate = 1;  // how fast the clock runs, 0 stopped to 120
    float Season = 0;    // FSimWeather::ESeason
    float RearWing = 1;  // R34 wing angle step, 0 to 3

    static FSimSettings& Get();
    void Load();
    void Save() const;
    // Pushes the values that live in engine globals and the sound generators.
    void Apply() const;
    // Fits the upscaler and the dynamic resolution to the render scale.
    void ApplyResolution() const;
    // Epic except shadows and anti-aliasing at High, at native resolution. Lower render scales stay a choice in the settings.
    static void UsePerformanceGraphics(class UGameUserSettings& User);
    // Moves settings saved before the performance defaults over to them, once.
    static void UpgradeGraphics();

private:
    template<typename VisitorType> static void Visit(FSimSettings& Settings,VisitorType&& Visitor);
};
