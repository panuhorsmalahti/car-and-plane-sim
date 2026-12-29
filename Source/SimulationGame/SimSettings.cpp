#include "SimSettings.h"
#include "RenderUtils.h"
#include "RHI.h"
#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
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
    V(TEXT("ViewSpeed"),S.ViewSpeed); V(TEXT("ViewTurn"),S.ViewTurn); V(TEXT("ViewShake"),S.ViewShake); V(TEXT("Rumble"),S.Rumble);
    V(TEXT("RearWing"),S.RearWing); V(TEXT("TimeRate"),S.TimeRate); V(TEXT("RaceLaps"),S.RaceLaps);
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
