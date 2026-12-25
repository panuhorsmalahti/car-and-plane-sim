#if WITH_DEV_AUTOMATION_TESTS
#include "SimGameMode.h"
#include "Skyline.h"
#include "Walker.h"
#include "ChaosVehicleWheel.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTrackTest,"Simulation.Track.Ahvenisto",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

class FTrackSequence final : public IAutomationLatentCommand
{
public:
    explicit FTrackSequence(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        auto* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        if (Stage>=4 && PC) return Keys(*World,*PC);
        auto* Car = PC ? Cast<ASkyline>(PC->GetPawn()) : nullptr;
        if (!Test.TestNotNull(TEXT("Start with --track"),Car)) return true;
        auto& Track = World->GetAuthGameMode<ASimGameMode>()->Track;
        const double Now = World->GetTimeSeconds();
        if (Stage==0)
        {
            if (!Survey(*World,*Car,Track)) return true;
            Plan(Track);
            Stage = FApp::CanEverRender() ? 1 : 2;
            Next = Now+2;
            return false;
        }
        if (Now<Next) return false;
        if (Stage==1)
        {
            if (!Photograph(*World,*PC,Track)) { Next = Now+(Shot%2 ? 1.2 : .3); return false; }
            Stage = 2;
            Next = Now+.5;
            return false;
        }
        if (Stage==2)
        {
            // Pushing R on the circuit returns the car to the road at rest.
            Test.TestTrue(TEXT("Car settled on the grid"),Track.Locate(Car->GetActorLocation()).Away<700 &&
                Car->GetActorUpVector().Z>.95);
            Started = Now;
            Stage = 3;
        }
        return Drive(*PC,*Car,Track,Now);
    }

private:
    bool Survey(UWorld& World,ASkyline& Car,FRaceTrack& Track)
    {
        if (!Test.TestTrue(TEXT("Circuit loaded"),Track.Ready())) return false;
        double Length = 0, Low = MAX_dbl, High = -MAX_dbl;
        const int32 N = Track.Path.Num();
        for (int32 I=0; I<N; ++I)
        {
            Length += FVector::Dist2D(Track.Path[I],Track.Path[(I+1)%N])/100;
            Low = FMath::Min(Low,Track.Path[I].Z);
            High = FMath::Max(High,Track.Path[I].Z);
        }
        Test.AddInfo(FString::Printf(TEXT("Lap %.0f m, %.1f m between the lowest and highest point"),Length,(High-Low)/100));
        Test.TestTrue(TEXT("Lap length within 2% of the published 2840 m"),FMath::Abs(Length-2840)<57);
        Test.TestTrue(TEXT("Published 32 m height difference"),FMath::Abs((High-Low)/100-32)<1);
        Test.TestTrue(TEXT("Bridge clears the road below"),Track.Path[Track.Bridge].Z-Track.Path[Track.Underpass].Z>400);
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(TrackSurvey),false,&Car);
        for (int32 I=0; I<N; I+=2)
            for (double Across : {-.85,-.4,0.,.4,.85})
            {
                const FTransform At = Track.Pose(I,0,0);
                const double Lateral = Across*(Track.Half[I]-130);
                const FVector P = At.TransformPosition({0,Lateral,0});
                FHitResult Hit;
                // Camber moves the edge by up to half a metre from the centreline height.
                if (!World.LineTraceSingleByChannel(Hit,P+FVector(0,0,120),P-FVector(0,0,120),ECC_WorldDynamic,Query))
                {
                    Test.AddError(FString::Printf(TEXT("No road at %d m, %.0f cm across"),I,Lateral));
                    return false;
                }
                const FVector Up = Hit.ImpactNormal;
                if (Up.Z<.97 || (Across==0 && FMath::Abs(Hit.ImpactPoint.Z-Track.Path[I].Z)>3))
                {
                    Test.AddError(FString::Printf(TEXT("Uneven road at %d m, %.0f cm across: %.1f cm off, normal %.3f, %s of %s at %s"),
                        I,Lateral,Hit.ImpactPoint.Z-P.Z,Up.Z,*GetNameSafe(Hit.GetComponent()),*GetNameSafe(Hit.GetActor()),*Hit.ImpactPoint.ToString()));
                    return false;
                }
                const FQuat Lie = FRotationMatrix::MakeFromZX(Up,At.GetUnitAxis(EAxis::X)).ToQuat();
                Obstructions(World,Car,Hit.ImpactPoint+Up*95,Lie,FString::Printf(TEXT("road at %d m, %.0f cm across"),I,Lateral));
            }
        // The way in from the main road, across the lap and into the paddock.
        const FVector2D Way[] = {{-33900,598500},{-11213,598505},{-3720,598698},{1277,598677},{6260,598311},{11240,597894},
            {13717,597573},{16164,597070},{18506,596213},{20419,594643},{21469,592390},{21978,589945},{22407,587484},
            {22699,585003},{22826,582508},{22963,580013},{23169,577523},{23376,575033},{23582,572543}};
        double Floor = 0;
        for (int32 I=1; I<UE_ARRAY_COUNT(Way); ++I)
        {
            const FVector2D Leg = Way[I]-Way[I-1];
            for (double D=0; D<Leg.Size(); D+=150)
            {
                const FVector P(Way[I-1]+Leg*(D/Leg.Size()),Floor);
                FHitResult Hit;
                if (!World.LineTraceSingleByChannel(Hit,P+FVector(0,0,80),P-FVector(0,0,80),ECC_WorldDynamic,Query) || Hit.ImpactNormal.Z<.95)
                {
                    Test.AddError(TEXT("Access road breaks at ")+P.ToString());
                    return false;
                }
                Floor = Hit.ImpactPoint.Z;
                Obstructions(World,Car,Hit.ImpactPoint+Hit.ImpactNormal*95,
                    FRotationMatrix::MakeFromZX(Hit.ImpactNormal,FVector(Leg,0)).ToQuat(),TEXT("access road at ")+P.ToString());
            }
        }
        if (Blocked) return false;
        return true;
    }

    void Obstructions(UWorld& World,ASkyline& Car,FVector Center,FQuat Lie,const FString& Where_)
    {
        TArray<FOverlapResult> Touching;
        World.OverlapMultiByChannel(Touching,Center,Lie,ECC_Vehicle,
            FCollisionShape::MakeBox(FVector(230,90,70)),FCollisionQueryParams(SCENE_QUERY_STAT(TrackClear),false,&Car));
        for (const FOverlapResult& Other : Touching)
            if (Other.bBlockingHit && ++Blocked<=12)
            {
                FString What = GetNameSafe(Other.GetComponent());
                if (auto* Group = Cast<UInstancedStaticMeshComponent>(Other.GetComponent()))
                {
                    FTransform Where;
                    Group->GetInstanceTransform(Other.ItemIndex,Where,true);
                    What += TEXT(" ")+Where.ToHumanReadableString().Replace(TEXT("\n"),TEXT(" "));
                }
                Test.AddError(TEXT("Something stands on the ")+Where_+TEXT(": ")+What);
            }
    }

    // A cautious line: the centre of the road at a speed the bends and brakes allow.
    void Plan(const FRaceTrack& Track)
    {
        const int32 N = Track.Path.Num();
        Speed.SetNum(N);
        for (int32 I=0; I<N; ++I)
        {
            const FVector2D A(Track.Path[(I-6+N)%N]), B(Track.Path[I]), C(Track.Path[(I+6)%N]);
            const double Turn = FMath::Abs(FVector2D::CrossProduct(B-A,C-B))/((B-A).Size()*(C-B).Size());
            Speed[I] = FMath::Min(38.,FMath::Sqrt(6./FMath::Max(1e-4,FMath::Asin(FMath::Min(1.,Turn))/6)));
        }
        for (int32 K=2*N-1; K>0; --K)
            Speed[(K-1)%N] = FMath::Min(Speed[(K-1)%N],FMath::Sqrt(FMath::Square(Speed[K%N])+2*4.5));
    }

    bool Drive(APlayerController& PC,ASkyline& Car,FRaceTrack& Track,double Now)
    {
        const int32 N = Track.Path.Num();
        const auto Place = Track.Locate(Car.GetActorLocation());
        const double V = Car.Drive->GetForwardSpeed()*.01;
        Worst = FMath::Max(Worst,FMath::Abs(Place.Lateral)-Place.Half);
        Fastest = FMath::Max(Fastest,V);
        const FVector Aim = Car.GetActorTransform().InverseTransformPosition(Track.Pose(Place.S+6+.45*V,0,0).GetLocation());
        const double Angle = FMath::RadiansToDegrees(FMath::Atan2(2*266.5*Aim.Y,Aim.SizeSquared2D()));
        auto Axis = [&](FKey Key,double Value)
        {
            PC.InputKey(FInputKeyEventArgs::CreateSimulated(Key,IE_Axis,FMath::Clamp(Value,-1.,1.),1));
        };
        const double Want = Speed[FMath::FloorToInt(Place.S+2+.25*V)%N];
        const bool Finished = Track.Laps>0;
        // The engine swallows the first quarter of the stick, squares the rest and eases it off with speed.
        const double Lock = 33*Car.Drive->SteeringSetup.SteeringCurve.GetRichCurveConst()->Eval(V*2.23694f);
        const double Stick = FMath::Sign(Angle)*FMath::Sqrt(FMath::Min(1.,FMath::Abs(Angle)/FMath::Max(Lock,1.)));
        Axis(EKeys::Gamepad_LeftX,FMath::Abs(Stick)<.002 ? 0. : FMath::Sign(Stick)*(.25+.75*FMath::Abs(Stick)));
        if (Now>NextNote)
        {
            NextNote = Now+(Now-Started<12 ? .5 : 3);
            UE_LOG(LogTemp,Display,TEXT("Lap note %.0f m, %.1f of %.1f m/s, %.0f cm across, steer %.1f, wheel %.1f, gear %d"),
                Place.S,V,Speed[FMath::FloorToInt(Place.S)%N],Place.Lateral,Angle,Car.Drive->Wheels[0]->GetSteerAngle(),Car.Drive->GetCurrentGear());
        }
        Axis(EKeys::Gamepad_RightTriggerAxis,Finished ? 0. : FMath::Clamp((Want-V)*.35,0.,.85));
        Axis(EKeys::Gamepad_LeftTriggerAxis,Finished ? .5 : FMath::Clamp((V-Want-.4)*.16,0.,.8));
        const int32 Gear = V<12 ? 1 : V<20 ? 2 : V<29 ? 3 : 4;
        const int32 Now_ = Car.Drive->GetTargetGear();
        if (Now_==Car.Drive->GetCurrentGear() && (Gear>Now_ || (Gear<Now_ && V<(Now_==2 ? 10.5 : Now_==3 ? 18. : 27.))))
            Car.Drive->SetTargetGear(Gear,false);
        if (FApp::CanEverRender() && Now>NextFrame && Frame<9 && !Finished)
        {
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("TrackLap%d.png"),Frame++),true,false);
            NextFrame = Now+14;
        }
        if (V>1 || Finished || Now-Started<8) Moved = Now;
        if (Now-Started>220 || Now-Moved>5 || Car.GetActorUpVector().Z<.5)
        {
            Test.AddError(FString::Printf(TEXT("Lap not finished: %.0f m round, %.1f m/s, %.0f cm across"),Place.S,V,Place.Lateral));
            return true;
        }
        if (!Finished) return false;
        if (V>.3) return false;
        Test.AddInfo(FString::Printf(TEXT("Automatic lap %s, top speed %.0f km/h, closest to the edge %.0f cm"),
            *FRaceTrack::Clock(Track.Last),Fastest*3.6,-Worst));
        Test.TestTrue(TEXT("Timed lap is clean"),Track.LastClean && Track.Last>60 && Track.Last<200);
        Test.TestTrue(TEXT("Best lap kept"),FMath::IsNearlyEqual(Track.Best,Track.Last,1e-6));
        // Jumping ahead must not count as driving there.
        Car.PlaceAt(Track.Pose(N*.5,-1500,150));
        Track.Time(Car.GetActorLocation(),Now+.01);
        Test.TestFalse(TEXT("Jumping ahead ends the lap"),Track.Running);
        Axis(EKeys::Gamepad_LeftTriggerAxis,0);
        Axis(EKeys::Gamepad_LeftX,0);
        Stage = 4;
        Next = Now+1;
        return false;
    }

    // R returns to the road, F9 goes to the grid, also for a driver on foot far away.
    bool Keys(UWorld& World,APlayerController& PC)
    {
        // The grid slopes; hold the car on the brake.
        PC.InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_LeftTriggerAxis,IE_Axis,.6,1));
        const double Now = World.GetTimeSeconds();
        if (Now<Next) return false;
        Next = Now+1.5;
        auto& Track = World.GetAuthGameMode<ASimGameMode>()->Track;
        auto Press = [&](FKey Button)
        {
            for (EInputEvent Event : {IE_Pressed,IE_Released})
                PC.InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),Button,Event,
                    Event==IE_Pressed ? 1.f : 0.f,false,FPlatformTime::Cycles64()));
        };
        const auto Place = Track.Locate(PC.GetPawn()->GetActorLocation());
        const bool Seated = PC.GetPawn()->IsA<ASkyline>();
        const double Start = FMath::Min(Place.S,Track.Path.Num()-Place.S);
        switch (Stage++)
        {
        case 4: Test.TestTrue(TEXT("Car is off the road"),Place.Away>800); Press(EKeys::R); break;
        case 5: Test.TestTrue(TEXT("R puts it back at the same place"),Place.Away<100 && FMath::Abs(Place.S-Track.Path.Num()*.5)<40); Press(EKeys::F9); break;
        case 6: Test.TestTrue(TEXT("F9 goes to the grid"),Seated && Place.Away<400 && Start<15); Press(EKeys::Tab); break;
        case 7:
            Test.TestTrue(TEXT("Driver is on foot"),PC.GetPawn()->IsA<AWalker>());
            PC.GetPawn()->SetActorLocation(FVector(-60000,590000,200),false,nullptr,ETeleportType::TeleportPhysics);
            Press(EKeys::F9);
            break;
        default: Test.TestTrue(TEXT("F9 seats a walker on the grid"),Seated && Place.Away<400 && Start<15); return true;
        }
        return false;
    }

    bool Photograph(UWorld& World,APlayerController& PC,const FRaceTrack& Track)
    {
        struct FView { const TCHAR* Name; double S, Lateral, Up, Ahead, Aim; };
        const FView Views[] = {
            {TEXT("TrackStart"),-34,250,260,30,120},{TEXT("TrackClimb"),150,-500,350,60,150},
            {TEXT("TrackBridge"),-1,0,420,0,0},{TEXT("TrackEsses"),1395,-300,300,70,250},
            {TEXT("TrackLower"),690,-200,320,60,0},{TEXT("TrackPits"),-70,900,420,70,250},
            {TEXT("TrackAir"),-2,0,0,0,0},{TEXT("TrackAccess"),-3,0,0,0,0}};
        const int32 I = Shot/2;
        if (!Camera.IsValid())
        {
            Camera = World.SpawnActor<ACameraActor>();
            Camera->GetCameraComponent()->SetFieldOfView(80);
            Camera->GetCameraComponent()->PostProcessSettings = PC.GetPawn()->FindComponentByClass<UCameraComponent>()->PostProcessSettings;
            Camera->GetCameraComponent()->bConstrainAspectRatio = false;
            PC.SetViewTarget(Camera.Get());
            PC.GetHUD()->bShowHUD = false;
        }
        if (I>=UE_ARRAY_COUNT(Views))
        {
            PC.SetViewTarget(PC.GetPawn());
            PC.GetHUD()->bShowHUD = true;
            return true;
        }
        const FView& View = Views[I];
        if (Shot++%2) { FScreenshotRequest::RequestScreenshot(FString(View.Name)+TEXT(".png"),false,false); return false; }
        FVector Eye = Track.Pose(View.S,View.Lateral,View.Up).GetLocation();
        FVector Look = Track.Pose(View.S+View.Ahead,0,View.Aim).GetLocation();
        if (View.S==-1) { Eye = Track.Pose(Track.Underpass-32,-60,190).GetLocation(); Look = Track.Path[Track.Bridge]-FVector(0,0,60); }
        if (View.S==-2) { Eye = FVector(-24000,552000,42000); Look = FVector(26000,548000,1000); }
        if (View.S==-3) { Eye = FVector(-33600,592500,900); Look = FVector(-20000,599500,300); }
        Camera->SetActorLocationAndRotation(Eye,(Look-Eye).Rotation());
        return false;
    }

    FAutomationTestBase& Test;
    TWeakObjectPtr<ACameraActor> Camera;
    TArray<double> Speed;
    int32 Blocked = 0, Stage = 0, Shot = 0, Frame = 0;
    double Next = 0, Started = 0, Worst = -1e9, Fastest = 0, NextFrame = 0, NextNote = 0, Moved = 0;
};

bool FTrackTest::RunTest(const FString& Parameters)
{
    TestEqual(TEXT("Clock"),FRaceTrack::Clock(73.2264),FString(TEXT("1:13.226")));
    ADD_LATENT_AUTOMATION_COMMAND(FTrackSequence(*this));
    return true;
}
#endif
