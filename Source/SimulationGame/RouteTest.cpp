#if WITH_DEV_AUTOMATION_TESTS
#include "Airliner.h"
#include "SimGameMode.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRouteTest,"Simulation.Flight.Route",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// From one airport to the other with the crew at work (CrewFlight.cpp): by hand off the runway, then route, descent and an automatic landing.
// Launch with Entry?Fly?Depart?From=EFHK?To=EFTP, or the other way round.
class FRouteSequence final : public IAutomationLatentCommand
{
public:
    explicit FRouteSequence(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        auto* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        auto* Jet = PC ? Cast<AAirliner>(PC->GetPawn()) : nullptr;
        auto* Game = World ? World->GetAuthGameMode<ASimGameMode>() : nullptr;
        if (!Test.TestNotNull(TEXT("Launch Entry?Fly?Depart?From=EFHK?To=EFTP"),Jet) || !Game->Goal || !Game->Origin) return true;
        const auto& S = Jet->State;
        auto& G = Jet->Guidance;
        auto& C = Jet->Computer;
        const FRunwayEnd& Goal = *Game->Goal;
        if (!Begun)
        {
            if (World->GetTimeSeconds()<4) return false;
            Begun = true;
            const FRunwayEnd& Base = *Game->Origin;
            Test.AddInfo(FString::Printf(TEXT("On %s at %.1f m, heading %.1f, %.1f m off the centreline"),Base.Field,S.height,S.heading,Base.Across(S.north,S.east)));
            Test.TestTrue(TEXT("Lined up on the runway"),S.onGround && FMath::Abs(Base.Across(S.north,S.east))<2 && FMath::Abs(FRotator::NormalizeAxis(S.heading-Base.Track))<1.5);
            Test.TestTrue(TEXT("Wheels on the ground"),FMath::Abs(S.height-2.65-Base.Level(200))<.6);
            Jet->ToggleCircuit();
            Test.TestTrue(TEXT("The crew takes it"),Jet->Crewed);
            Test.TestTrue(TEXT("The route is loaded and drawn on the map"),C.Active.Legs.Num()>3);
        }
        // Many steps a frame: the flight takes about twenty minutes.
        for (int32 I=0; I<40; ++I)
        {
            const double Radio = S.aboveGround-3.3, ToGo = C.Remaining(S);
            Highest = FMath::Max(Highest,S.height);
            if (!S.onGround)
            {
                Flown = true;
                if (Jet->CrewPresses>1) { Test.AddError(TEXT("The autopilot let go")); return true; }
                if (ToGo<3 && Radio>60)
                {
                    Wide = FMath::Max(Wide,FMath::Abs(Goal.Across(S.north,S.east)));
                    High = FMath::Max(High,FMath::Abs(Goal.Glide(S.north,S.east,S.height)));
                }
                Sink = S.climbFpm;
                if (Radio>20 && Clock<120) { Lowest = FMath::Min(Lowest,S.climbFpm); if (int32(Clock)%5==0) Say(*Jet); }
                if (const FString Now = Jet->Cautions(); Now!=Lit) { Lit = Now; Cautioned |= !Now.IsEmpty() && Radio>30; Test.AddInfo(FString::Printf(TEXT("%.0f s, cautions: %s"),Clock,Lit.IsEmpty() ? TEXT("none") : *Lit)); }
                if (C.Leg!=Last) { Last = C.Leg; Say(*Jet); }
                if (G.Vertical!=Mode) { Mode = G.Vertical; Say(*Jet); }
            }
            else if (Flown && !Landed)
            {
                Landed = true;
                Say(*Jet);
                Test.TestTrue(TEXT("Touches down on the runway, near the marks"),Goal.Along(S.north,S.east)>150 && Goal.Along(S.north,S.east)<900 && FMath::Abs(Goal.Across(S.north,S.east))<6);
                Test.TestTrue(TEXT("Softly"),Sink>-420);
                Test.AddInfo(FString::Printf(TEXT("At most %.1f m off the centreline and %.2f degrees off the glide path, down %.0f m past the threshold at %.0f fpm"),Wide,High,Goal.Along(S.north,S.east),Sink));
                Test.TestTrue(TEXT("On both beams all the way down"),Wide<14 && High<.2);
            }
            if (Landed) { Off = FMath::Max(Off,FMath::Abs(Goal.Across(S.north,S.east))); }
            Jet->Accelerated = Jet->Hurries();
            Clock += .25*(Jet->Accelerated ? 8 : 1);
            Jet->Tick(.25f);
            if (Clock-Told>120) { Told = Clock; Say(*Jet); }
            if (Jet->Failed) { Test.AddError(TEXT("The flight model gave up")); Say(*Jet); return true; }
            if (Landed && !Jet->Crewed)
            {
                const double Along = Goal.Along(S.north,S.east);
                Test.AddInfo(FString::Printf(TEXT("Stopped %.0f m down the runway after %.0f minutes, highest %.0f ft"),Along,Clock/60,Highest/.3048));
                Test.AddInfo(FString::Printf(TEXT("Climbs at %.0f fpm at least"),Lowest));
            Test.TestTrue(TEXT("Keeps climbing when the autopilot takes over"),Lowest>300);
            Test.TestFalse(TEXT("No cautions in the air"),Cautioned);
            Test.TestTrue(TEXT("Stops on the runway"),Along<Goal.Long && Off<8);
                Test.TestTrue(TEXT("Cruises at the height asked for"),FMath::Abs(Highest/.3048-C.Active.CruiseFeet)<250);
                Test.TestTrue(TEXT("At the height of the airport"),FMath::Abs(S.height-2.65-Goal.Level(Along))<1);
                return true;
            }
            if (Clock>3000) { Test.AddError(TEXT("Never arrived")); return true; }
        }
        return false;
    }
private:
    void Say(const AAirliner& Jet)
    {
        const auto& S = Jet.State;
        const auto& C = Jet.Computer;
        Test.AddInfo(FString::Printf(TEXT("%5.0f s  %s  %5.1f NM  %5.0f ft (path %5.0f)  %3.0f kt (%3.0f)  GS %3.0f  %+5.0f fpm  bank %+.0f  pitch %+.1f  flaps %d  thr %.2f  %s %s ch%d  off %.0f m"),Clock,
            C.Active.Legs.IsValidIndex(C.Leg) ? FDeckComputer::Fixes[C.Active.Legs[C.Leg]].Name : TEXT("----"),C.Remaining(S),(S.height-3.3)/.3048,C.PathFeet(S),S.knots,C.PathKnots(S),S.groundKnots,S.climbFpm,
            S.bank,S.pitch,Handling::FlapDegrees(S.flaps),Jet.Controls.throttle,*Jet.Guidance.LateralLabel(),*Jet.Guidance.VerticalLabel(),Jet.Guidance.Channel,EndAt(S.north,S.east).Across(S.north,S.east)));
    }
    FAutomationTestBase& Test;
    bool Begun = false, Flown = false, Landed = false;
    double Clock = 0, Told = 0, Highest = 0, Wide = 0, High = 0, Sink = 0, Off = 0, Lowest = 9999;
    FString Lit;
    bool Cautioned = false;
    int32 Last = 0;
    FDeckGuidance::EVertical Mode = FDeckGuidance::EVertical::Pitch;
};

bool FRouteTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FRouteSequence(*this));
    return true;
}
#endif
