#if WITH_DEV_AUTOMATION_TESTS
#include "CarDamage.h"
#include "CrashShards.h"
#include "Helsinki.h"
#include "R34Suspension.h"
#include "SimGameMode.h"
#include "SimSettings.h"
#include "Skyline.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCrushTest,"Simulation.Damage.Crush",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// The dent as geometry, without a world.
bool FCrushTest::RunTest(const FString&)
{
    TestEqual(TEXT("Walking pace does no harm"),FCrush::DepthFor(1,1,FVector::ForwardVector),0.);
    const double Town = FCrush::DepthFor(30/3.6,1,FVector::ForwardVector), Fast = FCrush::DepthFor(56/3.6,1,FVector::ForwardVector);
    AddInfo(FString::Printf(TEXT("Full width barrier: %.0f cm at 30 km/h, %.0f cm at 56 km/h"),Town,Fast));
    TestTrue(TEXT("Believable frontal crush"),Town>15 && Town<35 && Fast>42 && Fast<62);
    TestTrue(TEXT("A narrow contact goes deeper"),FCrush::DepthFor(8,.3,FVector::ForwardVector)>1.4*FCrush::DepthFor(8,1,FVector::ForwardVector));

    FCrush C;
    C.Across = FVector(0,1,0);
    C.Face = 222;
    C.Depth = 30;
    C.Left = -98; C.Bottom = 12; C.Columns = 14; C.Rows = 9;
    C.Dent.Init(30,C.Columns*C.Rows);
    C.Touch.Init(1,C.Columns*C.Rows);
    TestTrue(TEXT("The front moves by the full depth"),FMath::IsNearlyEqual(C.Squeeze({222,0,50}),30.,.5));
    TestTrue(TEXT("The cabin does not move"),C.Squeeze({70,0,60})==0 && C.Squeeze({-200,0,60})==0);
    bool Ordered = true;
    double Last = -1e9;
    for (double X=60; X<=222; X+=1)
    {
        const double Now = X-C.Squeeze({X,0,50});
        Ordered &= Now>=Last-.01;
        Last = Now;
    }
    TestTrue(TEXT("Metal is squeezed, never turned inside out"),Ordered);

    // A brisk start warms the clutch; holding the car on its brakes at full throttle burns it.
    FRoadSystems Start, Held;
    for (int32 I=0; I<200; ++I) Start.SlipClutch(.01f,235,200*(1-I/200.f),0);
    for (int32 I=0; I<4000; ++I) Held.SlipClutch(.01f,235,330,0);
    AddInfo(FString::Printf(TEXT("Clutch: %.0f C after a start, %.0f C with %.0f%% of the lining gone after 40 s held"),Start.Clutch,Held.Clutch,Held.Burnt*100));
    TestTrue(TEXT("A start does no harm"),Start.ClutchGrip()>=1 && Start.Burnt==0);
    TestTrue(TEXT("Abuse burns the clutch"),Held.ClutchGrip()<.5f && Held.Burnt>.1f);
    const float Worn = Held.Burnt;
    for (int32 I=0; I<30000; ++I) Held.SlipClutch(.01f,0,0,0);
    TestTrue(TEXT("It cools but stays worn"),Held.Clutch<100 && Held.Burnt>=Worn && Held.ClutchGrip()<1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDamageTest,"Simulation.Damage.Crash",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// Drives the car into things on the runway and reads what each crash did to it.
class FDamageSequence final : public IAutomationLatentCommand
{
public:
    explicit FDamageSequence(FAutomationTestBase& InTest) : Test(InTest) {}

    struct FCase
    {
        const TCHAR* Name;
        double Speed;            // km/h along Travel
        double Yaw;              // which way the car faces; it always travels north
        FVector Block, Size;     // obstacle relative to the start, half sizes; zero for none
        double Turn;             // obstacle yaw
        bool Rival, Roof;
    };

    virtual bool Update() override
    {
        UWorld* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        if (PC && !Car) Car = Cast<ASkyline>(PC->GetPawn());
        if (!Car) { Test.AddError(TEXT("Launch Entry?Drive to run the crash test")); return true; }
        const double Now = World->GetTimeSeconds();
        if (Now<Next) return false;
        static const FCase Cases[] = {
            {TEXT("Bump"),4,0,{600,0,100},{50,400,100},0,false,false},
            {TEXT("Front30"),30,0,{700,0,100},{50,400,100},0,false,false},
            {TEXT("Front60"),60,0,{900,0,100},{50,400,100},0,false,false},
            {TEXT("Pole"),50,0,{900,-52,150},{16,16,150},0,false,false},
            {TEXT("Corner"),50,0,{900,0,100},{50,700,100},38,false,false},
            {TEXT("Side"),40,-90,{330,0,100},{50,500,100},0,false,false},
            {TEXT("SidePole"),35,-90,{300,133,150},{16,16,150},0,false,false},
            {TEXT("Rear"),50,180,{900,0,100},{50,400,100},0,false,false},
            {TEXT("Rival"),50,0,{0,0,0},{0,0,0},0,true,false},
            {TEXT("Roof"),0,0,{0,0,0},{0,0,0},0,false,true},
            {TEXT("Scrape"),90,0,{1700,114,60},{1800,20,60},0,false,false},
            {TEXT("Landing"),0,0,{0,0,0},{0,0,0},0,false,false}};
        auto* Chassis = CastChecked<UBoxComponent>(Car->GetRootComponent());
        auto* Move = CastChecked<UR34Movement>(ToRawPtr(Car->Drive));
        auto& D = *Car->Damage;
        const FVector Base(Lane,Helsinki::Runway,62);
        switch (Stage)
        {
        case 0:
            FSimSettings::Get().Damage = 2;
            World->GetAuthGameMode<ASimGameMode>()->Weather.Mode = FSummerWeather::Clear;
            Car->PlaceAt(FTransform(FRotator(0,0,0),Base));
            Next = Now+2;
            Stage = 1;
            return false;
        case 1:
        {
            // Hands off at 80 km/h: how far does the healthy car wander?
            Car->Drive->SetTargetGear(0,true);
            Chassis->SetPhysicsLinearVelocity(FVector(2222,0,0));
            From = Car->GetActorLocation();
            Next = Now+2;
            Stage = 2;
            return false;
        }
        case 2:
            Straight = Car->GetActorLocation().Y-From.Y;
            Coasted = Car->GetActorLocation().X-From.X;
            Test.TestTrue(TEXT("A healthy car runs straight"),FMath::Abs(Straight)<60 && !D.Any());
            Stage = 3;
            return false;
        case 3:
        {
            // Set up the next crash.
            if (Index>=int32(UE_ARRAY_COUNT(Cases))) { Stage = 7; return false; }
            const FCase& C = Cases[Index];
            for (AActor* A : Props) if (A) A->Destroy();
            Props.Reset();
            Car->Repair();
            Test.TestTrue(TEXT("Repair leaves nothing behind"),!D.Any() && !D.Mechanical() && D.Displaced({168,0,20})==0);
            Car->PlaceAt(FTransform(FRotator(0,C.Yaw,0),Base));
            Car->Drive->SetTargetGear(0,true);
            if (!C.Size.IsZero())
            {
                auto* Wall = World->SpawnActor<AActor>();
                auto* Mesh = NewObject<UStaticMeshComponent>(Wall);
                Wall->SetRootComponent(Mesh);
                Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
                Mesh->SetWorldLocationAndRotation(FVector(Lane,Helsinki::Runway,0)+C.Block,FRotator(0,C.Turn,0));
                Mesh->SetWorldScale3D(C.Size/50);
                Mesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));
                Mesh->RegisterComponent();
                Props.Add(Wall);
            }
            if (C.Rival)
            {
                const FTransform Slot(FRotator(0,90,0),Base+FVector(900,60,0));
                Other = World->SpawnActorDeferred<ASkyline>(ASkyline::StaticClass(),Slot,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
                Other->Rival = true;
                Other->Paint = FLinearColor(.42f,.008f,.006f);
                Other->FinishSpawning(Slot);
                Other->PlaceAt(Slot);
                Other->Held = true;
                Props.Add(Other);
            }
            if (C.Roof)
            {
                Car->SetActorLocationAndRotation(Base+FVector(0,0,300),FRotator(0,0,172),false,nullptr,ETeleportType::TeleportPhysics);
                Chassis->SetPhysicsLinearVelocity(FVector(400,0,-250));
            }
            Next = Now+(C.Roof ? 1.6 : .7);
            Stage = 4;
            return false;
        }
        case 4:
        {
            const FCase& C = Cases[Index];
            if (Index==11)
            {
                Car->SetActorLocation(Base+FVector(0,0,220),false,nullptr,ETeleportType::TeleportPhysics);
                Chassis->SetPhysicsLinearVelocity(FVector(800,0,0));
            }
            else if (!C.Roof)
            {
                FVector V(C.Speed/.036,0,0);
                if (Index==10) V = V.RotateAngleAxis(5,FVector::UpVector);
                Chassis->SetPhysicsLinearVelocity(V);
            }
            Next = Now+1.6;
            Stage = 5;
            return false;
        }
        case 5:
            Read(Cases[Index]);
            Chassis->SetPhysicsLinearVelocity(FVector::ZeroVector);
            Shots = 0;
            Stage = FApp::CanEverRender() ? 6 : 8;
            return false;
        case 6:
        {
            // Portraits from the damaged side, and one from behind the wheel.
            static const FVector Eyes[] = {{430,-330,150},{-420,340,170},{160,-420,190},{460,40,120}};
            static const FVector Aims[] = {{120,0,-5},{-120,0,-5},{70,0,0},{120,0,0}};
            const int32 Which = Shots/2;
            const bool Turned = Index==5 || Index==6 || Index==10;
            if (Which>=(Turned || Index==2 || Index==3 ? 4 : 2)) { PC->SetViewTargetWithBlend(Car); Stage = 8; return false; }
            if (Shots%2==0)
            {
                if (!Eye) Eye = World->SpawnActor<ACameraActor>();
                Eye->GetCameraComponent()->bConstrainAspectRatio = false;
                Eye->GetCameraComponent()->SetFieldOfView(48);
                Eye->GetCameraComponent()->PostProcessSettings = Car->FindComponentByClass<UCameraComponent>()->PostProcessSettings;
                const FTransform Upright(FRotator(0,Car->GetActorRotation().Yaw,0),Car->GetActorLocation());
                FVector At = Eyes[Which], To = Aims[Which];
                if (Turned && Which<3) { At.Y = FMath::Abs(At.Y); }
                if (Index==1 && Which==0) { At = FVector(480,90,60); }
                const FVector P = Upright.TransformPosition(At);
                Eye->SetActorLocationAndRotation(P,(Upright.TransformPosition(To)-P).Rotation());
                for (AActor* A : Props) if (A && A!=Other) A->SetActorHiddenInGame(true);
                PC->SetViewTargetWithBlend(Eye);
                Next = Now+.5;
            }
            else
            {
                FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Damage%s%d.png"),Cases[Index].Name,Which),true,false);
                Next = Now+.25;
            }
            ++Shots;
            return false;
        }
        case 8:
        {
            // How it drives now: hands off at 80 km/h on the open runway.
            const FCase& C = Cases[Index];
            if (C.Roof) { ++Index; Stage = 3; return false; }
            for (AActor* A : Props) if (A) A->Destroy();
            Props.Reset();
            Other = nullptr;
            Car->PlaceAt(FTransform(FRotator::ZeroRotator,Base));
            Next = Now+.8;
            Stage = 9;
            return false;
        }
        case 9:
            Car->Drive->SetTargetGear(0,true);
            Chassis->SetPhysicsLinearVelocity(FVector(2222,0,0));
            From = Car->GetActorLocation();
            Next = Now+2;
            Stage = 10;
            return false;
        case 10:
        {
            const double Pull = Car->GetActorLocation().Y-From.Y, Far = Car->GetActorLocation().X-From.X;
            Test.AddInfo(FString::Printf(TEXT("%s afterwards: %.1f m aside and %.1f m along in two seconds hands off (healthy %.1f, %.1f), power %.2f, water %.0f C, drag x%.2f"),
                Cases[Index].Name,Pull/100,Far/100,Straight/100,Coasted/100,Car->Systems.Power(),Car->Systems.Coolant,1+D.DragShare));
            if (Index==0) Test.TestTrue(TEXT("A bump leaves the handling alone"),FMath::Abs(Pull-Straight)<40);
            if (Index==3) Test.TestTrue(TEXT("A bent front corner pulls or drags"),FMath::Abs(Pull-Straight)>80 || Far<Coasted-300);
            if (FApp::CanEverRender() && Index==2) FScreenshotRequest::RequestScreenshot(TEXT("DamageHud.png"),true,false);
            if (Index==2)
            {
                // Hold it here a while with the engine working: the holed radiator does the rest.
                Water = Car->Systems.Coolant;
                Next = Now+12;
                Stage = 11;
                return false;
            }
            Next = Now+.2;
            ++Index;
            Stage = 3;
            return false;
        }
        case 11:
            Test.AddInfo(FString::Printf(TEXT("Holed radiator: water %.0f to %.0f C in twelve seconds, %s"),Water,Car->Systems.Coolant,Car->Systems.Status()));
            Test.TestTrue(TEXT("The engine overheats or is already dead"),Car->Systems.Coolant>Water+2 || !Car->Systems.Running);
            Car->PatchUp();
            Test.TestTrue(TEXT("Marshals get it running but not pretty"),Car->Systems.Running && D.Any() && D.Displaced({168,0,20})>3);
            ++Index;
            Stage = 3;
            return false;
        default:
            if (Stage==7)
            {
                Car->Repair();
                Test.TestTrue(TEXT("Nothing is left after the last repair"),!D.Any());
                // Let the clutch up in first at 140 km/h.
                Car->PlaceAt(FTransform(FRotator::ZeroRotator,Base));
                Chassis->SetPhysicsLinearVelocity(FVector(3889,0,0));
                Car->PressClutch();
                Car->ClutchGear = 1;
                Next = Now+.3;
                Stage = 12;
                return false;
            }
            if (Stage==12)
            {
                Car->ReleaseClutch();
                Next = Now+1.5;
                Stage = 13;
                return false;
            }
            Test.AddInfo(FString::Printf(TEXT("First gear at 140 km/h afterwards: engine damage %.2f, power %.2f, clutch %.0f C"),D.Engine,Car->Systems.Power(),Car->Systems.Clutch));
            Test.TestTrue(TEXT("Over-revving costs power but is not fatal"),D.Engine>.03f && D.Engine<=.6f && Car->Systems.Running);
            Car->Repair();
            return true;
        }
    }

private:
    void Read(const FCase& C)
    {
        const auto& D = *Car->Damage;
        const double Nose = D.Displaced({168,0,20}), Tip = D.Displaced({221,0,0}), Tail = D.Displaced({-236,0,0}), Flank = D.Displaced({0,88,0});
        FString Wheels;
        for (const auto& W : D.Corners) Wheels += FString::Printf(TEXT(" [toe %+.1f camber %+.1f weak %.2f rub %.0f gas %.2f%s]"),W.Toe,W.Camber,W.Weak,W.Rub,W.Gas,W.Broken ? TEXT(" BROKEN") : TEXT(""));
        Test.AddInfo(FString::Printf(TEXT("%s: %.1f m/s, bumper %.0f cm, bonnet %.0f, tail %.0f, flank %.0f; radiator %.2f cooler %.2f engine %.2f; lamps %d%d%d%d screen %.1f lost %d%d%d%d%d%d; dent took %.0f ms;%s"),
            C.Name,D.Worst,Tip,Nose,Tail,Flank,D.Radiator,D.Intercooler,D.Engine,D.Lamps[0],D.Lamps[1],D.Lamps[2],D.Lamps[3],D.Windscreen,
            D.Lost[0],D.Lost[1],D.Lost[2],D.Lost[3],D.Lost[4],D.Lost[5],D.LastUpdateMs,*Wheels));
        const double V = C.Speed/3.6;
        switch (Index)
        {
        case 0: Test.TestTrue(TEXT("Parking bump is harmless"),!D.Mechanical() && Tip<1.5); break;
        case 1:
            Test.TestTrue(TEXT("Impact speed is measured"),FMath::IsNearlyEqual(double(D.Worst),V,V*.3));
            Test.TestTrue(TEXT("30 km/h dents the bumper"),Tip>12 && Tip<40 && Tail<1);
            Test.TestTrue(TEXT("A square hit bends both sides alike"),FMath::Abs(D.Corners[0].Toe-D.Corners[1].Toe)<1);
            First = Tip;
            break;
        case 2:
            // Pieces are only made where they can be seen.
            if (FApp::CanEverRender())
            {
                const auto* Mess = D.Litter();
                Test.AddInfo(FString::Printf(TEXT("%d pieces on the road, %d at rest"),Mess ? Mess->Count() : 0,Mess ? Mess->Lying() : 0));
                Test.TestTrue(TEXT("It leaves its pieces on the road"),Mess && Mess->Count()>150 && Mess->Lying()>Mess->Count()/2);
            }
            Test.TestTrue(TEXT("60 km/h is much worse"),Tip>First*1.5 && D.Radiator>.2f && D.Lamps[0] && D.Lamps[1] && D.Windscreen>0); break;
        case 3: Test.TestTrue(TEXT("A pole on the left hurts the left"),D.Zones[UCarDamage::FrontLeft]>D.Zones[UCarDamage::FrontRight]+8); break;
        case 5: Test.TestTrue(TEXT("A side hit bends that side"),Flank>5 && (D.Corners[1].Hurt() || D.Corners[3].Hurt()) && !D.Corners[0].Broken && D.Radiator==0); break;
        case 7: Test.TestTrue(TEXT("Rear hit stays at the rear"),Tail>15 && Tip<1 && D.Radiator==0 && D.Engine==0); break;
        case 8:
            Test.TestTrue(TEXT("Both cars are damaged"),D.Any() && Other && Other->Damage->Any());
            if (Other) Test.AddInfo(FString::Printf(TEXT("The other car took %.1f m/s, flank %.0f cm"),Other->Damage->Worst,
                FMath::Max(Other->Damage->Displaced({0,88,0}),Other->Damage->Displaced({0,-88,0}))));
            break;
        case 9: Test.TestTrue(TEXT("The roof gives way"),D.Zones[UCarDamage::Roof]>1); break;
        case 10: Test.TestTrue(TEXT("Rubbing along a wall is mostly paint"),D.Zones[UCarDamage::SideRightFront]<8 && !D.Corners[1].Broken); break;
        case 11: Test.TestTrue(TEXT("A heavy landing bends the suspension"),D.Corners[0].Hurt() && Tip<1); break;
        default: break;
        }
    }

    FAutomationTestBase& Test;
    ASkyline* Car = nullptr;
    ASkyline* Other = nullptr;
    ACameraActor* Eye = nullptr;
    TArray<AActor*> Props;
    FVector From = FVector::ZeroVector;
    double Next = 0, Straight = 0, Coasted = 0, First = 0, Water = 0;
    static constexpr double Lane = -60000;
    int32 Stage = 0, Index = 0, Shots = 0;
};

bool FDamageTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FDamageSequence(*this));
    return true;
}
#endif
