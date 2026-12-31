#if WITH_DEV_AUTOMATION_TESTS
#include "Airliner.h"
#include "Race.h"
#include "SimGameMode.h"
#include "Controllers.h"
#include "Skyline.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMenuTest,"Simulation.Menu.NewGame",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

class FMenuSequence final : public IAutomationLatentCommand
{
public:
    explicit FMenuSequence(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        using EScreen = FMainMenu::EScreen;
        const double Now = FPlatformTime::Seconds();
        if (Now<Next) return false;
        auto* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        auto* Game = World ? World->GetAuthGameMode<ASimGameMode>() : nullptr;
        if (!PC || !Game || !PC->GetPawn()) return false;
        auto Hold = [PC](FKey Key,bool Down)
        {
            PC->InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),Key,
                Down ? IE_Pressed : IE_Released,Down ? 1.f : 0.f,false,FPlatformTime::Cycles64()));
        };
        auto Tap = [&](FKey Key) { Hold(Key,true); Hold(Key,false); };
        auto Picture = [](const TCHAR* Name) { if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(Name,false,false); };
        auto* Car = Cast<ASkyline>(PC->GetPawn());
        auto* Jet = Cast<AAirliner>(PC->GetPawn());
        Next = Now+.7;
        switch (Stage++)
        {
        case 0: Next = Now+2; break;
        case 1: Tap(EKeys::Escape); break;
        case 2:
            Test.TestTrue(TEXT("Esc opens the main menu, pauses and frees the mouse"),
                Game->Front.Screen==EScreen::Main && World->IsPaused() && PC->bShowMouseCursor);
            Test.TestTrue(TEXT("New game, Career, Options, Photo mode and Quit"),Game->Front.Items.Num()==5 && Game->Front.Items[0].Label==TEXT("New game") &&
                Game->Front.Items[1].Label==TEXT("Career") && Game->Front.Items[2].Label==TEXT("Options") && Game->Front.Items[3].Label==TEXT("Photo mode") && Game->Front.Items[4].Label==TEXT("Quit"));
            Picture(TEXT("Menu_Main.png"));
            break;
        case 3: Tap(EKeys::Escape); break;
        case 4:
            Test.TestTrue(TEXT("Esc again resumes"),!Game->Front.Open() && !World->IsPaused() && !PC->bShowMouseCursor);
            Tap(EKeys::Escape);
            break;
        case 5: Tap(EKeys::Down); Tap(EKeys::Down); Tap(EKeys::Enter); break;
        case 6:
            Test.TestTrue(TEXT("Options opens the settings"),Game->Menu.Open && Game->Front.Screen==EScreen::Options);
            Tap(EKeys::Escape);
            break;
        case 7:
            Test.TestTrue(TEXT("Esc steps back from the settings"),!Game->Menu.Open && Game->Front.Screen==EScreen::Main && World->IsPaused());
            if (FApp::CanEverRender()) Click(*Game,0);
            else { Game->Front.Row = 0; Tap(EKeys::Enter); }
            break;
        case 8:
            Test.TestTrue(TEXT("New game offers Race and Fly"),Game->Front.Screen==EScreen::NewGame && Game->Front.Items.Num()==2);
            Game->Front.Row = 0;
            Picture(TEXT("Menu_NewGame.png"));
            break;
        case 9: Tap(EKeys::Escape); break;
        case 10:
            Test.TestTrue(TEXT("Esc steps back from New game"),Game->Front.Screen==EScreen::Main);
            Game->Front.Row = 0;
            Tap(EKeys::Enter);
            break;
        case 11: Game->Front.Row = 0; Tap(EKeys::Enter); break;
        case 12:
        {
            const auto& Page = Game->Menu.Pages[Game->Menu.Page];
            Test.TestTrue(TEXT("Race opens its page, with the start on top"),Game->Menu.Open && Page.Title==TEXT("Race") && Page.Items[0].Label==TEXT("Start the race"));
            Picture(TEXT("Menu_RacePage.png"));
            break;
        }
        case 13:
            ++Game->Menu.Page;
            Test.TestTrue(TEXT("The car setup is beside it"),Game->Menu.Pages[Game->Menu.Page].Title==TEXT("Car setup"));
            Picture(TEXT("Menu_SetupPage.png"));
            break;
        case 14:
            --Game->Menu.Page;
            Game->Menu.Row = 0;
            Old = World;
            Tap(EKeys::Enter);
            Deadline = Now+90;
            break;
        case 15:
        {
            if (Pending(World,Car!=nullptr,Now)) return false;
            if (!Test.TestNotNull(TEXT("Race puts the player in the car"),Car)) return true;
            const auto Place = Game->Track.Locate(Car->GetActorLocation());
            const double Before = Game->Track.Path.Num()-Place.S;
            Test.TestTrue(TEXT("On the grid behind the start line"),Before>2 && Before<45 && Place.Away<Place.Half);
            Test.TestTrue(TEXT("Race is running with the mouse captured"),!World->IsPaused() && !PC->bShowMouseCursor && !Game->Front.Open());
            Heading = Car->GetActorRotation().Yaw;
            Test.TestTrue(TEXT("Four rivals line up"),Game->Race && Game->Race->Entrants.Num()==5);
            Hold(EKeys::W,true);
            break;
        }
        case 16:
            // Throttle down all through the countdown.
            if (Game->Race && Game->Race->Phase==ARace::EPhase::Lights && Now<Deadline) { --Stage; Next = Now; return false; }
            Next = Now+1.3;
            break;
        case 17:
            // Before it reaches the car in front.
            Test.AddInfo(FString::Printf(TEXT("Turned %.1f degrees off the grid"),Car ? FRotator::NormalizeAxis(Car->GetActorRotation().Yaw-Heading) : 0.));
            Test.TestTrue(TEXT("Full throttle from the first moment goes straight"),
                Car && FMath::Abs(FRotator::NormalizeAxis(Car->GetActorRotation().Yaw-Heading))<8);
            Next = Now+1.7;
            break;
        case 18:
            Test.TestTrue(TEXT("The car drives off when the lights go out"),Car && Car->GetVelocity().Size()>900);
            Picture(TEXT("Menu_Race.png"));
            break;
        case 19: Hold(EKeys::W,false); Tap(EKeys::Escape); break;
        case 20: Tap(EKeys::Enter); break;
        case 21:
            if (FApp::CanEverRender()) Click(*Game,1);
            else { Tap(EKeys::Right); Tap(EKeys::Enter); }
            break;
        case 22:
        {
            const auto& Page = Game->Menu.Pages[Game->Menu.Page];
            Test.TestTrue(TEXT("Fly opens its page, with the start on top"),Game->Menu.Open && Page.Title==TEXT("Flight") && Page.Items[0].Label==TEXT("Start the flight"));
            Picture(TEXT("Menu_FlightPage.png"));
            break;
        }
        case 23:
        case 24:
            Kept = Stage==24 ? Game->Menu.Page : Kept;
            Game->Menu.Page = Game->Menu.Pages.IndexOfByPredicate([this](const FSettingsMenu::FPage& P) { return P.Title==(Stage==24 ? TEXT("Wheel") : TEXT("Yoke")); });
            Game->Menu.Row = 3;
            Game->Menu.Adjust(1);
            Test.TestTrue(TEXT("The page asks for a control"),FControllers::Get().Asking());
            Picture(Stage==24 ? TEXT("Menu_WheelPage.png") : TEXT("Menu_YokePage.png"));
            break;
        case 25:
            // Esc ends the question, not the menu.
            for (int32 I=0; I<8 && FControllers::Get().Asking(); ++I) Game->ToggleMenu();
            Test.TestTrue(TEXT("The settings stay open"),Game->Menu.Open);
            Game->Menu.Page = Kept;
            break;
        case 26:
            Game->Menu.Row = 0;
            Old = World;
            Deadline = Now+90;
            Tap(EKeys::Enter);
            break;
        case 27:
            if (Pending(World,Jet!=nullptr,Now)) return false;
            if (!Test.TestNotNull(TEXT("Fly puts the player in the 737"),Jet)) return true;
            Next = Now+8;
            break;
        case 28:
        {
            const auto& S = Jet->Readings();
            Test.TestTrue(TEXT("Seated in the flight deck"),Jet->Inside());
            Test.TestTrue(TEXT("Stationary on the runway, lined up"),S.onGround && S.groundKnots<1 &&
                FMath::Abs(FRotator::NormalizeAxis(S.heading))<1 && FVector::Dist2D(Jet->GetActorLocation(),AAirliner::Start)<300);
            Test.TestTrue(TEXT("Engines running, take-off flaps set"),S.running[0] && S.running[1] && FMath::Abs(S.flaps-.375)<.02);
            Test.TestEqual(TEXT("No cautions waiting"),Jet->Cautions(),FString());
            Picture(TEXT("Menu_Fly.png"));
            break;
        }
        case 29: Hold(EKeys::W,true); Next = Now+3; Deadline = Now+90; break;
        default:
        {
            // Nothing but throttle and rotation should be needed.
            const auto& S = Jet->Readings();
            Next = Now+.1;
            if (S.groundKnots>145 && !Rotating) { Rotating = true; Hold(EKeys::Down,true); }
            if (Rotating && S.pitch>8) Hold(EKeys::Down,false);
            if (S.onGround || S.height<30)
            {
                if (Now<Deadline) return false;
                Test.AddError(FString::Printf(TEXT("No take-off: %.0f kt, %.1f m, pitch %.1f"),S.groundKnots,S.height,S.pitch));
                return true;
            }
            Test.AddInfo(FString::Printf(TEXT("Airborne from the menu start, %.0f kt after %.0f m"),S.groundKnots,S.north));
            return true;
        }
        }
        return false;
    }

private:
    // The old world keeps ticking for a moment while the loading screen comes up.
    bool Pending(UWorld* World,bool Seated,double Now)
    {
        if ((World!=Old.Get() && Seated) || Now>Deadline) return false;
        --Stage;
        Next = Now+.5;
        if (World!=Old.Get()) Next = Now+1;
        return true;
    }

    // A real left click through Slate, as the mouse would send it.
    void Click(ASimGameMode& Game,int32 Item)
    {
        if (!Test.TestTrue(TEXT("Menu item is on screen"),Game.Front.Areas().IsValidIndex(Item))) return;
        auto& Slate = FSlateApplication::Get();
        const auto Viewport = GEngine->GameViewport->GetGameViewportWidget();
        const auto Window = GEngine->GameViewport->GetWindow();
        if (!Viewport || !Window) return;
        const FVector2D At = FVector2D(Viewport->GetTickSpaceGeometry().GetAbsolutePosition())+Game.Front.Areas()[Item].GetCenter();
        Slate.SetCursorPos(At);
        const TSet<FKey> None, Left{EKeys::LeftMouseButton};
        Slate.ProcessMouseMoveEvent(FPointerEvent(0,At,At,None,FKey(),0,FModifierKeysState()));
        Slate.ProcessMouseButtonDownEvent(Window->GetNativeWindow(),
            FPointerEvent(0,At,At,Left,EKeys::LeftMouseButton,0,FModifierKeysState()));
        Slate.ProcessMouseButtonUpEvent(FPointerEvent(0,At,At,None,EKeys::LeftMouseButton,0,FModifierKeysState()));
    }

    FAutomationTestBase& Test;
    TWeakObjectPtr<UWorld> Old;
    int32 Kept = 0;
    int32 Stage = 0;
    bool Rotating = false;
    double Next = 0, Deadline = 0, Heading = 0;
};

bool FMenuTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FMenuSequence(*this));
    return true;
}
#endif
