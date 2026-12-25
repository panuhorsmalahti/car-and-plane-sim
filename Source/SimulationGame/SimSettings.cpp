#include "SimSettings.h"
#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "CockpitSound.h"
#include "SkylineSound.h"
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
    V(TEXT("Master"),S.Master); V(TEXT("Engine"),S.Engine); V(TEXT("Tires"),S.Tires); V(TEXT("Jet"),S.Jet);
    V(TEXT("Sensitivity"),S.Sensitivity); V(TEXT("InvertY"),S.InvertY);
    V(TEXT("DriverFov"),S.DriverFov); V(TEXT("ChaseFov"),S.ChaseFov);
    V(TEXT("WalkFov"),S.WalkFov); V(TEXT("CockpitFov"),S.CockpitFov);
    V(TEXT("Hud"),S.Hud); V(TEXT("ControlHints"),S.ControlHints); V(TEXT("Mph"),S.Mph);
    V(TEXT("Mirrors"),S.Mirrors); V(TEXT("Gamma"),S.Gamma);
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

void FSimSettings::Apply() const
{
    USkylineSound::Volume.Store(Master*Engine);
    UTireScreechSound::Volume.Store(Master*Tires);
    UTurbofanSound::Volume.Store(Master*Jet);
    UCockpitSound::Volume.Store(Master);
    if (GEngine) GEngine->DisplayGamma = Gamma;
}

void FSimSettings::UsePerformanceGraphics(UGameUserSettings& User)
{
    User.SetOverallScalabilityLevel(3);
    User.SetGlobalIlluminationQuality(2);
    User.SetShadowQuality(2);
    User.SetReflectionQuality(2);
    User.SetResolutionScaleValueEx(75);
}

void FSimSettings::UpgradeGraphics()
{
    if (GIsAutomationTesting || !FApp::CanEverRender() || !GEngine) return;
    int32 Version = 0;
    GConfig->GetInt(SettingsSection,TEXT("GraphicsVersion"),Version,GGameUserSettingsIni);
    auto* User = GEngine->GetGameUserSettings();
    if (Version>=1 || !User) return;
    UsePerformanceGraphics(*User);
    User->ApplyNonResolutionSettings();
    User->SaveSettings();
    GConfig->SetInt(SettingsSection,TEXT("GraphicsVersion"),1,GGameUserSettingsIni);
    GConfig->Flush(false,GGameUserSettingsIni);
}
