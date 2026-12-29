#if WITH_DEV_AUTOMATION_TESTS
#include "SimGameMode.h"
#include "SimSettings.h"
#include "DynamicResolutionState.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FResolutionTest,"Simulation.Performance.Resolution",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// Goes through the upscalers and lets the dynamic resolution find its size, with the frames measured.
class FResolutionSequence final : public IAutomationLatentCommand
{
public:
    explicit FResolutionSequence(FAutomationTestBase& InTest) : Test(InTest), Kept(FSimSettings::Get())
    {
        const float Hold = 1000;
        Cases = {{TEXT("TSR at 100 %"),0,100,0},{TEXT("TSR at 60 %"),0,60,0}};
        if (FSimSettings::HasXeSS()) Cases.Append({{TEXT("XeSS at 100 %"),1,100,0},{TEXT("XeSS at 60 %"),1,60,0}});
        // Out of reach, then easy.
        Cases.Append({{TEXT("TSR holding 1000 FPS"),0,100,Hold},{TEXT("TSR holding 5 FPS"),0,100,5}});
        if (FSimSettings::HasXeSS()) Cases.Append({{TEXT("XeSS holding 1000 FPS"),1,100,Hold},{TEXT("XeSS holding 5 FPS"),1,100,5}});
    }
    virtual bool Update() override
    {
        const double Now = FPlatformTime::Seconds();
        if (Now<Next) { ++Frames; return false; }
        auto* User = GEngine->GetGameUserSettings();
        auto& Settings = FSimSettings::Get();
        if (Stage==0)
        {
            if (!Cases.IsValidIndex(At))
            {
                Settings = Kept;
                FSimSettings::UsePerformanceGraphics(*User);
                Settings.Apply();
                User->ApplyNonResolutionSettings();
                return true;
            }
            Settings.Upscaler = Cases[At].Upscaler;
            Settings.HoldRate = Cases[At].Hold;
            User->SetResolutionScaleValueEx(Cases[At].Scale);
            Settings.ApplyResolution();
            User->ApplyNonResolutionSettings();
            Next = Now+3;
            Stage = 1;
            return false;
        }
        if (Stage==1)
        {
            Frames = 0; Since = Now; Next = Now+2; Stage = 2;
            return false;
        }
        if (Stage==2)
        {
            const FCase& Case = Cases[At];
            const double Milliseconds = (Now-Since)*1000/FMath::Max(1,Frames);
            FDynamicResolutionStateInfos Infos;
            GEngine->GetDynamicResolutionCurrentStateInfos(Infos);
            const float Size = Infos.Status==EDynamicResolutionStatus::Enabled ? Infos.ResolutionFractionApproximations[GDynamicPrimaryResolutionFraction]*100 : Case.Scale;
            Test.AddInfo(FString::Printf(TEXT("%s: %.1f ms a frame, drawn at %.0f %%"),*Case.Name,Milliseconds,Size));
            Test.TestEqual(Case.Name+TEXT(" follows the setting"),Infos.Status==EDynamicResolutionStatus::Enabled,Case.Hold>0);
            if (Case.Hold>=1000) Test.TestTrue(Case.Name+TEXT(" goes down to half"),Size<56);
            if (Case.Hold==5) Test.TestTrue(Case.Name+TEXT(" stays at full size"),Size>97);
            if (const auto* Switch = IConsoleManager::Get().FindConsoleVariable(TEXT("r.XeSS.Enabled")))
                Test.TestEqual(Case.Name+TEXT(" upscaler"),Switch->GetBool(),Case.Upscaler>0);
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("resolution-%d"),At),false,false);
            ++At;
            Next = Now+.5;
            Stage = 0;
        }
        return false;
    }
private:
    struct FCase { FString Name; float Upscaler, Scale, Hold; };
    FAutomationTestBase& Test;
    FSimSettings Kept;
    TArray<FCase> Cases;
    int32 At = 0, Stage = 0, Frames = 0;
    double Next = 0, Since = 0;
};

bool FResolutionTest::RunTest(const FString& Parameters)
{
    if (!FApp::CanEverRender()) { AddInfo(TEXT("Needs graphics")); return true; }
    ADD_LATENT_AUTOMATION_COMMAND(FResolutionSequence(*this));
    return true;
}
#endif
