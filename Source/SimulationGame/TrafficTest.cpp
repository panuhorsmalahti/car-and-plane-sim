#if WITH_DEV_AUTOMATION_TESTS
#include "HelsinkiTraffic.h"
#include "Helsinki.h"
#include "Land.h"
#include "SimGameMode.h"
#include "Walker.h"
#include "Airliner.h"
#include "EngineUtils.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTrafficTest,"Simulation.Helsinki.Traffic",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

class FTrafficSequence final : public IAutomationLatentCommand
{
public:
    explicit FTrafficSequence(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        auto* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        auto* Walker = PC ? Cast<AWalker>(PC->GetPawn()) : nullptr;
        if (!Test.TestNotNull(TEXT("Traffic test starts on foot"),Walker)) return true;
        const double Now = World->GetTimeSeconds();
        if (Now<Next) return false;
        auto* T = World->GetAuthGameMode<ASimGameMode>()->Traffic.Get();
        if (!Test.TestNotNull(TEXT("Traffic manager"),T)) return true;
        auto& Lead = T->Cars[0];
        switch (Stage++)
        {
        case 0:
        {
            InitialWork = T->UpdateCount();
            InitialFrame = GFrameCounter;
            Test.TestTrue(TEXT("Airport bound lane on right"),T->Point(T->Airport-4000).Y>Helsinki::Parking);
            Test.TestTrue(TEXT("Home bound lane on right"),T->Point(T->Airport+4000).Y<Helsinki::Parking);
            Test.TestTrue(TEXT("Route seam"),T->Point(-1).Equals(T->Point(T->Arc.Last()-1),.01));
            // Start the fleet at fixed intervals regardless of editor startup time.
            for (int I=0; I<T->Loop; ++I)
            {
                auto& Car = T->Cars[I];
                Car.Distance = T->Wrap(T->Airport-9400+I*T->Arc.Last()/T->Loop);
                Car.Speed = 500;
                T->Place(Car);
            }
            Walker->SetActorLocation(T->Point(T->Airport-7200)+FVector(0,0,30));
            PC->SetControlRotation(FRotator(0,180,0));
            Next = Now+5;
            break;
        }
        case 1:
            Test.TestTrue(TEXT("Distant traffic advances within update budget"),
                T->UpdateCount()-InitialWork>=1500 && T->UpdateCount()-InitialWork<=1900+3*(GFrameCounter-InitialFrame));
            Test.TestTrue(TEXT("Stops before walker"),Lead.Speed<1 &&
                FMath::IsWithinInclusive(FVector::Dist2D(T->CarPosition(0),Walker->GetActorLocation()),400.,850.));
            Stopped = Lead.Distance;
            Walker->SetActorLocation({-4500,Helsinki::Parking+650,100});
            PC->SetControlRotation(FRotator(-7,190,0));
            Next = Now+1.6;
            break;
        case 2:
            Test.TestTrue(TEXT("Resumes when clear"),Lead.Distance>Stopped+100);
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("Traffic.png"),false,false);
            Test.TestEqual(TEXT("Residents and passengers"),T->People.Num(),7);
            T->People[0].A = {-3000,Helsinki::Parking-1380,89};
            T->People[0].B = {-3000,Helsinki::Parking+1280,89};
            T->People[0].Distance = 670;
            T->People[0].Body->SetWorldLocation({-3000,Helsinki::Parking-710,89});
            Lead.Distance = T->Airport-3900;
            Lead.Speed = 500;
            T->Place(Lead);
            Walker->SetActorLocation({-4100,Helsinki::Parking-670,97});
            PC->SetControlRotation(FRotator(-6,29,0));
            Next = Now+4.5;
            break;
        case 3:
            Test.TestTrue(TEXT("Car yields to crossing passenger"),Lead.Speed<1 &&
                T->CarPosition(0).X<Helsinki::Crosswalk-350);
            Test.TestTrue(TEXT("Passenger walking across"),T->People[0].Distance>1100);
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("Crossing.png"),false,false);
            Next = Now+9;
            break;
        case 4:
            Test.TestTrue(TEXT("Car passes after pedestrian clears"),T->CarPosition(0).X>Helsinki::Crosswalk);
            Test.TestEqual(TEXT("Four airliners"),T->Flights.Num(),4);
            // Watch the first arrival from beside the runway.
            Walker->SetActorLocation({30000,Helsinki::Runway-8200,98});
            PC->SetControlRotation(FRotator(2,90,0));
            T->Approach(T->Flights[0],60);
            T->Flights[0].Cleared = true;
            Next = Now+1.5;
            break;
        case 5:
            Test.TestTrue(TEXT("Clear runway allows a landing"),!T->Flights[0].Missed && T->Flights[0].Height<4.5);
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("Arrival.png"),false,false);
            Next = Now+.4;
            break;
        case 6:
            T->Approach(T->Flights[0],1300);
            Walker->SetActorLocation({20000,Helsinki::Runway,98});
            Next = Now+1;
            break;
        case 7:
            Test.TestTrue(TEXT("Occupied runway triggers climb"),T->Flights[0].Missed && T->Flights[0].Height>72);
            Walker->SetActorLocation({20000,Helsinki::Runway-8200,98});
            Next = Now+.7;
            break;
        case 8:
            Test.TestTrue(TEXT("Go-around remains committed"),T->Flights[0].Missed && T->Flights[0].Height>78);
            return true;
        default:
            return true;
        }
        return false;
    }
private:
    FAutomationTestBase& Test;
    uint64 InitialWork = 0, InitialFrame = 0;
    int Stage = 0;
    double Next = 0, Stopped = 0;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTowerTest,"Simulation.Helsinki.Tower",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// An hour of flights in a few seconds: they land, taxi, park, leave and never come near each other.
bool FTowerTest::RunTest(const FString& Parameters)
{
    auto* World = GEngine->GetCurrentPlayWorld();
    auto* Game = World ? World->GetAuthGameMode<ASimGameMode>() : nullptr;
    auto* T = Game ? Game->Traffic.Get() : nullptr;
    if (!TestNotNull(TEXT("Traffic"),T)) return false;
    int32 Landings = 0, Takeoffs = 0, Gates = 0, Shared = 0;
    double Closest = 1e30, Wings = 1e30, Hardest = 0;
    FString Where;
    using F = AHelsinkiTraffic::FFlight;
    TArray<double> Heights;
    TArray<int32> Phases;
    for (const F& Flight : T->Flights) { Heights.Add(Flight.Height); Phases.Add(Flight.Phase); }
    constexpr double Tick = .1;
    for (double Time=0; Time<3600; Time+=Tick)
    {
        T->Fly(Tick,Game->Weather,{});
        int32 On = 0;
        for (int32 I=0; I<T->Flights.Num(); ++I)
        {
            const F& A = T->Flights[I];
            const FVector P = A.Root->GetComponentLocation()/100;
            if (Heights[I]>2.7 && A.Height<=2.7) { ++Landings; Hardest = FMath::Max(Hardest,(Heights[I]-A.Height)/Tick); }
            if (Heights[I]<=2.7 && A.Height>2.7 && A.Phase==F::Out) ++Takeoffs;
            Gates += A.Phase==F::AtGate && Phases[I]!=F::AtGate;
            Heights[I] = A.Height; Phases[I] = A.Phase;
            if (A.Phase==F::Away) continue;
            On += A.Phase!=F::AtGate && FMath::Abs(P.Y-Helsinki::Runway/100)<28 && A.Height<15;
            for (int32 J=0; J<I; ++J)
            {
                const F& B = T->Flights[J];
                if (B.Phase==F::Away) continue;
                const FVector Q = B.Root->GetComponentLocation()/100;
                const double Far = FVector::Dist2D(P,Q);
                if (A.Height>30 && B.Height>30 && FMath::Abs(P.Z-Q.Z)<250) Closest = FMath::Min(Closest,Far);
                if (A.Height<15 && B.Height<15 && Far<Wings) { Wings = Far; Where = FString::Printf(TEXT("UA %d phase %d at %.0f %.0f, UA %d phase %d at %.0f %.0f"),A.Number,A.Phase,P.X,P.Y-6400,B.Number,B.Phase,Q.X,Q.Y-6400); }
            }
        }
        Shared += On>1;
    }
    AddInfo(FString::Printf(TEXT("An hour: %d landings, %d take-offs, %d times at a gate, %d go-arounds, hardest touchdown %.1f m/s; closest in the air %.0f m, on the ground %.0f m (%s), two on the runway for %.0f s"),
        Landings,Takeoffs,Gates,T->GoneAround,Hardest,Closest,Wings,*Where,Shared*Tick));
    for (int32 I=0; I<FMath::Min(14,T->Tower.Calls().Num()); ++I) AddInfo(T->Tower.Calls()[I].Text);
    TestTrue(TEXT("Traffic keeps moving"),Landings>=8 && Takeoffs>=8 && Gates>=8);
    TestTrue(TEXT("Apart in the air"),Closest>2800);
    TestTrue(TEXT("Wings apart on the ground"),Wings>40);
    TestEqual(TEXT("One at a time on the runway"),Shared,0);
    TestTrue(TEXT("Soft landings"),Hardest<2.5 && T->GoneAround==0);
    // Somebody sits on the runway: the next one goes round and lands later.
    T->Approach(T->Flights[0],3000);
    const int32 Before = T->GoneAround;
    const TArray<FVector> Sitter = {FVector(60000,Helsinki::Runway,60)};
    for (double Time=0; Time<60; Time+=Tick) T->Fly(Tick,Game->Weather,Sitter);
    TestTrue(TEXT("Goes round"),T->GoneAround>Before && T->Flights[0].Height>150);
    bool Down = false;
    for (double Time=0; Time<1500 && !Down; Time+=Tick) { T->Fly(Tick,Game->Weather,{}); Down = T->Flights[0].Height<2.7; }
    if (!Down) for (const F& A : T->Flights) AddInfo(FString::Printf(TEXT("UA %d phase %d, %.0f m to touchdown, height %.0f, missed %d, speed %.0f, at %.0f %.0f"),A.Number,A.Phase,A.Touch-A.Distance,A.Height,A.Missed,A.Speed,A.At(A.Distance).X,A.At(A.Distance).Y));
    AddInfo(FString::Printf(TEXT("%d go-arounds since"),T->GoneAround-Before));
    TestTrue(TEXT("Lands the second time"),Down);
    // The player's 737 asks for taxi, then for take-off with one on final, and gets the runway once it is free.
    for (TActorIterator<AAirliner> It(World); It; ++It)
    {
        T->Tower.Clock += 1000;
        T->Tower.Request(**It,*T);
        TestTrue(TEXT("Taxi clearance"),T->Tower.Stage==FTower::EStage::Taxi);
        T->Approach(T->Flights[0],2500);
        T->Tower.Clock += 1000;
        T->Tower.Request(**It,*T);
        TestTrue(TEXT("Held for traffic on final"),T->Tower.Stage==FTower::EStage::Wait);
        for (const auto& Call : T->Tower.Calls().Num()>3 ? TArray<FTower::FCall>(T->Tower.Calls().GetData()+T->Tower.Calls().Num()-4,4) : T->Tower.Calls()) AddInfo(Call.Text);
        break;
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRadioTest,"Simulation.Sound.Radio",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// The tower is heard as well as read, where Windows has an English voice.
class FRadioSequence final : public IAutomationLatentCommand
{
public:
    explicit FRadioSequence(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        if (!Voice.IsValid())
        {
            Voice = TStrongObjectPtr<URadioVoice>(NewObject<URadioVoice>());
            Voice->Speak(TEXT("United 204, wind 240 degrees 6 knots, runway 36, cleared to land"),0);
            Start = FPlatformTime::Seconds();
            return false;
        }
        if (Voice->Speaking() && FPlatformTime::Seconds()-Start<20) return false;
        const double Length = Voice->Waiting()/48000.;
        Test.AddInfo(FString::Printf(TEXT("%.1f s of speech, ready after %.2f s"),Length,FPlatformTime::Seconds()-Start));
        Test.TestTrue(TEXT("Spoken, or no English voice"),Length==0 || (Length>3 && Length<15));
        TArray<uint8> Audio;
        Voice->Gain.Store(1.f);
        double Sum = 0;
        int32 Count = 0;
        while (Voice->Waiting()>0)
        {
            Voice->OnGeneratePCMAudio(Audio,4800);
            for (int32 I=0; I<4800; ++I) Sum += FMath::Square(reinterpret_cast<const int16*>(Audio.GetData())[I]/32768.);
            Count += 4800;
        }
        if (Count) { Test.AddInfo(FString::Printf(TEXT("Level %.3f"),FMath::Sqrt(Sum/Count))); Test.TestTrue(TEXT("Audible"),FMath::Sqrt(Sum/Count)>.02 && FMath::Sqrt(Sum/Count)<.3); }
        return true;
    }
private:
    FAutomationTestBase& Test;
    TStrongObjectPtr<URadioVoice> Voice;
    double Start = 0;
};

bool FRadioTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FRadioSequence(*this));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoadTest,"Simulation.Helsinki.Roads",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// Cars on the real roads in several places: they turn, pass, keep to the ground and out of each other.
bool FRoadTest::RunTest(const FString& Parameters)
{
    auto* World = GEngine->GetCurrentPlayWorld();
    auto* Game = World ? World->GetAuthGameMode<ASimGameMode>() : nullptr;
    auto* T = Game ? Game->Traffic.Get() : nullptr;
    if (!TestNotNull(TEXT("Traffic"),T) || !TestNotNull(TEXT("Roads"),T->Land)) return false;
    const struct { const TCHAR* Name; FVector At; } Places[] = {{TEXT("City"),{-1380000,560000,0}},{TEXT("Suburb"),{-283100,1083500,0}},{TEXT("Motorway"),{-450000,900000,0}},{TEXT("Pakila"),{-670400,510700,0}}};
    int32 Total = 0;
    for (const auto& Place : Places)
    {
        T->Viewer = Place.At;
        T->Viewer.Z = T->Land->Height(FVector2D(Place.At))+200;
        const int32 Turns = T->Turns, Passes = T->Passes;
        int32 Hits = 0, Off = 0, Idle = 0, Moving = 0;
        double Took = 0;
        for (int32 Step=0; Step<2400; ++Step)
        {
            const double Start = FPlatformTime::Seconds();
            T->Roam(.05,0,{});
            Took += FPlatformTime::Seconds()-Start;
            if (Step%20) continue;
            for (int32 I=T->Loop; I<T->Cars.Num(); ++I)
            {
                const auto& A = T->Cars[I];
                if (A.Way<0) continue;
                const FTransform& Pose = A.Body->GetComponentTransform();
                (A.Speed<20 ? Idle : Moving) += 1;
                Off += FMath::Abs(Pose.GetLocation().Z-72-T->Land->Height(FVector2D(Pose.GetLocation())))>250 && !T->Land->Ways()[A.Way].Bridge;
                for (int32 J=T->Loop; J<I; ++J)
                    if (T->Cars[J].Way>=0)
                    {
                        const FVector D = Pose.InverseTransformPosition(T->CarPosition(J));
                        Hits += FMath::Abs(D.X)<400 && FMath::Abs(D.Y)<150 && FMath::Abs(D.Z)<200;
                    }
            }
        }
        AddInfo(FString::Printf(TEXT("%s: %d cars, %d turns, %d passes in two minutes; %d overlaps, %d off the ground, %d%% waiting, %.2f ms a step"),
            Place.Name,T->Abroad(),T->Turns-Turns,T->Passes-Passes,Hits,Off,Idle*100/FMath::Max(1,Idle+Moving),Took*1000/2400));
        TestTrue(FString::Printf(TEXT("%s has traffic"),Place.Name),T->Abroad()>25 && T->Turns-Turns>40);
        TestTrue(FString::Printf(TEXT("%s keeps apart"),Place.Name),Hits<=(Idle+Moving)/150);
        TestTrue(FString::Printf(TEXT("%s flows"),Place.Name),Idle<(Idle+Moving)*.3 && Off<(Idle+Moving)/20);
        Total += T->Passes-Passes;
    }
    TestTrue(TEXT("Cars pass each other"),Total>3);
    // The home road, for ten minutes.
    T->Viewer = T->CarPosition(0);
    const int32 Before = T->Passes;
    int32 Hits = 0;
    for (int32 Step=0; Step<6000; ++Step)
    {
        T->AdvanceCars(.1,0,{});
        for (int32 I=0; I<T->Loop && Step%5==0; ++I)
            for (int32 J=0; J<I; ++J)
            {
                const FVector D = T->Cars[I].Body->GetComponentTransform().InverseTransformPosition(T->CarPosition(J));
                Hits += FMath::Abs(D.X)<400 && FMath::Abs(D.Y)<150;
            }
    }
    AddInfo(FString::Printf(TEXT("Home road: %d passes in ten minutes, %d overlaps"),T->Passes-Before,Hits));
    TestTrue(TEXT("Passing on the home road"),T->Passes-Before>3 && T->Passes-Before<200 && Hits==0);
    return true;
}

bool FTrafficTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FTrafficSequence(*this));
    return true;
}
#endif
