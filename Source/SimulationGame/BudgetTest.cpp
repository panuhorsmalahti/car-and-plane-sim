#if WITH_DEV_AUTOMATION_TESTS
#include "Helsinki.h"
#include "Airliner.h"
#include "SimGameMode.h"
#include "SimSettings.h"
#include "Skyline.h"
#include "Walker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "ProfilingDebugging/CsvProfiler.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBudgetTest,"Simulation.Performance.Budget",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// Records what every pass costs the graphics card in a set of scenes, one file each. Tools/budget.py starts it and reads them.
// -Level=0 to 4 picks the quality preset, anything else the default settings. -Into= is the folder, -Scenes=Home,Cabin a choice.
class FBudgetRecorder final : public IAutomationLatentCommand
{
public:
    explicit FBudgetRecorder(FAutomationTestBase& InTest) : Test(InTest)
    {
        FString Only;
        FParse::Value(FCommandLine::Get(),TEXT("Into="),Folder);
        FParse::Value(FCommandLine::Get(),TEXT("Scenes="),Only,false);
        TArray<FString> Names;
        Only.ParseIntoArray(Names,TEXT(","));
        auto Add = [&](const TCHAR* Name,const TCHAR* Map,TFunction<void(ASimGameMode&,APlayerController&)> Set)
        {
            if (Names.IsEmpty() || Names.Contains(Name)) Scenes.Add({Name,Map,MoveTemp(Set)});
        };
        auto Stand = [](FVector Eye,FRotator Way,float Rain=0,float Hour=-1)
        {
            return [=](ASimGameMode& Game,APlayerController& PC)
            {
                auto* Walker = Cast<AWalker>(PC.GetPawn());
                if (!Walker) return;
                Walker->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
                Walker->SetActorLocation(Eye);
                PC.SetControlRotation(Way);
                Game.Weather.Mode = Rain>0 ? FSimWeather::Shower : FSimWeather::Clear;
                Game.Weather.Rain = Game.Weather.Wetness = Rain;
                Game.Clock.Set(Hour<0 ? FSunClock::PhotoHour : Hour);
            };
        };
        using namespace Helsinki;
        const TCHAR* Town = TEXT("?Airport");
        Add(TEXT("Home"),Town,Stand({HomeX-730,HomeY-85,105},{0,36,0}));
        Add(TEXT("Crossing"),Town,Stand({-4100,Parking-670,97},{-6,29,0}));
        Add(TEXT("Approach"),Town,Stand({-32000,Runway-41000,30500},{-19,28,0}));
        Add(TEXT("Lake"),Town,Stand({FLakeRoad::JunctionX-2600,FLakeRoad::Y,200},{-4,180,0}));
        Add(TEXT("Town"),Town,Stand({-2000,-4200,1500},{-7,-102,0}));
        Add(TEXT("Rain"),Town,Stand({-4100,Parking-670,97},{-6,29,0},1));
        Add(TEXT("Night"),Town,Stand({-4100,Parking-670,97},{-6,29,0},0,0));
        Add(TEXT("Hangar"),Town,Stand({-2900,Helsinki::Stand-2300,170},{4,38,0}));
        // Behind the car on the grid with four others ahead, then from the driver's seat.
        auto Car = [](int32 View)
        {
            return [View](ASimGameMode& Game,APlayerController& PC)
            {
                Game.Weather.Mode = FSimWeather::Clear;
                auto* Skyline = Cast<ASkyline>(PC.GetPawn());
                for (int32 I=0; Skyline && I<View; ++I) Skyline->NextView();
            };
        };
        Add(TEXT("Grid"),TEXT("?Track?Race"),Car(0));
        Add(TEXT("Cabin"),TEXT("?Track?Race?Again"),Car(2));
        Add(TEXT("Cockpit"),TEXT("?Fly"),[](ASimGameMode& Game,APlayerController& PC)
        {
            Game.Weather.Mode = FSimWeather::Clear;
            auto* Jet = Cast<AAirliner>(PC.GetPawn());
            for (int32 I=0; Jet && I<3 && !Jet->Inside(); ++I) Jet->NextView();
        });
        // Every scene once more after each line of console commands in a file. A line starts with its name.
        FString Tries;
        TArray<FString> Lines;
        if (!FParse::Value(FCommandLine::Get(),TEXT("Tries="),Tries) || !FFileHelper::LoadFileToStringArray(Lines,*Tries)) return;
        const auto Plain = MoveTemp(Scenes);
        Scenes.Reset();
        for (const FScene& Scene : Plain)
        {
            Scenes.Add(Scene);
            for (const FString& Line : Lines)
            {
                TArray<FString> Commands;
                Line.ParseIntoArray(Commands,TEXT(";"));
                if (Commands.Num()<1) continue;
                const FString Name = Commands[0].TrimStartAndEnd();
                Commands.RemoveAt(0);
                Scenes.Add({Scene.Name+TEXT("-")+Name,Scene.Map,[Commands](ASimGameMode&,APlayerController& PC)
                {
                    for (const FString& Command : Commands) PC.ConsoleCommand(Command.TrimStartAndEnd());
                }});
            }
        }
    }
    virtual bool Update() override
    {
        const double Now = FPlatformTime::Seconds();
        if (Now<Next) return false;
        auto* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        auto* Game = World ? World->GetAuthGameMode<ASimGameMode>() : nullptr;
        if (!Game || !PC || !PC->GetPawn()) return false;
        if (!Scenes.IsValidIndex(At)) return true;
        const FScene& Scene = Scenes[At];
        switch (Stage)
        {
        case Load:
            if (Map==Scene.Map) { Stage = Settle; return false; }
            Map = Scene.Map;
            if (!Chosen)
            {
                // Never saved: the player's own choice stays.
                auto* User = GEngine->GetGameUserSettings();
                int32 Level = -1;
                FParse::Value(FCommandLine::Get(),TEXT("Level="),Level);
                FSimSettings::UsePerformanceGraphics(*User);
                // Measured at a fixed size, with the upscaler that everybody has.
                FSimSettings::Get().HoldRate = FSimSettings::Get().Upscaler = 0;
                FSimSettings::Get().ApplyResolution();
                if (Level>=0 && Level<=4) User->SetOverallScalabilityLevel(Level);
                User->SetResolutionScaleValueEx(100);
                User->ApplyNonResolutionSettings();
                Chosen = true;
            }
            UGameplayStatics::OpenLevel(World,TEXT("/Engine/Maps/Entry"),true,Map);
            Next = Now+4;
            Stage = Settle;
            return false;
        case Settle:
            Scene.Set(*Game,*PC);
            Next = Now+4;
            Stage = Record;
            return false;
        case Record:
            FCsvProfiler::Get()->BeginCapture(-1,Folder,Scene.Name+TEXT(".csv"));
            Next = Now+3;
            Stage = Stop;
            return false;
        case Stop:
            File = FCsvProfiler::Get()->EndCapture();
            Stage = Wait;
            return false;
        case Wait:
            if (!File.IsReady()) return false;
            Test.AddInfo(TEXT("Recorded ")+File.Get());
            ++At;
            Stage = Load;
            return false;
        }
        return true;
    }
private:
    struct FScene { FString Name, Map; TFunction<void(ASimGameMode&,APlayerController&)> Set; };
    enum EStage { Load, Settle, Record, Stop, Wait };
    FAutomationTestBase& Test;
    TArray<FScene> Scenes;
    FString Folder, Map;
    TSharedFuture<FString> File;
    int32 At = 0, Stage = Load;
    bool Chosen = false;
    double Next = 0;
};

bool FBudgetTest::RunTest(const FString& Parameters)
{
    if (!FApp::CanEverRender()) { AddInfo(TEXT("Needs graphics: run Tools/budget.py")); return true; }
    ADD_LATENT_AUTOMATION_COMMAND(FBudgetRecorder(*this));
    return true;
}
#endif
