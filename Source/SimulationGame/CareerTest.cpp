#if WITH_DEV_AUTOMATION_TESTS
#include "Career.h"
#include "Airfields.h"
#include "Airliner.h"
#include "CareerJob.h"
#include "Race.h"
#include "SimGameMode.h"
#include "Skyline.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "UnrealClient.h"

// The career with a file of its own: wear that is still there after loading, repairs, and jobs that pay. Each run loads the worlds it needs.
class FCareerSequence final : public IAutomationLatentCommand
{
public:
    enum EWhat { Wear, Drives, Flights };
    FCareerSequence(FAutomationTestBase& InTest,EWhat InWhat) : Test(InTest), What(InWhat) {}
    virtual bool Update() override
    {
        const double Now = FPlatformTime::Seconds();
        if (Now<Next) return false;
        World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        Game = World ? World->GetAuthGameMode<ASimGameMode>() : nullptr;
        if (Now-Born>420) { Test.AddError(FString::Printf(TEXT("Stuck at step %d"),Step)); return true; }
        if (!PC || !Game || !PC->GetPawn() || World==Old.Get() || World->GetTimeSeconds()<2.5) return false;
        Car = Cast<ASkyline>(PC->GetPawn());
        Jet = Cast<AAirliner>(PC->GetPawn());
        Next = Now+.4;
        return What==Wear ? TestWear() : What==Drives ? TestDrives() : TestFlights();
    }

private:
    FCareer& Career() { return FCareer::Get(); }
    void Go(const TCHAR* Id)
    {
        const FJob* Job = FCareer::Find(Id);
        if (!Test.TestNotNull(TEXT("The job exists"),Job)) return;
        Old = World;
        Game->StartGame(FString::Printf(TEXT("%s?Job=%s"),Job->Options,Job->Id));
        ++Step;
    }
    void Picture(const TCHAR* Name) { if (FApp::CanEverRender()) { FScreenshotRequest::RequestScreenshot(Name,true,false); Next = FPlatformTime::Seconds()+1.2; } }

    bool TestWear()
    {
        ACareerJob* Job = Game->Job;
        switch (Step)
        {
        case 0:
            IFileManager::Get().Delete(*FCareer::File());
            Career().Reset();
            Test.TestTrue(TEXT("A licence is needed for paid work"),!Career().Barred(*FCareer::Find(TEXT("parcel"))).IsEmpty() && Career().Barred(*FCareer::Find(TEXT("brake"))).IsEmpty());
            Go(TEXT("roam"));
            return false;
        case 1:
        {
            if (!Test.TestTrue(TEXT("The own car is on the road"),Car && Job && Car->Owned)) return true;
            // A hard knock on the left corner, worn tyres and a half empty tank.
            Car->Damage->Strike(9,1,Car->GetActorTransform().TransformPosition(FVector(215,-55,10)),-Car->GetActorForwardVector(),false,9);
            auto* Movement = CastChecked<UR34Movement>(ToRawPtr(Car->Drive));
            FR34Wear Worn;
            for (auto& Wheel : Worn.Depth) for (float& D : Wheel) D = 3.2f;
            Worn.Pads[0] = 4.5f;
            Movement->FitWorn(Worn);
            Car->Systems.Fuel = 22;
            Car->Systems.Burnt = .2f;
            ++Step;
            return false;
        }
        case 2:
            Dent = Car->Damage->Displaced(FVector(210,-55,10));
            Before = Car->Damage->Record();
            Test.AddInfo(FString::Printf(TEXT("Dent of %.1f cm, %d hits"),Dent,Before.Hits.Num()));
            Test.TestTrue(TEXT("The blow left a dent"),Dent>3 && Before.Hits.Num()>0);
            Job->Keep();
            Test.TestTrue(TEXT("It is saved"),Career().Save() && IFileManager::Get().FileSize(*FCareer::File())>200);
            Career().Reset();
            Career().Load();
            Test.TestTrue(TEXT("The file holds the wear"),FMath::Abs(Career().Car.Tread()-3.2f)<.05f && FMath::Abs(Career().Car.Pads()-4.5f)<.05f && FMath::Abs(Career().Car.Fuel-22)<.2f);
            Go(TEXT("roam"));
            return false;
        case 3:
        {
            Picture(TEXT("Career_Dented.png"));
            const auto After = Car->Damage->Record();
            const double Again = Car->Damage->Displaced(FVector(210,-55,10));
            Test.AddInfo(FString::Printf(TEXT("After loading %.2f cm, before %.2f cm, %d hits"),Again,Dent,After.Hits.Num()));
            Test.TestTrue(TEXT("The dent is back in the next world"),FMath::Abs(Again-Dent)<.1);
            Test.TestTrue(TEXT("So is the rest of the damage"),After.Radiator==Before.Radiator && After.Corners[0].Toe==Before.Corners[0].Toe && After.Blows==Before.Blows && After.Lamps[0]==Before.Lamps[0]);
            const FR34Wear Parts = CastChecked<UR34Movement>(ToRawPtr(Car->Drive))->Wear();
            Test.TestTrue(TEXT("The tyres and pads are as worn as before"),FMath::Abs(Parts.Depth[2][1]-3.2f)<.05f && FMath::Abs(Parts.Pads[0]-4.5f)<.05f && Parts.Pads[1]>10.9f);
            Test.TestTrue(TEXT("Fuel and clutch too"),FMath::Abs(Car->Systems.Fuel-22)<.3f && FMath::Abs(Car->Systems.Burnt-.2f)<.01f);
            ++Step;
            return false;
        }
        case 4:
        {
            Game->OpenCareer();
            Game->Front.Turn(*Game,FMainMenu::Workshop-Game->Front.Page);
            Purse = Career().Money;
            int32 Bill = 0;
            for (int32 I=0; I<Career().Workshop().Num(); ++I)
            {
                // The tank last, to see that one repair does not undo another.
                const auto Offer = Career().Workshop()[I];
                if (Offer.Price<=0 || Offer.Title.StartsWith(TEXT("737"))) continue;
                Bill += Offer.Price;
                Test.AddInfo(FString::Printf(TEXT("%s (%s): %d"),*Offer.Title,*Offer.State,Offer.Price));
                Test.TestTrue(TEXT("The workshop does it"),Career().Buy(Offer));
            }
            Job->Collect();
            Test.TestEqual(TEXT("Every repair is paid for"),Purse-Career().Money,Bill);
            Test.TestTrue(TEXT("Nothing is wrong any more"),Career().Car.Unfit().IsEmpty() && !Car->Damage->Mechanical() && Car->Damage->Displaced(FVector(210,-55,10))<.01 && Car->Systems.Fuel==65);
            Picture(TEXT("Career_Workshop.png"));
            Game->ToggleMenu(); Game->ToggleMenu();
            if (FApp::CanEverRender()) { Game->OpenCareer(); Game->Front.Turn(*Game,FMainMenu::Driving-Game->Front.Page); }
            ++Step;
            return false;
        }
        case 5:
            Picture(TEXT("Career_Driving.png"));
            ++Step;
            return false;
        default:
        {
            // A worn out car has to go to the workshop first.
            for (auto& Wheel : Career().Car.Parts.Depth) Wheel[0] = 1;
            Test.TestFalse(TEXT("Bald tyres keep it off the road"),Career().Barred(*FCareer::Find(TEXT("roam"))).IsEmpty());
            Test.TestTrue(TEXT("But not the customer's car"),Career().Barred(*FCareer::Find(TEXT("shuttle"))).IsEmpty());
            // A broken file is set aside instead of ending the game.
            FFileHelper::SaveStringToFile(TEXT("not a career"),*FCareer::File());
            Test.AddExpectedError(TEXT("The saved career could not be read"),EAutomationExpectedErrorFlags::Contains,1);
            Career().Load();
            Test.TestTrue(TEXT("A broken file starts a new career"),Career().Money==4000 && Career().Done.IsEmpty() && !IFileManager::Get().FileExists(*FCareer::File()));
            return true;
        }
        }
    }

    bool TestDrives()
    {
        ACareerJob* Job = Game->Job;
        switch (Step)
        {
        case 0:
            Career().Reset();
            Go(TEXT("brake"));
            return false;
        case 1:
            if (!Test.TestTrue(TEXT("In the school's car"),Car && Job && !Car->Owned)) return true;
            Next = 0;
            if (Job->Over()) { ++Step; Picture(TEXT("Career_Result.png")); return false; }
            Car->Pilot.On = true;
            Car->Pilot.Throttle = Car->GetVelocity().Size()<3050 && !Braked;
            Braked |= Car->GetVelocity().Size()>=3050;
            Car->Pilot.Brake = Braked;
            // Up the gears as a driver would.
            if (!Braked && Car->Drive->GetEngineRotationSpeed()>7000 && World->GetTimeSeconds()-Shifted>.6) { Shifted = World->GetTimeSeconds(); Car->Drive->SetTargetGear(Car->Drive->GetCurrentGear()+1,true); }
            if (Braked && !Pictured) { Pictured = true; Picture(TEXT("Career_Brake.png")); }
            if (!Job->Over()) return false;
            Test.AddInfo(TEXT("Emergency stop: ")+Job->Result);
            Test.TestTrue(TEXT("The first exam is passed"),Job->Phase==ACareerJob::EPhase::Done && Career().Passed(*Job->Job) && Career().Licence(false)==0);
            return false;
        case 2: Go(TEXT("shuttle")); return false;
        case 3:
            if (!Test.TestTrue(TEXT("From home, with a place to go"),Job && Job->Target() && FVector::Dist2D(Car->GetActorLocation(),Job->Job->From)<500)) return true;
            Purse = Career().Money;
            Car->Damage->Latest = 5.5f;
            Car->Pilot.On = true;
            Picture(TEXT("Career_Shuttle.png"));
            ++Step;
            return false;
        case 4:
            Car->PlaceAt(FTransform(FRotator(0,90,0),Job->Job->To+FVector(500,0,75)));
            Car->Pilot = {true,.6f,0,0};
            ++Step;
            return false;
        case 5: Car->Pilot = {true,0,1,0}; ++Step; Next = FPlatformTime::Seconds()+2; return false;
        case 6:
            Test.AddInfo(FString::Printf(TEXT("Shuttle: %s, %d euros"),*Job->Result,Job->Pay));
            Test.TestTrue(TEXT("Delivered, and paid less for the dents"),Job->Phase==ACareerJob::EPhase::Done && Job->Pay>120 && Job->Pay<250 && Career().Money==Purse+Job->Pay);
            for (const TCHAR* Id : {TEXT("lap1")}) ++Career().Done.FindOrAdd(Id).Times;
            Test.TestEqual(TEXT("Both exams make the club licence"),Career().Licence(false),1);
            Career().Car.Parts.Depth[0][0] = 5;
            Go(TEXT("club"));
            return false;
        case 7:
        {
            ARace* Race = Game->Race;
            if (!Test.TestTrue(TEXT("The race starts under the job's rules"),Race && Job && Race->LapCount==3 && Race->Level==0 && Race->QualifyingLaps==0 && Car->Owned)) return true;
            Test.TestTrue(TEXT("In the own car, as it was"),FMath::Abs(CastChecked<UR34Movement>(ToRawPtr(Car->Drive))->Wear().Depth[0][0]-5)<.05f);
            Purse = Career().Money;
            // Second, as if it had been driven.
            for (int32 I=0; I<5; ++I) Race->Entrants[I].Finish = 380+I*2, Race->Entrants[I].Laps = {125,126,128};
            Race->Order = {1,0,2,3,4};
            Race->Entrants[1].Finish = 370;
            Race->Phase = ARace::EPhase::Over;
            ++Step;
            return false;
        }
        case 8:
            Test.AddInfo(FString::Printf(TEXT("Club race: %s, %d euros"),*Job->Result,Job->Pay));
            Test.TestTrue(TEXT("Second place pays and counts"),Job->Phase==ACareerJob::EPhase::Done && Job->Pay==1500 && Career().Money==Purse+1500 && Career().Races==1);
            Picture(TEXT("Career_Race.png"));
            ++Step;
            return false;
        default:
            Game->OpenCareer();
            Test.TestTrue(TEXT("Back to the career menu"),Game->Front.Screen==FMainMenu::EScreen::Career && World->IsPaused());
            return true;
        }
    }

    bool TestFlights()
    {
        ACareerJob* Job = Game->Job;
        auto Fly = [&](double Most) { for (double T=0; T<Most && !Job->Over(); T+=.1) { Jet->Tick(.1f); Job->Tick(.1f); if (Steer()) return; } };
        switch (Step)
        {
        case 0:
            Career().Reset();
            Go(TEXT("climb"));
            return false;
        case 1:
            if (!Test.TestTrue(TEXT("On the runway with a job"),Jet && Job)) return true;
            Next = 0;
            Fly(5);
            if (Clock>30 && !Pictured) { Pictured = true; Picture(TEXT("Career_Climb.png")); }
            if (!Job->Over()) return false;
            Test.AddInfo(TEXT("Climb: ")+Job->Result);
            Test.TestTrue(TEXT("The climb is passed"),Job->Phase==ACareerJob::EPhase::Done);
            Clock = 0;
            Go(TEXT("engine"));
            return false;
        case 2:
            Next = 0;
            Fly(5);
            if (Job->Over() || Clock>120) { Test.AddError(TEXT("No engine failure: ")+Job->Result); return true; }
            if (!Jet->Burning[1]) return false;
            Test.TestTrue(TEXT("The right engine burns above 400 ft"),Jet->Readings().aboveGround>115 && Jet->Readings().aboveGround<260);
            Career().Jet.Brakes = .2f;
            Purse = Career().Money;
            Wear0 = Career().Jet;
            Go(TEXT("tampere"));
            return false;
        case 3:
            // The crew flies this one, as T asks it to. Half the pay.
            Next = 0;
            if (!Begun) { Begun = true; Jet->ToggleCircuit(); }
            for (int32 I=0; I<40 && !Job->Over(); ++I)
            {
                Jet->Accelerated = Jet->Hurries();
                Jet->Tick(.25f);
                Job->Tick(.25f);
            }
            if (!Job->Over()) return false;
            Test.AddInfo(FString::Printf(TEXT("%.0f m along at %.1f kt, crew %d, throttle %.2f, brake %.1f"),EndOf(TEXT("EFTP"))->Along(Jet->State.north,Jet->State.east),Jet->State.groundKnots,Jet->Crewed,Jet->Controls.throttle,Jet->Controls.brake));
            Test.AddInfo(FString::Printf(TEXT("Tampere: %s, %d euros, touchdown %.0f fpm %.0f m past the threshold"),*Job->Result,Job->Pay,Job->Sink,Job->Past));
            Test.TestTrue(TEXT("Paid half for a soft landing"),Job->Phase==ACareerJob::EPhase::Done && Job->Pay>=2500 && Job->Pay<=3750 && Career().Money==Purse+Job->Pay);
            Test.TestTrue(TEXT("The landing wore tyres and brakes"),Career().Jet.Tyres>Wear0.Tyres && Career().Jet.Brakes>Wear0.Brakes && Career().Jet.Landings==Wear0.Landings+1 && Career().Jet.Hours>Wear0.Hours && !Career().Jet.Inspect);
            Career().Jet.Inspect = true;
            Test.TestTrue(TEXT("A hard landing would ground it"),!Career().Jet.Unfit().IsEmpty());
            return true;
        }
        return true;
    }

    // Straight ahead with nothing but throttle, rotation, gear and flaps.
    bool Steer()
    {
        const auto& S = Jet->Readings();
        Clock += .1;
        Jet->Controls.throttle = S.knots>215 && !S.onGround ? .75 : 1;
        if (S.knots>145) Jet->PitchTarget = S.knots<190 ? 11 : 14;
        if (!S.onGround && S.aboveGround>20) Jet->Controls.gear = 0;
        if (S.knots>200) Jet->Controls.flaps = 0;
        return Jet->Burning[1];
    }

    FAutomationTestBase& Test;
    EWhat What;
    TWeakObjectPtr<UWorld> Old;
    UWorld* World = nullptr;
    ASimGameMode* Game = nullptr;
    ASkyline* Car = nullptr;
    AAirliner* Jet = nullptr;
    double Born = FPlatformTime::Seconds(), Next = 0, Dent = 0, Shifted = 0, Clock = 0;
    int32 Step = 0, Purse = 0;
    bool Braked = false, Pictured = false, Begun = false;
    UCarDamage::FRecord Before;
    FJetWear Wear0;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCareerWearTest,"Simulation.Career.Wear",EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FCareerWearTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FCareerSequence(*this,FCareerSequence::Wear));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCareerDrivesTest,"Simulation.Career.Drives",EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FCareerDrivesTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FCareerSequence(*this,FCareerSequence::Drives));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCareerFlightsTest,"Simulation.Career.Flights",EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FCareerFlightsTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FCareerSequence(*this,FCareerSequence::Flights));
    return true;
}
#endif
