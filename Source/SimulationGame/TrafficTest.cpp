#if WITH_DEV_AUTOMATION_TESTS
#include "HelsinkiTraffic.h"
#include "Helsinki.h"
#include "SimGameMode.h"
#include "Walker.h"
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
            for (int I=0; I<T->Cars.Num(); ++I)
            {
                auto& Car = T->Cars[I];
                Car.Distance = T->Wrap(T->Airport-9400+I*T->Arc.Last()/T->Cars.Num());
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
            Test.TestEqual(TEXT("Two background aircraft"),T->Flights.Num(),2);
            // Watch the first arrival from beside the runway.
            Walker->SetActorLocation({30000,Helsinki::Runway-8200,98});
            PC->SetControlRotation(FRotator(2,90,0));
            T->Flights[0].Distance = 5660;
            T->Flights[0].Height = 5.4;
            T->Flights[0].Abort = false;
            Next = Now+.52;
            break;
        case 5:
            Test.TestTrue(TEXT("Clear runway allows touch and go"),
                !T->Flights[0].Abort && T->Flights[0].Height<4);
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("Arrival.png"),false,false);
            Next = Now+.4;
            break;
        case 6:
            T->Flights[0].Distance = 4650;
            T->Flights[0].Height = 58;
            Walker->SetActorLocation({20000,Helsinki::Runway,98});
            Next = Now+1;
            break;
        case 7:
            Test.TestTrue(TEXT("Occupied runway triggers climb"),T->Flights[0].Abort && T->Flights[0].Height>62);
            Walker->SetActorLocation({20000,Helsinki::Runway-8200,98});
            Next = Now+.7;
            break;
        case 8:
            Test.TestTrue(TEXT("Go-around remains committed"),T->Flights[0].Abort && T->Flights[0].Height>67);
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

bool FTrafficTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FTrafficSequence(*this));
    return true;
}
#endif
