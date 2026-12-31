#include "SimSettings.h"
#include "RenderUtils.h"
#include "RHI.h"
#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "SkylineSound.h"
#include "SynthSound.h"
#include "TireScreechSound.h"
#include "TurbofanSound.h"

namespace
{
    const TCHAR* SettingsSection = TEXT("SimulationGame.Settings");

    // Switches of plugins that may not be there.
    bool Reads(const TCHAR* Name)
    {
        const auto* Switch = IConsoleManager::Get().FindConsoleVariable(Name);
        return Switch && Switch->GetBool();
    }
    void Turn(const TCHAR* Name,float Value)
    {
        if (auto* Switch = IConsoleManager::Get().FindConsoleVariable(Name)) Switch->Set(Value,ECVF_SetByGameSetting);
    }
}

FSimSettings& FSimSettings::Get()
{
    static FSimSettings Settings;
    return Settings;
}

template<typename VisitorType> void FSimSettings::Visit(FSimSettings& S,VisitorType&& V)
{
    V(TEXT("Master"),S.Master); V(TEXT("Engine"),S.Engine); V(TEXT("Tires"),S.Tires); V(TEXT("Jet"),S.Jet); V(TEXT("Road"),S.Road); V(TEXT("World"),S.World);
    V(TEXT("Sensitivity"),S.Sensitivity); V(TEXT("InvertY"),S.InvertY);
    V(TEXT("DriverFov"),S.DriverFov); V(TEXT("ChaseFov"),S.ChaseFov);
    V(TEXT("WalkFov"),S.WalkFov); V(TEXT("CockpitFov"),S.CockpitFov);
    V(TEXT("Headphones"),S.Headphones);
    V(TEXT("Hud"),S.Hud); V(TEXT("Radar"),S.Radar); V(TEXT("ControlHints"),S.ControlHints); V(TEXT("Mph"),S.Mph);
    V(TEXT("Mirrors"),S.Mirrors); V(TEXT("Gamma"),S.Gamma); V(TEXT("MotionBlur"),S.MotionBlur); V(TEXT("Light"),S.Light);
    V(TEXT("Upscaler"),S.Upscaler); V(TEXT("FrameGeneration"),S.FrameGeneration); V(TEXT("HoldRate"),S.HoldRate);
    V(TEXT("ViewSpeed"),S.ViewSpeed); V(TEXT("ViewTurn"),S.ViewTurn); V(TEXT("ViewShake"),S.ViewShake); V(TEXT("Rumble"),S.Rumble);
    V(TEXT("RearWing"),S.RearWing); V(TEXT("Season"),S.Season); V(TEXT("TimeRate"),S.TimeRate); V(TEXT("RaceLaps"),S.RaceLaps);
    V(TEXT("Qualifying"),S.Qualifying); V(TEXT("Rivals"),S.Rivals); V(TEXT("PitStop"),S.PitStop); V(TEXT("RaceUse"),S.RaceUse); V(TEXT("Ghost"),S.Ghost);
    V(TEXT("Tyres"),S.Tyres); V(TEXT("PressureF"),S.PressureF); V(TEXT("PressureR"),S.PressureR); V(TEXT("SpringF"),S.SpringF); V(TEXT("SpringR"),S.SpringR);
    V(TEXT("DamperF"),S.DamperF); V(TEXT("DamperR"),S.DamperR); V(TEXT("BarF"),S.BarF); V(TEXT("BarR"),S.BarR); V(TEXT("BrakeF"),S.BrakeF);
    V(TEXT("FlyFrom"),S.FlyFrom); V(TEXT("FlyTo"),S.FlyTo); V(TEXT("FlyCold"),S.FlyCold);
    V(TEXT("WheelTurn"),S.WheelTurn); V(TEXT("Force"),S.Force); V(TEXT("RoadForce"),S.RoadForce); V(TEXT("WheelDamping"),S.WheelDamping);
    V(TEXT("LeastForce"),S.LeastForce); V(TEXT("BrakeCurve"),S.BrakeCurve); V(TEXT("YokeForce"),S.YokeForce); V(TEXT("ForceFlip"),S.ForceFlip); V(TEXT("AutoTrim"),S.AutoTrim);
    V(TEXT("Damage"),S.Damage); V(TEXT("CarPanels"),S.CarPanels);
}

void FSimSettings::Load()
{
    struct
    {
        void operator()(const TCHAR* Key,float& Value) const { GConfig->GetFloat(SettingsSection,Key,Value,GGameUserSettingsIni); }
        void operator()(const TCHAR* Key,bool& Value) const { GConfig->GetBool(SettingsSection,Key,Value,GGameUserSettingsIni); }
    } Read;
    Visit(*this,Read);
}

void FSimSettings::ResetCar()
{
    const FSimSettings New;
    for (float FSimSettings::* Member : {&FSimSettings::Tyres,&FSimSettings::PressureF,&FSimSettings::PressureR,&FSimSettings::SpringF,&FSimSettings::SpringR,
        &FSimSettings::DamperF,&FSimSettings::DamperR,&FSimSettings::BarF,&FSimSettings::BarR,&FSimSettings::BrakeF,&FSimSettings::RearWing})
        this->*Member = New.*Member;
}

void FSimSettings::Save() const
{
    // Automated runs must not rewrite the player's preferences.
    if (GIsAutomationTesting) return;
    struct
    {
        void operator()(const TCHAR* Key,float Value) const { GConfig->SetFloat(SettingsSection,Key,Value,GGameUserSettingsIni); }
        void operator()(const TCHAR* Key,bool Value) const { GConfig->SetBool(SettingsSection,Key,Value,GGameUserSettingsIni); }
    } Write;
    FSimSettings Copy = *this;
    Visit(Copy,Write);
    GConfig->Flush(false,GGameUserSettingsIni);
}

bool FSimSettings::CanTraceRays() { return GRHISupportsRayTracing; }
bool FSimSettings::TracesRays() { return IsRayTracingEnabled(); }

void FSimSettings::Apply() const
{
    USkylineSound::Volume.Store(Master*Engine);
    UCrashSound::Volume.Store(Master);
    UTireScreechSound::Volume.Store(Master*Tires);
    UTurbofanSound::Volume.Store(Master*Jet);
    UCockpitSound::Volume.Store(Master);
    URideSound::Volume.Store(Master*Road);
    UPasserSound::Volume.Store(Master*World);
    UOutdoorSound::Volume.Store(Master*World);
    if (GEngine) GEngine->DisplayGamma = Gamma;
    ApplyResolution();
}

bool FSimSettings::HasXeSS() { return Reads(TEXT("r.XeSS.Supported")); }
bool FSimSettings::CanGenerateFrames() { return Reads(TEXT("r.XeFG.Supported")); }
bool FSimSettings::GeneratesFrames() { return CanGenerateFrames() && Reads(TEXT("r.XeFG.OverrideSwapChain")); }

void FSimSettings::ApplyResolution() const
{
    auto* User = GEngine && FApp::CanEverRender() ? GEngine->GetGameUserSettings() : nullptr;
    if (!User) return;
    float Current,Scale,Low,High;
    User->GetResolutionScaleInformationEx(Current,Scale,Low,High);
    if (Scale<=0) Scale = 100;
    const bool Holds = HoldRate>0;
    if (Holds)
    {
        Turn(TEXT("r.DynamicRes.FrameTimeBudget"),1000/HoldRate);
        Turn(TEXT("r.DynamicRes.MinScreenPercentage"),50);
        Turn(TEXT("r.DynamicRes.MaxScreenPercentage"),Scale);
    }
    User->SetDynamicResolutionEnabled(Holds);
    GEngine->SetDynamicResolutionUserSetting(Holds);
    if (HasXeSS())
    {
        // Its quality levels are trained for 1.3, 1.5, 1.7 and 2 times the size, and one for none.
        const float Middle = Holds ? (Scale+50)/2 : Scale;
        Turn(TEXT("r.XeSS.Quality"),Middle>=95 ? 6 : Middle>=72 ? 5 : Middle>=63 ? 4 : Middle>=55 ? 3 : 2);
        Turn(TEXT("r.XeSS.Enabled"),Upscaler>.5f);
    }
    const bool Between = FrameGeneration && GeneratesFrames();
    Turn(TEXT("r.XeLL.Enabled"),Between);
    Turn(TEXT("r.XeFG.Enabled"),Between);
}

void FSimSettings::UsePerformanceGraphics(UGameUserSettings& User)
{
    User.SetOverallScalabilityLevel(3);
    // Measured: these two levels cost the most for what they add. The rest stay at Epic.
    User.SetShadowQuality(2);
    User.SetAntiAliasingQuality(2);
    User.SetResolutionScaleValueEx(100);
}

void FSimSettings::UpgradeGraphics()
{
    // Test runs start the game before their test is flagged as running, so look at the command line too.
    if (GIsAutomationTesting || FCString::Strifind(FCommandLine::Get(),TEXT("Automation "))
        || !FApp::CanEverRender() || !GEngine) return;
    int32 Version = 0;
    GConfig->GetInt(SettingsSection,TEXT("GraphicsVersion"),Version,GGameUserSettingsIni);
    auto* User = GEngine->GetGameUserSettings();
    if (Version>=3 || !User) return;
    UsePerformanceGraphics(*User);
    User->ApplyNonResolutionSettings();
    User->SaveSettings();
    GConfig->SetInt(SettingsSection,TEXT("GraphicsVersion"),3,GGameUserSettingsIni);
    GConfig->Flush(false,GGameUserSettingsIni);
}
