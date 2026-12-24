#include "SimSettings.h"
#include "Engine/Engine.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "SkylineSound.h"
#include "TireScreechSound.h"
#include "TurbofanSound.h"

namespace
{
    const TCHAR* Section = TEXT("SimulationGame.Settings");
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
    V(TEXT("Mirrors"),S.Mirrors); V(TEXT("MotionBlur"),S.MotionBlur); V(TEXT("Gamma"),S.Gamma);
}

void FSimSettings::Load()
{
    struct
    {
        void operator()(const TCHAR* Key,float& Value) const { GConfig->GetFloat(Section,Key,Value,GGameUserSettingsIni); }
        void operator()(const TCHAR* Key,bool& Value) const { GConfig->GetBool(Section,Key,Value,GGameUserSettingsIni); }
    } Read;
    Visit(*this,Read);
}

void FSimSettings::Save() const
{
    // Automated runs must not rewrite the player's preferences.
    if (GIsAutomationTesting) return;
    struct
    {
        void operator()(const TCHAR* Key,float Value) const { GConfig->SetFloat(Section,Key,Value,GGameUserSettingsIni); }
        void operator()(const TCHAR* Key,bool Value) const { GConfig->SetBool(Section,Key,Value,GGameUserSettingsIni); }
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
    if (GEngine) GEngine->DisplayGamma = Gamma;
    if (auto* Blur = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MotionBlurQuality")))
        Blur->Set(MotionBlur ? 4 : 0,ECVF_SetByGameSetting);
}
