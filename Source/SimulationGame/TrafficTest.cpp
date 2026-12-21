#if WITH_DEV_AUTOMATION_TESTS
#include "HelsinkiTraffic.h"
#include "Helsinki.h"
#include "SimGameMode.h"
#include "Walker.h"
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
            Next = Now+.5;
            break;
        default:
            return true;
        }
        return false;
    }
private:
    FAutomationTestBase& Test;
    int Stage = 0;
    double Next = 0, Stopped = 0;
};

bool FTrafficTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FTrafficSequence(*this));
    return true;
}
#endif
