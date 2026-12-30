#if WITH_DEV_AUTOMATION_TESTS
#include "Race.h"
#include "SimGameMode.h"
#include "SimSettings.h"
#include "R34Suspension.h"
#include "Skyline.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRaceTest,"Simulation.Race.Ahvenisto",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// The computer also drives the player's car, so a full race runs unattended. Without
// rendering there are frames to spare and the race runs at several times real speed.
class FRaceSequence final : public IAutomationLatentCommand
{
public:
    explicit FRaceSequence(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        auto* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        auto* Game = World ? World->GetAuthGameMode<ASimGameMode>() : nullptr;
        if (!Test.TestNotNull(TEXT("Start with --race"),PC) || !Game) return true;
        ARace* Race = Game->Race;
        const double Now = World->GetTimeSeconds();
        const bool Drawn = FApp::CanEverRender();
        auto Cars = [World] { int32 N = 0; for (TActorIterator<ASkyline> It(World); It; ++It) ++N; return N; };
        auto Tap = [PC](FKey Key)
        {
            for (EInputEvent Event : {IE_Pressed,IE_Released})
                PC->InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),Key,Event,
                    Event==IE_Pressed ? 1.f : 0.f,false,FPlatformTime::Cycles64()));
        };
        if (Now<Next) return false;
        if (Stage<=4 && !Test.TestNotNull(TEXT("Race is on"),Race)) return true;
        auto Spot = [&](int32 I) { return Race->Entrants[I].Car->GetActorLocation(); };
        switch (Stage)
        {
        case 0:
            Test.TestEqual(TEXT("Three laps by default"),Race->LapCount,3);
            Test.TestTrue(TEXT("Five cars"),Race->Entrants.Num()==5 && Cars()==5);
            // F9 starts the race again, so the test sees the whole countdown.
            Test.TestEqual(TEXT("The player starts last"),Race->Position(0),5);
            Tap(EKeys::F9);
            Next = Now+.8;
            Stage = 1;
            return false;
        case 1:
            Test.TestTrue(TEXT("Restart keeps five cars"),Race->Entrants.Num()==5 && Cars()==5);
            for (int32 I=0; I<5; ++I)
            {
                Held[I] = Spot(I);
                Test.TestTrue(TEXT("Car stands in its slot"),Race->Entrants[I].Car->GetActorUpVector().Z>.99 &&
                    Game->Track.Locate(Held[I]).Away<400);
                for (int32 J=0; J<I; ++J)
                {
                    Test.TestTrue(TEXT("Slots are apart"),FVector::Dist(Held[I],Held[J])>700);
                    Test.TestTrue(TEXT("Colours differ"),!Race->Entrants[I].Colour.Equals(Race->Entrants[J].Colour,.2f));
                }
            }
            Race->Demonstration = true;
            // Three laps take five minutes at real speed; one is enough to look at.
            if (Drawn) Race->LapCount = 1;
            // -RaceLaps=1 with -RaceWet or -RaceDry for a quick look at the drivers alone.
            FParse::Value(FCommandLine::Get(),TEXT("RaceLaps="),Race->LapCount);
            if (FParse::Param(FCommandLine::Get(),TEXT("RaceDry"))) Game->Weather.Mode = FSimWeather::Clear;
            if (FParse::Param(FCommandLine::Get(),TEXT("RaceWet")))
            {
                Game->Weather.Mode = FSimWeather::Shower;
                Game->Weather.Rain = Game->Weather.Wetness = 1;
            }
            // -RaceSlow puts a hesitant driver in the player's car, for the rivals to pass.
            if (FParse::Param(FCommandLine::Get(),TEXT("RaceSlow")))
                for (float& Pace : Race->Entrants[0].Pace) Pace = FMath::Min(Pace*.8f,28.f);
            Next = Now+2;
            Stage = 2;
            return false;
        case 2:
            if (Drawn && !Shots) { Shots = 1; FScreenshotRequest::RequestScreenshot(TEXT("RaceGrid.png"),true,false); }
            if (Race->Phase==ARace::EPhase::Lights)
            {
                for (int32 I=0; I<5; ++I) Creep = FMath::Max(Creep,FVector::Dist(Held[I],Spot(I)));
                return false;
            }
            Test.TestTrue(TEXT("Lights hold the cars"),Creep<12);
            World->GetWorldSettings()->SetTimeDilation(Drawn ? 1.f : 4.f);
            Started = Now;
            Stage = 3;
            return false;
        case 3:
            return Follow(*World,*Race,Now,Drawn);
        case 4:
        {
            // Run into the back of a standing rival.
            World->GetWorldSettings()->SetTimeDilation(1.f);
            Race->Demonstration = false;
            for (auto& Entrant : Race->Entrants) Entrant.Car->Pilot = {};
            Test.TestTrue(TEXT("Collision pushed the parked rival"),FVector::Dist2D(Spot(2),Held[2])>40);
            Test.TestTrue(TEXT("Cars did not pass through each other"),FVector::Dist2D(Spot(2),Spot(0))>380);
            Test.AddInfo(FString::Printf(TEXT("Hit at 40 km/h: rival moved %.1f m, %.1f m between centres"),
                FVector::Dist2D(Spot(2),Held[2])/100,FVector::Dist2D(Spot(2),Spot(0))/100));
            // Off along the access road, as if driven.
            Race->Entrants[0].Car->PlaceAt(FTransform(FRotator(0,180,0),FVector(11240,597894,60)));
            Next = Now+.5;
            Stage = 5;
            return false;
        }
        case 5:
            Test.TestTrue(TEXT("Driving away removes the race and the rivals"),!Race && Cars()==1);
            if (Drawn) FScreenshotRequest::RequestScreenshot(TEXT("RaceLeft.png"),true,false);
            Next = Now+1;
            Stage = 6;
            return false;
        case 6:
            if (auto* Car = Cast<ASkyline>(PC->GetPawn())) Game->StartRace(*Car);
            Next = Now+1.5;
            Stage = 7;
            return false;
        case 7:
            Test.TestTrue(TEXT("A new race can start"),Race && Cars()==5);
            Tap(EKeys::Tab);
            Next = Now+.5;
            Stage = 8;
            return false;
        default:
            Test.TestTrue(TEXT("Getting out ends the race"),!Race && Cars()==1 && !PC->GetPawn()->IsA<ASkyline>());
            return true;
        }
    }

private:
    bool Follow(UWorld& World,ARace& Race,double Now,bool Drawn)
    {
        const auto& Track = World.GetAuthGameMode<ASimGameMode>()->Track;
        bool Done = true;
        for (int32 I=0; I<5; ++I)
        {
            const auto& Me = Race.Entrants[I];
            const auto Place = Track.Locate(Me.Car->GetActorLocation());
            if (Me.Finish<=0)
            {
                Done = false;
                Widest[I] = FMath::Max(Widest[I],FMath::Abs(Place.Lateral)-Place.Half);
                Top[I] = FMath::Max(Top[I],Me.Car->GetVelocity().Size()*.036);
            }
            for (int32 J=0; J<I; ++J)
            {
                const FVector Gap = Me.Car->GetActorTransform().InverseTransformPosition(Race.Entrants[J].Car->GetActorLocation());
                const bool Touch = FMath::Abs(Gap.X)<455 && FMath::Abs(Gap.Y)<178 && FMath::Abs(Gap.Z)<100;
                if (Touch && !Touching[I][J]) ++Contacts;
                Touching[I][J] = Touch;
            }
        }
        const int32 Leader = Race.Order[0];
        if (Leader!=LastLeader) { ++LeadChanges; LastLeader = Leader; }
        const int32 Mine = Race.Position(0);
        if (Mine!=LastMine) { ++Swaps; LastMine = Mine; }
        if (Now>NextNote)
        {
            NextNote = Now+10;
            FString Row;
            for (int32 I : Race.Order) Row += FString::Printf(TEXT("  %s %.0f m %.0f km/h %+.1f"),*Race.Entrants[I].Name.Left(3),
                Race.Entrants[I].Progress,Race.Entrants[I].Car->GetVelocity().Size()*.036,Track.Locate(Race.Entrants[I].Car->GetActorLocation()).Lateral/100);
            UE_LOG(LogTemp,Display,TEXT("Race note %.0f s:%s"),Now-Started,*Row);
            auto* Drive = CastChecked<UR34Movement>(ToRawPtr(Race.Entrants[1].Car->Drive));
            const auto F = Drive->TireState(0), R = Drive->TireState(3);
            const auto B = Drive->BrakeState(0);
            UE_LOG(LogTemp,Display,TEXT("Race tyres: grip %.2f %.2f, tread %.0f %.0f C, carcass %.0f %.0f C, depth %.2f mm, disc %.0f C, pedal %.2f, fluid %.0f C, frame %.0f ms"),
                F.Friction,R.Friction,Tire::SurfaceTemp(F.State),Tire::SurfaceTemp(R.State),F.State.Carcass,R.State.Carcass,Tire::Depth(F.State),B.Surface,Brake::Effectiveness(B),B.Fluid,World.GetDeltaSeconds()*1000);
        }
        if (Drawn && Shots<8 && Now-Started>(Shots==1 ? 2 : Shots==2 ? 6 : Shots==3 ? 14 : (Shots-3)*20))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Race%d.png"),Shots++),true,false);
        if (Now-Started>700)
        {
            Test.AddError(TEXT("The race did not finish"));
            return true;
        }
        if (!Done) return false;
        if (Drawn && !Results) { Results = true; FScreenshotRequest::RequestScreenshot(TEXT("RaceResults.png"),true,false); Next = Now+1; return false; }

        double Earlier = 0;
        for (int32 I : Race.Order)
        {
            const auto& Me = Race.Entrants[I];
            FString Laps;
            double Sum = 0;
            for (double Lap : Me.Laps) { Laps += TEXT(" ")+FRaceTrack::Clock(Lap); Sum += Lap; }
            Test.AddInfo(FString::Printf(TEXT("Race result %s %s, laps%s, top %.0f km/h, %.0f cm over the edge, %d rescues"),
                *Me.Name,*FRaceTrack::Clock(Me.Finish),*Laps,Top[I],Widest[I],Me.Rescues));
            Test.TestEqual(TEXT("Every lap was timed"),Me.Laps.Num(),Race.LapCount);
            Test.TestTrue(TEXT("Laps add up to the race time"),FMath::IsNearlyEqual(Sum,Me.Finish,.01));
            Test.TestTrue(TEXT("Lap times are believable"),FMath::Min(Me.Laps)>75 && FMath::Max(Me.Laps)<170);
            Test.TestTrue(TEXT("Order follows the finish times"),Me.Finish>Earlier);
            Test.TestTrue(TEXT("Kept to the road almost without help"),Me.Rescues<=1);
            Earlier = Me.Finish;
        }
        Test.TestTrue(TEXT("Race is over with a winner"),Race.Phase==ARace::EPhase::Over && Race.Winner().Finish>0);
        Test.AddInfo(FString::Printf(TEXT("Race: %d contacts, %d changes of lead, player changed place %d times"),Contacts,LeadChanges-1,Swaps-1));
        // Set up the collision: a held rival with the player behind it at 40 km/h.
        Race.Demonstration = false;
        Race.Entrants[0].Car->Pilot = {};
        auto* Rival = Race.Entrants[2].Car.Get();
        const FTransform There = Track.Pose(1900,0,62), Here = Track.Pose(1890,0,62);
        for (int32 I : {1,3,4}) { Race.Entrants[I].Car->PlaceAt(Track.Pose(600+I*20,0,62)); Race.Entrants[I].Car->Held = true; }
        Rival->PlaceAt(There);
        Rival->Held = true;
        Held[2] = Rival->GetActorLocation();
        Race.Entrants[0].Car->PlaceAt(Here);
        CastChecked<UBoxComponent>(Race.Entrants[0].Car->GetRootComponent())->SetPhysicsLinearVelocity(Here.GetUnitAxis(EAxis::X)*1111);
        World.GetWorldSettings()->SetTimeDilation(1.f);
        Next = Now+2.5;
        Stage = 4;
        return false;
    }

    FAutomationTestBase& Test;
    FVector Held[5];
    double Next = 0, Started = 0, NextNote = 0, Creep = 0;
    double Widest[5] = {-1e9,-1e9,-1e9,-1e9,-1e9}, Top[5] = {};
    bool Touching[5][5] = {}, Results = false;
    int32 Stage = 0, Shots = 0, Contacts = 0, LeadChanges = 0, LastLeader = -1, Swaps = 0, LastMine = -1;
};

bool FRaceTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FRaceSequence(*this));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeekendTest,"Simulation.Race.Weekend",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// Qualifying, then a race on soft tyres with a stop, all driven by the computer, and a stop worked with the keys.
class FWeekendSequence final : public IAutomationLatentCommand
{
public:
    explicit FWeekendSequence(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        auto* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        auto* Game = World ? World->GetAuthGameMode<ASimGameMode>() : nullptr;
        if (!Test.TestTrue(TEXT("Start with --race"),PC && Game && Game->Race)) return true;
        ARace& Race = *Game->Race;
        const double Now = World->GetTimeSeconds();
        if (Now<Next) return false;
        auto Tap = [PC](FKey Key)
        {
            for (EInputEvent Event : {IE_Pressed,IE_Released})
                PC->InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),Key,Event,
                    Event==IE_Pressed ? 1.f : 0.f,false,FPlatformTime::Cycles64()));
        };
        switch (Stage)
        {
        case 0:
        {
            auto& S = FSimSettings::Get();
            Kept = S;
            S.RaceLaps = 3; S.Qualifying = 1; S.PitStop = true; S.RaceUse = 3; S.Rivals = 3; S.Tyres = Tire::Soft;
            Game->Weather.Mode = FSimWeather::Clear;
            Tap(EKeys::F9);
            Next = Now+1;
            Stage = 1;
            return false;
        }
        case 1:
            Test.TestTrue(TEXT("It begins with qualifying"),Race.Phase==ARace::EPhase::Qualifying && Race.Entrants.Num()==5);
            for (const auto& Me : Race.Entrants) Test.TestEqual(TEXT("Everybody is on soft tyres"),Me.Car->Setup.Compound,int32(Tire::Soft));
            Race.Demonstration = true;
            World->GetWorldSettings()->SetTimeDilation(FApp::CanEverRender() ? 1.f : 4.f);
            Started = Now;
            Stage = 2;
            return false;
        case 2:
            if (Race.Phase==ARace::EPhase::Qualifying)
            {
                if (Now-Started<400) return false;
                Test.AddError(TEXT("Qualifying did not end"));
                return Finish(*World);
            }
        {
            double Last = 0;
            for (int32 I : Race.Order)
            {
                const auto& Me = Race.Entrants[I];
                Test.AddInfo(FString::Printf(TEXT("Qualifying %s %s"),*Me.Name,*FRaceTrack::Clock(Me.Quick)));
                Test.TestTrue(TEXT("The grid follows the times"),Me.Quick>=Last && Me.Quick>75);
                Last = Me.Quick;
            }
            Started = Now;
            Stage = 3;
            return false;
        }
        case 3:
        {
            bool Done = true;
            for (int32 I=0; I<5; ++I)
            {
                const auto& Me = Race.Entrants[I];
                Done &= Me.Finish>0;
                if (Me.InLane && Game->Track.InPit(Me.Car->GetActorLocation()).Along>26) Lane[I] = FMath::Max(Lane[I],Me.Car->GetVelocity().Size()*.01);
            }
            if (!Done && Now-Started<700) return false;
            Test.TestTrue(TEXT("The race ended"),Done);
            for (int32 I : Race.Order)
            {
                const auto& Me = Race.Entrants[I];
                FString Laps;
                for (double Lap : Me.Laps) Laps += TEXT(" ")+FRaceTrack::Clock(Lap);
                float Tread = 8;
                for (int32 W=0; W<4; ++W) Tread = FMath::Min(Tread,Tire::Depth(CastChecked<UR34Movement>(ToRawPtr(Me.Car->Drive))->TireState(W).State));
                Test.AddInfo(FString::Printf(TEXT("Race %s %s, laps%s, %d stops, %.0f s penalty, %d rescues, %.0f km/h in the lane, tread %.1f mm, %.0f L"),
                    *Me.Name,*FRaceTrack::Clock(Me.Finish),*Laps,Me.Stops,Me.Penalty,Me.Rescues,Lane[I]*3.6,Tread,Me.Car->Systems.Fuel));
                Test.TestTrue(TEXT("One stop each, within the limit"),Me.Stops==1 && Me.Penalty==0 && Lane[I]<18.5);
                Test.TestTrue(TEXT("Kept to the road almost without help"),Me.Rescues<=1);
            }
            // The player's own stop in a new race, with the keys.
            World->GetWorldSettings()->SetTimeDilation(1.f);
            FSimSettings::Get().Qualifying = 0;
            Tap(EKeys::F9);
            Stage = 4;
            Next = Now+1;
            return false;
        }
        case 4:
            if (Race.Phase==ARace::EPhase::Lights) return false;
            Race.Entrants[0].Car->Systems.Fuel = 20;
            Race.Entrants[0].Car->PlaceAt(Game->Track.PitPose(Race.Box(0),0,62));
            Stage = 5;
            Next = Now+1.5;
            return false;
        case 5:
            Test.TestTrue(TEXT("Standing in the pits brings up the choices"),Race.Entrants[0].InLane && Race.Entrants[0].Pitting && Race.AskTyres==Tire::Soft);
            Tap(EKeys::Right);
            Stage = 6; Next = Now+.2;
            return false;
        case 6: Tap(EKeys::Down); Stage = 7; Next = Now+.2; return false;
        case 7: Tap(EKeys::Right); Stage = 8; Next = Now+.2; return false;
        case 8:
            Test.TestTrue(TEXT("The arrows change them"),Race.AskTyres==Tire::Medium && Race.AskFuel==5);
            Tap(EKeys::Enter);
            Stage = 9; Next = Now+3;
            return false;
        case 9:
            Test.TestTrue(TEXT("The car is held while they work"),Race.Entrants[0].Car->Held && Race.Entrants[0].Service>0);
            Stage = 10; Next = Now+8.5;
            return false;
        default:
        {
            const auto& Me = Race.Entrants[0];
            const auto T = CastChecked<UR34Movement>(ToRawPtr(Me.Car->Drive))->TireState(0).State;
            Test.TestTrue(TEXT("Off again on new medium tyres with more fuel"),!Me.Car->Held && Me.Stops==1 && T.Compound==Tire::Medium &&
                Tire::Depth(T)>7.9f && FMath::Abs(Me.Car->Systems.Fuel-25)<.5f);
            return Finish(*World);
        }
        }
    }
private:
    bool Finish(UWorld& World)
    {
        World.GetWorldSettings()->SetTimeDilation(1.f);
        FSimSettings::Get() = Kept;
        return true;
    }
    FAutomationTestBase& Test;
    FSimSettings Kept;
    int32 Stage = 0;
    double Next = 0, Started = 0, Lane[5] = {};
};

bool FWeekendTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FWeekendSequence(*this));
    return true;
}
#endif
