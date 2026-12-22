#if WITH_DEV_AUTOMATION_TESTS
#include "SimGameMode.h"
#include "Skyline.h"
#include "Walker.h"
#include "Helsinki.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLakeTest,"Simulation.Helsinki.Lake",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

class FLakeSequence final : public IAutomationLatentCommand
{
public:
    explicit FLakeSequence(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        auto* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        if (!Test.TestNotNull(TEXT("Local controller"),PC)) return true;
        const double Now = World->GetTimeSeconds();
        if (Stage==1 && FApp::CanEverRender())
        {
            const double Wall = FPlatformTime::Seconds();
            if (Last>0) Frames.Add((Wall-Last)*1000);
            Last = Wall;
        }
        if (Now<Next) return false;
        auto& Lake = World->GetAuthGameMode<ASimGameMode>()->Lake;
        auto* Car = Cast<ASkyline>(PC->GetPawn());
        auto* Person = Cast<AWalker>(PC->GetPawn());
        auto Key = [PC](FKey Button,bool Pressed)
        {
            PC->InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),
                Button,Pressed ? IE_Pressed : IE_Released,Pressed ? 1.f : 0.f,false,FPlatformTime::Cycles64()));
        };
        auto Capture = [](const TCHAR* Name)
        {
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(Name,false,false);
        };
        Next = Now+.7;
        switch (Stage++)
        {
        case 0:
        {
            if (!Test.TestNotNull(TEXT("Start with --lake"),Car)) return true;
            Original = Car;
            Start = Car->GetActorLocation();
            Test.AddInfo(FString::Printf(TEXT("Lake road %.2f km in %d sections"),Lake.LengthKm,Lake.Chunks.Num()));
            Test.TestTrue(TEXT("Closed loop"),Lake.Path[Lake.Junction].Equals(Lake.Path.Last(),.1));
            const FCollisionQueryParams Query(SCENE_QUERY_STAT(LakeSupport),false,Car);
            for (int I=1; I<Lake.Path.Num(); ++I)
            {
                const FVector T = (Lake.Path[I]-Lake.Path[I-1]).GetSafeNormal();
                for (double S : {-220.,220.})
                {
                    const FVector P = Lake.Path[I]+(T^FVector::UpVector)*S;
                    FHitResult Hit;
                    if (!World->LineTraceSingleByChannel(Hit,P+FVector(0,0,50),P-FVector(0,0,50),ECC_Visibility,Query)
                        || FMath::Abs(Hit.ImpactPoint.Z)>1 ||
                        World->OverlapBlockingTestByChannel(P+FVector(0,0,100),T.Rotation().Quaternion(),ECC_Vehicle,
                            FCollisionShape::MakeBox(FVector(250,110,85)),Query))
                    {
                        Test.AddError(TEXT("Blocked or unsupported lane at ")+P.ToString());
                        return true;
                    }
                }
            }
            Key(EKeys::F7,true);
            Key(EKeys::W,true);
            Next = Now+4;
            break;
        }
        case 1:
            Key(EKeys::F7,false);
            Key(EKeys::W,false);
            Key(EKeys::S,true);
            Test.TestTrue(TEXT("Drive toward bay"),Start.X-Original->GetActorLocation().X>1000);
            if (Frames.Num()>0)
            {
                double Total = 0;
                for (double Ms : Frames) Total += Ms;
                Frames.Sort();
                Test.AddInfo(FString::Printf(TEXT("Scene benchmark LakeDrive  %.1f FPS  %.2f ms p95"),
                    1000*Frames.Num()/Total,Frames[FMath::CeilToInt(Frames.Num()*.95)-1]));
            }
            Capture(TEXT("LakeDrive.png"));
            Next = Now+4;
            break;
        case 2:
            Key(EKeys::S,false);
            Key(EKeys::Tab,true);
            break;
        case 3:
            if (!Test.TestNotNull(TEXT("Stopped and exited"),Person)) return true;
            Key(EKeys::Tab,false);
            Parked = Original->GetActorLocation();
            if (FApp::CanEverRender())
                Test.TestTrue(TEXT("Local detail budget"),Lake.Active>0 && Lake.Active<Lake.Chunks.Num()/2);
            Person->SetActorLocation({FLakeRoad::JunctionX-5610,FLakeRoad::Y,100});
            PC->SetControlRotation(FRotator(-7,178,0));
            break;
        case 4:
            Capture(TEXT("LakePier.png"));
            break;
        case 5:
            Person->SetActorLocation({Helsinki::HomeX,Helsinki::HomeY,110});
            Next = Now+1;
            break;
        case 6:
            Test.TestFalse(TEXT("Shore unloaded"),Lake.Chunks[Lake.Junction/FLakeRoad::ChunkSize].Trees.IsValid());
            Person->SetActorLocation(Parked+FVector(0,180,50));
            Next = Now+1;
            break;
        default:
            if (FApp::CanEverRender())
                Test.TestTrue(TEXT("Shore returned"),Lake.Chunks[Lake.Junction/FLakeRoad::ChunkSize].Trees.IsValid());
            Test.TestTrue(TEXT("Same R34 after streaming"),Original.IsValid() && Person &&
                Person->NearbyCar()==Original.Get() && Parked.Equals(Original->GetActorLocation(),5));
            return true;
        }
        return false;
    }
private:
    FAutomationTestBase& Test;
    TWeakObjectPtr<ASkyline> Original;
    FVector Start,Parked;
    int Stage = 0;
    TArray<double> Frames;
    double Next = 0, Last = 0;
};

bool FLakeTest::RunTest(const FString& Parameters)
{
    const FVector Eye(FLakeRoad::JunctionX,FLakeRoad::Y,100);
    for (double Kph : {18.,100.,250.,2000.})
    {
        const double Speed = Kph/.036;
        const FVector Ahead = FLakeRoad::Predict(Eye,FVector(-Speed,0,0));
        TestTrue(TEXT("Lookahead tracks speed and respects cap"),
            FMath::Abs(Eye.X-Ahead.X-FMath::Min(2*Speed,100000.))<1);
    }
    TestTrue(TEXT("Teleport drops stale prediction"),FLakeRoad::Predict(Eye,FVector(200000,0,0))==Eye);
    ADD_LATENT_AUTOMATION_COMMAND(FLakeSequence(*this));
    return true;
}
#endif
