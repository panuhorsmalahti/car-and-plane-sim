#if WITH_DEV_AUTOMATION_TESTS
#include "Helsinki.h"
#include "SimGameMode.h"
#include "Skyline.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMarksTest,"Simulation.Drive.Marks",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// Slides sideways on grass, across the runway and on grass again.
class FMarksSequence final : public IAutomationLatentCommand
{
public:
    explicit FMarksSequence(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        auto* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        auto* Car = PC ? Cast<ASkyline>(PC->GetPawn()) : nullptr;
        if (!Test.TestNotNull(TEXT("Start with --drive"),Car)) return true;
        const double Now = World->GetTimeSeconds();
        if (Now<Next) return false;
        const FVector2D Spots[] = {{250000,Helsinki::Runway+8000},{250000,Helsinki::Runway-1000},{250000,Helsinki::Runway+8000}};
        auto* Chassis = CastChecked<UBoxComponent>(Car->GetRootComponent());
        const int32 Spot = Stage/3;
        switch (Stage++%3)
        {
        case 0:
            Car->PlaceAt(FTransform(FRotator::ZeroRotator,FVector(Spots[Spot],62)));
            Next = Now+1;
            break;
        case 1:
            Before = Car->SkidMarkCount();
            Chassis->SetPhysicsLinearVelocity(FVector(300,1500,0));
            Next = Now+2.5;
            break;
        case 2:
        {
            const bool Hard = Spot==1;
            const int32 Laid = Car->SkidMarkCount()-Before;
            const auto& Map = World->GetAuthGameMode<ASimGameMode>()->Map;
            const FVector2D At(Car->GetActorLocation());
            const double Slid = FVector2D::Distance(At,Spots[Spot]);
            Test.AddInfo(FString::Printf(TEXT("%s: slid %.1f m sideways, %d marks"),Hard ? TEXT("Runway") : TEXT("Grass"),Slid/100,Laid));
            Test.TestTrue(TEXT("The car slid"),Slid>400);
            Test.TestTrue(TEXT("Still on the same ground"),Map.Paved(At)==Hard && Map.Paved(Spots[Spot])==Hard);
            if (Hard) Test.TestTrue(TEXT("Tarmac takes marks"),Laid>12);
            else Test.TestEqual(TEXT("Grass takes none"),Laid,0);
            if (Hard && FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("MarksRunway.png"),false,false);
            Next = Now+.5;
            break;
        }
        }
        return Stage==9;
    }
private:
    FAutomationTestBase& Test;
    int32 Stage = 0, Before = 0;
    double Next = 3;
};

bool FMarksTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FMarksSequence(*this));
    return true;
}
#endif
