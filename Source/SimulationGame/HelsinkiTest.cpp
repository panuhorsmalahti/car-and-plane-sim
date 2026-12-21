#if WITH_DEV_AUTOMATION_TESTS
#include "Helsinki.h"
#include "HelsinkiTraffic.h"
#include "SimGameMode.h"
#include "Airliner.h"
#include "Walker.h"
#include "UseTarget.h"
#include "Skyline.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHelsinkiTest,"Simulation.Helsinki.RoundTrip",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

class FHelsinkiSequence final : public IAutomationLatentCommand
{
public:
    explicit FHelsinkiSequence(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        using namespace Helsinki;
        auto* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        if (!PC) return false;
        const double Now = World->GetTimeSeconds();
        if (Now<Next) return false;
        auto* Person = Cast<AWalker>(PC->GetPawn());
        auto* Jet = Cast<AAirliner>(PC->GetPawn());
        auto Key = [PC](FKey Button,bool Pressed)
        {
            PC->InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),
                Button,Pressed ? IE_Pressed : IE_Released,Pressed ? 1.f : 0.f,false,FPlatformTime::Cycles64()));
        };
        auto Capture = [](const TCHAR* Name)
        {
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(Name,false,false);
        };
        Next = Now+0.35;
        if (Stage<=5 || Stage==10 || Stage==11)
        {
            if (!Test.TestNotNull(TEXT("Launch Entry?Airport with walker"),Person)) return true;
        }
        else if (Stage!=12 && !Test.TestNotNull(TEXT("Boarded aircraft"),Jet)) return true;

        switch (Stage++)
        {
        case 0:
        {
            Pilot = Person;
            for (TActorIterator<ASkyline> It(World); It; ++It) Car = *It;
            if (!Test.TestNotNull(TEXT("Car at airport"),Car.Get())) return true;
            ParkedCar = Car->GetActorLocation();
            FCollisionQueryParams Query(SCENE_QUERY_STAT(CheckAirportRoad),false,Person);
            auto* Traffic = World->GetAuthGameMode<ASimGameMode>()->Traffic.Get();
            if (!Test.TestNotNull(TEXT("Traffic running"),Traffic)) return true;
            Query.AddIgnoredActor(Traffic); // Check the static roadway independently of moving vehicles.
            Test.TestTrue(TEXT("Both lanes populated"),Traffic->CarCount()>=24);
            FirstCar = Traffic->CarPosition(0);
            auto Check = [&](double X,double Y)
            {
                FHitResult Hit;
                const FVector P(X,Y,0);
                return World->LineTraceSingleByChannel(Hit,P+FVector(0,0,50),P-FVector(0,0,10),ECC_Visibility,Query)
                    && FMath::Abs(Hit.ImpactPoint.Z)<1
                    && !World->OverlapBlockingTestByChannel(P+FVector(0,0,100),FQuat::Identity,ECC_Vehicle,
                        FCollisionShape::MakeBox(FVector(300,300,85)),Query);
            };
            for (double Y=RoadStart; Y<=Bend; Y+=500)
                if (!Test.TestTrue(TEXT("Clear roadway"),Check(RoadX(Y),Y))) return true;
            for (int I=0; I<=30; ++I)
            {
                double A = I*UE_DOUBLE_PI/60;
                if (!Test.TestTrue(TEXT("Clear bend"),Check(West+10000*(1-FMath::Cos(A)),Bend+10000*FMath::Sin(A)))) return true;
            }
            for (int I=-24; I<=0; ++I)
                if (!Test.TestTrue(TEXT("Clear parking access"),Check(I*1000.,Parking))) return true;
            Person->SetActorLocation({RoadX(62000),62000,95});
            PC->SetControlRotation(FRotator(0,90,0));
            break;
        }
        case 1:
            Test.TestTrue(TEXT("Traffic moves along the road"),FVector::Dist(FirstCar,
                World->GetAuthGameMode<ASimGameMode>()->Traffic->CarPosition(0))>50);
            Capture(TEXT("HelsinkiRoad.png"));
            Key(EKeys::F6,true);
            break;
        case 2:
            Key(EKeys::F6,false);
            Person->SetActorLocation({0,Parking-2030,95});
            PC->SetControlRotation(FRotator(11,90,0));
            break;
        case 3:
            Capture(TEXT("Hangar.png"));
            break;
        case 4:
            Person->SetActorLocation({1080,Stand-2660,95});
            PC->SetControlRotation(FRotator(0,90,0));
            if (!Test.TestNotNull(TEXT("Entry switch in reach"),Person->Focus())) return true;
            Key(EKeys::E,true);
            Next = Now+2.6;
            break;
        case 5:
            Key(EKeys::E,false);
            Test.TestFalse(TEXT("Open passage"),World->LineTraceTestByChannel(
                {1300,Stand-2700,110},{1300,Stand-2200,110},ECC_Visibility));
            Person->SetActorLocation({1300,Stand-340,98});
            if (!Test.TestNotNull(TEXT("Plane at stand"),Person->NearbyJet())) return true;
            Key(EKeys::Tab,true);
            break;
        case 6:
            Key(EKeys::Tab,false);
            Test.TestTrue(TEXT("Shower follows pilot aboard"),
                World->GetAuthGameMode<ASimGameMode>()->Weather.Rain>.9f);
            Key(EKeys::T,true);
            Key(EKeys::X,true);
            Started = Now;
            break;
        case 7:
            Key(EKeys::T,false);
            Key(EKeys::X,false);
            break;
        case 8:
        {
            const auto& S = Jet->Readings();
            if (Now-Started>145)
            {
                Test.AddError(FString::Printf(TEXT("Missed stand return at %.0f %.0f height %.1f"),S.north,S.east,S.height));
                return true;
            }
            if (!Flying && S.height>100)
            {
                Flying = true;
                Capture(TEXT("HelsinkiDeparture.png"));
            }
            if (!Downwind && S.east<-3800 && S.north<2000)
            {
                Downwind = true;
                Capture(TEXT("HelsinkiCircuit.png"));
            }
            if (Downwind && S.onGround && S.north>100 && FMath::Abs(S.east)<20) Landed = true;
            if (!Landed || !S.onGround || S.groundKnots>0.5 || FMath::Abs(S.north)>3 || FMath::Abs(S.east+160)>2)
            {
                --Stage;
                break;
            }
            Test.TestTrue(TEXT("Climbed above 100 metres"),Flying);
            Key(EKeys::Tab,true);
            Stage = 10;
            break;
        }
        case 10:
            Key(EKeys::Tab,false);
            Test.TestTrue(TEXT("Same walker"),Person==Pilot.Get());
            Test.TestTrue(TEXT("Same car waiting in the parking bay"),Car.IsValid() && FVector::Dist(ParkedCar,Car->GetActorLocation())<50);
            Test.TestNotNull(TEXT("At forward door again"),Person->NearbyJet());
            Person->SetActorLocation(ParkedCar+FVector(-172,0,45));
            PC->SetControlRotation(FRotator::ZeroRotator);
            break;
        case 11:
            Key(EKeys::Tab,true);
            break;
        case 12:
            Test.TestTrue(TEXT("Re-enter the same Skyline after flight"),PC->GetPawn()==Car.Get());
            Key(EKeys::Tab,false);
            Test.TestTrue(TEXT("Wet road on return to Skyline"),
                World->GetAuthGameMode<ASimGameMode>()->Weather.Wetness>.99f);
            return true;
        }
        return false;
    }
private:
    FAutomationTestBase& Test;
    TWeakObjectPtr<ASkyline> Car;
    TWeakObjectPtr<AWalker> Pilot;
    FVector ParkedCar, FirstCar;
    int Stage = 0;
    double Next = 0, Started = 0;
    bool Flying = false, Downwind = false, Landed = false;
};

bool FHelsinkiTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FHelsinkiSequence(*this));
    return true;
}
#endif
