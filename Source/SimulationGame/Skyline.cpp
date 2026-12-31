#include "Skyline.h"
#include "Controllers.h"
#include "Career.h"
#include "CareerJob.h"
#include "CarDamage.h"
#include "Lamps.h"
#include "Race.h"
#include "SimSettings.h"
#include "R34Suspension.h"
#include "RoadSurface.h"
#include "Helsinki.h"
#include "HelsinkiTraffic.h"
#include "SimGameMode.h"
#include "SkylineSound.h"
#include "SynthSound.h"
#include "TireScreechSound.h"
#include "GameFramework/HUD.h"
#include "Components/AudioComponent.h"
#include "Camera/CameraComponent.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/BoxComponent.h"
#include "Components/InputComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Walker.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"

UR34RearWheel::UR34RearWheel(const FObjectInitializer& Init) : Super(Init)
{
    AxleType = EAxleType::Rear;
    WheelRadius = 32.66f; // 245/40 R18
    WheelWidth = 24.5f;
    bAffectedByEngine = true;
    bAffectedByHandbrake = true;
    bABSEnabled = true;
    MaxBrakeTorque = 1200;
    // UR34Movement owns springs and dampers. These only bound the road traces.
    SuspensionMaxDrop = R34Suspension::Droop;
    SuspensionMaxRaise = R34Suspension::TraceRaise;
    FrictionForceMultiplier = 1.6f;
}

UR34FrontWheel::UR34FrontWheel(const FObjectInitializer& Init) : Super(Init)
{
    AxleType = EAxleType::Front;
    bAffectedByHandbrake = false;
    bAffectedBySteering = true;
    MaxSteerAngle = 33;
    MaxBrakeTorque = 2100;
}

ASkyline::ASkyline()
{
    // The driveway car spawns during world startup and must stay available to the walker.
    AutoPossessAI = EAutoPossessAI::Disabled;
    PrimaryActorTick.bCanEverTick = true;
    auto* Chassis = CreateDefaultSubobject<UChassisBox>(TEXT("Chassis"));
    SetRootComponent(Chassis);
    Chassis->InitBoxExtent(FVector(226,87,37));
    Chassis->SetCollisionProfileName(TEXT("Vehicle"));
    Chassis->SetSimulatePhysics(true);
    Chassis->SetUseCCD(true);
    // The default damping drags like a second, imaginary atmosphere. Air resistance is modelled.
    Chassis->SetLinearDamping(0.f);
    // The physics island must not sleep part way through a suspension oscillation either.
    Chassis->BodyInstance.SleepFamily = ESleepFamily::Custom;
    Chassis->BodyInstance.CustomSleepThresholdMultiplier = 0.f;
    Chassis->SetNotifyRigidBodyCollision(true);
    Damage = CreateDefaultSubobject<UCarDamage>(TEXT("Damage"));
    Drive = CreateDefaultSubobject<UR34Movement>(TEXT("Drive"));
    Drive->SetUpdatedComponent(Chassis);
    // The car as weighed, with its driver.
    Drive->Mass = 1560+75;
    Drive->ChassisWidth = 178;
    Drive->ChassisHeight = 136;
    Drive->bEnableCenterOfMassOverride = true;
    Drive->CenterOfMassOverride = FVector(13,0,-4);
    // Never sleep: speed passes through zero at the top of every bounce on the springs.
    Drive->SleepThreshold = 0.f;
    Drive->bReverseAsBrake = false;
    Drive->bThrottleAsBrake = false;
    Drive->SteeringSetup.SteeringType = ESteeringType::Ackermann;
    Drive->DifferentialSetup.DifferentialType = EVehicleDifferential::AllWheelDrive;
    Drive->DifferentialSetup.FrontRearSplit = 0.7f;

    auto& Motor = Drive->EngineSetup;
    Motor.MaxRPM = 8000;
    Motor.EngineIdleRPM = 900;
    // Quoted at 392 N m and 280 hp; road tests need about 340 hp to be explained.
    Motor.MaxTorque = 455;
    auto* Curve = Motor.TorqueCurve.GetRichCurve();
    Curve->Reset();
    Curve->AddKey(0,0.42f);
    Curve->AddKey(1800,0.55f);
    Curve->AddKey(3200,0.84f);
    Curve->AddKey(4400,1.f);
    Curve->AddKey(5500,0.94f);
    Curve->AddKey(6800,0.80f);
    Curve->AddKey(7500,0.71f);
    Curve->AddKey(8000,0.60f);
    auto& Box = Drive->TransmissionSetup;
    Box.bUseAutomaticGears = false;
    Box.ForwardGearRatios = {3.827f,2.36f,1.685f,1.312f,1.f,0.793f};
    Box.ReverseGearRatios = {3.28f};
    Box.FinalRatio = 3.545f;
    Box.GearChangeTime = 0.20f;
    Box.TransmissionEfficiency = .9f;

    // Wheel offsets are in chassis space. No skeletal animation is required.
    const FName Names[] = {TEXT("FL"), TEXT("FR"), TEXT("RL"), TEXT("RR")};
    Drive->WheelSetups.SetNum(4);
    for (int32 I=0; I<4; ++I)
    {
        auto& Hub = Drive->WheelSetups[I];
        Hub.WheelClass = I<2 ? UR34FrontWheel::StaticClass() : UR34RearWheel::StaticClass();
        Hub.BoneName = Names[I];
        Hub.AdditionalOffset = FVector(I<2 ? 133.25 : -133.25, (I%2 ? 1 : -1)*(I<2 ? 74. : 74.5), -22);
    }

    Boom = CreateDefaultSubobject<USpringArmComponent>(TEXT("ChaseArm"));
    Boom->SetupAttachment(Chassis);
    Boom->TargetArmLength = 690;
    Boom->SetRelativeLocation(FVector(0,0,85));
    Boom->SetRelativeRotation(FRotator(-13,0,0));
    Boom->bInheritRoll = false;
    Boom->bInheritPitch = false;
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("DriveCamera"));
    Camera->SetupAttachment(Boom, USpringArmComponent::SocketName);
    Camera->FieldOfView = 78;
}

UPawnMovementComponent* ASkyline::GetMovementComponent() const { return Drive; }

void ASkyline::BeginPlay()
{
    Super::BeginPlay();
    // Crumpling metal swallows the blow instead of bouncing, and slides along a wall more easily than rubber.
    auto* Shell = NewObject<UPhysicalMaterial>(this);
    Shell->Friction = .35f;
    Shell->bOverrideFrictionCombineMode = true;
    Shell->FrictionCombineMode = EFrictionCombineMode::Min;
    Shell->Restitution = Bounce;
    Shell->bOverrideRestitutionCombineMode = true;
    Shell->RestitutionCombineMode = EFrictionCombineMode::Min;
    CastChecked<UBoxComponent>(GetRootComponent())->SetPhysMaterialOverride(Shell);
    BuildBody();
    Damage->Settle();
    OnActorHit.AddDynamic(this,&ASkyline::Struck);
    if (GetWorld()->GetAuthGameMode<ASimGameMode>()->ColdStart)
    {
        Systems.Running = false;
        Systems.Coolant = Systems.Oil = 21;
        PanelOpen = true;
    }
    Drive->SetRequiresControllerForInputs(false);
    Drive->SetUseAutomaticGears(false);
    Drive->SetTargetGear(1,true);
    MotorSound = NewObject<USkylineSound>(this);
    USynthSound::Place(MotorSound,GetRootComponent(),350);
    ScreechSound = NewObject<UTireScreechSound>(this);
    USynthSound::Place(ScreechSound,GetRootComponent(),350);
    RideSound = NewObject<URideSound>(this);
    USynthSound::Place(RideSound,GetRootComponent(),350);
    BuildSkidMarks();
    Trace = NewObject<UTyreTrace>(this);
    Trace->RegisterComponent();
    Settled = GetWorld()->GetTimeSeconds()+2;
}

void ASkyline::EndPlay(const EEndPlayReason::Type Reason)
{
    // The marks lie in the world, so an opponent has to take its own away.
    if (Rival && SkidMarkActor) SkidMarkActor->Destroy();
    Super::EndPlay(Reason);
}

void ASkyline::BuildSkidMarks()
{
    UWorld* World = GetWorld();
    if (!World) return;
    SkidMarkActor = World->SpawnActor<AActor>();
    auto* Root = NewObject<USceneComponent>(SkidMarkActor);
    SkidMarkActor->SetRootComponent(Root);
    Root->RegisterComponent();
    SkidMarks = NewObject<UInstancedStaticMeshComponent>(SkidMarkActor);
    SkidMarks->SetupAttachment(Root);
    SkidMarks->SetMobility(EComponentMobility::Movable);
    SkidMarks->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
    SkidMarks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SkidMarks->SetCastShadow(false);
    SkidMarks->RegisterComponent();
    // Engine basic material already supports instanced static mesh usage.
    if (auto* Rubber = SkidMarks->CreateDynamicMaterialInstance(0,
        LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"))))
    {
        Rubber->SetVectorParameterValue(TEXT("Color"),FLinearColor(.008f,.008f,.010f));
    }
    MudTracks = NewObject<UInstancedStaticMeshComponent>(SkidMarkActor);
    MudTracks->SetupAttachment(Root);
    MudTracks->SetMobility(EComponentMobility::Movable);
    MudTracks->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane")));
    MudTracks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    MudTracks->SetCastShadow(false);
    MudTracks->SetNumCustomDataFloats(1);
    MudTracks->RegisterComponent();
    if (auto* Soil = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/M_Mud.M_Mud")))
        Mud = MudTracks->CreateDynamicMaterialInstance(0,Soil);
}

int32 ASkyline::MudTrackCount() const
{
    return MudTracks ? MudTracks->GetInstanceCount() : 0;
}

void ASkyline::FeelGround()
{
    const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
    if (!Game || Drive->GetNumWheels()<4) return;
    for (int32 I=0; I<4; ++I)
    {
        const FWheelStatus& Wheel = Drive->GetWheelState(I);
        if (Wheel.bInContact && !Wheel.ContactPoint.IsNearlyZero()) Soft[I] = !Game->Map.Firm(FVector2D(Wheel.ContactPoint));
    }
    // One question for the whole car: which kind of road is it on?
    const FVector Here = GetActorLocation();
    const float Paved = FMath::Abs(Here.Y-Helsinki::Runway)<3000 && Here.X>-20000 && Here.X<320000 ? RoadSurface::Runway :
        Game->Track.Contains(Here) ? RoadSurface::Circuit : Game->Land.Own(FVector2D(Here)) ? RoadSurface::Street : RoadSurface::Lane;
    const FSimWeather& Sky = Game->Weather;
    const bool Roofed = Game->Falling().Covered(Here);
    const float Drained = Paved==RoadSurface::Runway ? LowSpots::Runway : Paved==RoadSurface::Circuit ? LowSpots::Circuit : 0.f;
    float Rough[4];
    Tire::FGround Ground[4];
    for (int32 I=0; I<4; ++I)
    {
        const bool Turf = Soft[I]>.5f;
        Rough[I] = Turf ? RoadSurface::Turf : Paved;
        auto& G = Ground[I];
        G.Soft = Soft[I];
        G.Winter = Sky.Frozen();
        G.Cold = FMath::Max(0.f,-Sky.TemperatureC());
        if (!Roofed)
        {
            const FVector P = Drive->GetWheelState(I).ContactPoint;
            const float Low = Turf ? 0.f : LowSpots::Low(P.X,P.Y);
            G.Water = Sky.Wetness;
            G.Pool = LowSpots::Water(Low,Sky.Pools,Drained);
            G.Snow = Turf ? Sky.Snow : LowSpots::Snow(Low,Sky.Road,Drained);
            G.Ice = Turf ? 0.f : LowSpots::Water(Low,Sky.Ice,Drained);
        }
        Puddle[I] = G.Pool;
        Snowy[I] = G.Snow;
        Icy[I] = G.Ice;
    }
    CastChecked<UR34Movement>(Drive)->SetGround(Ground,Rough);
}

int32 ASkyline::SkidMarkCount() const
{
    return SkidMarks ? SkidMarks->GetInstanceCount() : 0;
}

void ASkyline::PlaceMark(UInstancedStaticMeshComponent& Marks,const FTransform& Transform,int32 Limit,int32& Next,float Dug)
{
    int32 Index = Next;
    if (Marks.GetInstanceCount()<Limit) Index = Marks.AddInstance(Transform,true);
    else
    {
        Marks.UpdateInstanceTransform(Index,Transform,true,true,true);
        Next = (Next+1)%Limit;
    }
    if (Dug>=0) Marks.SetCustomDataValue(Index,0,Dug,true);
}

void ASkyline::UpdateSkidMarks()
{
    if (!SkidMarks || !MudTracks || Drive->GetNumWheels()<4) return;
    auto& Ground = *GetWorld()->GetAuthGameMode<ASimGameMode>();
    // Under the car tall plants go down, and the lawn right where the tyres stand.
    if (FMath::Max(FMath::Max(Soft[0],Soft[1]),FMath::Max(Soft[2],Soft[3]))>.5f)
    {
        const FVector2D Here(GetActorLocation()), Ahead(GetActorForwardVector());
        Ground.Trod.Brush(Here-Ahead*140,Here+Ahead*140,170);
        for (int32 I=0; I<4; ++I)
            if (const FWheelStatus& Wheel = Drive->GetWheelState(I); Soft[I]>.5f && Wheel.bInContact)
                Ground.Trod.Press(FVector2D(Wheel.ContactPoint)-Ahead*8,FVector2D(Wheel.ContactPoint)+Ahead*8,26,1,.5f);
    }
    // Rubber stays on hard ground when a tyre slides. Grass takes a track from any wheel, deeper when it slips.
    const float Speed = FMath::Abs(Drive->GetForwardSpeed());
    const float BrakeAssist = Drive->GetBrakeInput()*FMath::Clamp((Speed-450.f)/1200.f,0.f,1.f)*240.f;
    const float Wet = GetWorld()->GetAuthGameMode<ASimGameMode>()->Weather.Wetness;
    if (Mud && MudTrackCount()) Mud->SetScalarParameterValue(TEXT("Wetness"),Wet);
    for (int32 I=0; I<4; ++I)
    {
        FSkidTrail& Trail = SkidTrails[I];
        const FWheelStatus& Wheel = Drive->GetWheelState(I);
        // Fresh snow on the road takes a track too.
        const int32 Into = Soft[I]>.5f ? (Snowy[I]>.4f ? UTyreTrace::FieldSnow : UTyreTrace::Earth) : UTyreTrace::RoadSnow;
        const bool Muddy = Soft[I]>.5f || (Snowy[I]>.8f && Ground.Weather.Road>.7f);
        const float Slip = FMath::Sqrt(FMath::Square(Wheel.SlipMagnitude)+FMath::Square(Wheel.SkidMagnitude))+BrakeAssist;
        if (!Wheel.bInContact || Wheel.ContactPoint.IsNearlyZero() || (!Muddy && (Slip<95.f || Snowy[I]+Icy[I]>.4f)))
        {
            Trail.bActive = false;
            continue;
        }
        const FVector Point = Wheel.ContactPoint;
        if (!Trail.bActive || Trail.Muddy!=Muddy || Trail.Into!=Into)
        {
            Trail.LastPoint = Point;
            Trail.bActive = true;
            Trail.Muddy = Muddy;
            Trail.Into = Into;
            continue;
        }
        const FVector Delta = Point-Trail.LastPoint;
        const float Distance = Delta.Size2D();
        const float Dug = Muddy ? FMath::Clamp(.30f+.25f*Wet+Slip/450.f,0.f,1.f) : 0.f;
        if (Distance<(!Muddy ? 7.f : Slip>95 ? 14.f : 45.f)) continue;
        if (Distance > 350.f)
        {
            Trail.LastPoint = Point;
            continue;
        }
        const FRotator Along(FMath::RadiansToDegrees(FMath::Atan2(Delta.Z,Distance)),FMath::RadiansToDegrees(FMath::Atan2(Delta.Y,Delta.X)),0.);
        const FVector Centre = (Trail.LastPoint+Point)*.5f+FVector(0,0,1.65f);
        if (Muddy)
        {
            // A wheel going sideways ploughs a wider strip.
            const float Across = FMath::Abs(FMath::Sin(FMath::DegreesToRadians(Along.Yaw-GetActorRotation().Yaw)));
            Ground.Trod.Track(FVector2D(Trail.LastPoint),FVector2D(Point),26+20*Across,1,.55f+.4f*Dug);
            PlaceMark(*MudTracks,FTransform(Along,Centre,FVector((Distance+3)/100,(44+30*Across)/100,1)),MaxMudTracks,MudWriteIndex,Into+FMath::Min(Dug,.99f));
        }
        else PlaceMark(*SkidMarks,FTransform(Along,Centre,FVector((Distance+2)/100,.23,.0018)),MaxSkidMarks,SkidMarkWriteIndex);
        Trail.LastPoint = Point;
    }
}

void ASkyline::UpdateMotorSound(float Load)
{
    const bool Driven = GetController() || Rival;
    // The driver lifts while a gear goes in, which is when the recirculation valve is heard.
    const bool Shifting = Driven && !bClutchHeld && Drive->GetCurrentGear()!=Drive->GetTargetGear();
    MotorSound->TargetLoad.Store(Shifting ? 0.f : Load);
    MotorSound->TargetRPM.Store(Driven ? FMath::Clamp(Drive->GetEngineRotationSpeed(),900.f,8000.f) : 900.f);
    MotorSound->Running.Store(Systems.Running);
    MotorSound->Cranking.Store(Systems.Starter>0);
    MotorSound->Broken.Store(Systems.Broken);
    const auto* PC = UGameplayStatics::GetPlayerController(this,0);
    if (!PC || !PC->PlayerCameraManager) return;
    const FVector To = PC->PlayerCameraManager->GetCameraLocation()-GetActorLocation();
    const float Metres = To.Size()/100;
    const bool Own = PC->GetPawn()==this;
    const auto* Other = Own ? nullptr : Cast<ASkyline>(PC->GetPawn());
    MotorSound->Cabin.Store(Own && ViewIndex==2 ? 1.f : 0.f);
    MotorSound->Shut.Store(Other && Other->ViewIndex==2 ? 1.f : 0.f);
    MotorSound->Behind.Store(Own && ViewIndex==1 ? 0.f : .5f-.5f*FVector::DotProduct(To.GetSafeNormal(),GetActorForwardVector()));
    MotorSound->Distance.Store(Own && ViewIndex==2 ? 0.f : Metres);
    const float Fade = 1/(1+FMath::Max(0.f,Metres-7)/6)*FMath::Clamp((500-Metres)/200,0.f,1.f);
    MotorSound->TargetGain.Store(Own ? 1.f : Rival ? .7f*Fade : Fade);
}

void ASkyline::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    Input->BindKey(EKeys::M,IE_Pressed,this,&ASkyline::TogglePanel);
    Input->BindKey(EKeys::I,IE_Pressed,this,&ASkyline::Ignition);
    Input->BindKey(EKeys::Seven,IE_Pressed,this,&ASkyline::Puncture);
    Input->BindKey(EKeys::Eight,IE_Pressed,this,&ASkyline::Leak);
    Input->BindKey(EKeys::P,IE_Pressed,this,&ASkyline::Service);
    Input->BindKey(EKeys::L,IE_Pressed,this,&ASkyline::CycleLamps);
    Input->BindKey(EKeys::K,IE_Pressed,this,&ASkyline::FlipBeam);
    Input->BindKey(EKeys::Z,IE_Pressed,this,&ASkyline::SignalLeft);
    Input->BindKey(EKeys::X,IE_Pressed,this,&ASkyline::SignalRight);
    Input->BindKey(EKeys::B,IE_Pressed,this,&ASkyline::FlipHazard);
    Input->BindKey(EKeys::V,IE_Pressed,this,&ASkyline::CycleWipers);
    Input->BindKey(EKeys::E,IE_Pressed,this,&ASkyline::Up);
    Input->BindKey(EKeys::Q,IE_Pressed,this,&ASkyline::Down);
    Input->BindKey(EKeys::C,IE_Pressed,this,&ASkyline::View);
    Input->BindKey(EKeys::R,IE_Pressed,this,&ASkyline::ResetCar);
    Input->BindKey(EKeys::J,IE_Pressed,this,&ASkyline::ToggleCabinHud);
    Input->BindKey(EKeys::Tab,IE_Pressed,this,&ASkyline::Walk);
    Input->BindKey(EKeys::H,IE_Pressed,this,&ASkyline::RecenterLook);
    Input->BindKey(EKeys::LeftShift,IE_Pressed,this,&ASkyline::PressClutch);
    Input->BindKey(EKeys::LeftShift,IE_Released,this,&ASkyline::ReleaseClutch);
    Input->BindKey(EKeys::RightShift,IE_Pressed,this,&ASkyline::PressClutch);
    Input->BindKey(EKeys::RightShift,IE_Released,this,&ASkyline::ReleaseClutch);
}

void ASkyline::WorkWheel(float Dt)
{
    auto* Movement = CastChecked<UR34Movement>(Drive);
    auto& Desk = FControllers::Get();
    const auto* PC = Cast<APlayerController>(GetController());
    const bool Keys = !PC || Pilot.On || PC->IsInputKeyDown(EKeys::A) || PC->IsInputKeyDown(EKeys::D) || FMath::Abs(PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftX))>.1f;
    if (!Desk.Wheel() || Keys) Movement->SetColumn({});
    else
    {
        // Degree for degree with a wheel that turns far enough. A shorter one gets quicker towards its ends.
        constexpr float Lock = 33*14.5f;
        const float Turn = Desk.Value(EControl::Steer), Reach = FMath::Min(1.f,FSimSettings::Get().WheelTurn/2/Lock);
        Movement->SetColumn((Turn*Reach+(FSimSettings::Get().WheelTurn<700 ? 1-Reach : 0)*Turn*Turn*Turn)*33);
    }
    if (!PC || Pilot.On) { Bite = 1; return; }

    // The clutch takes up between a quarter and three quarters of its travel.
    if (Desk.Has(EControl::Clutch))
    {
        const float Foot = Desk.Value(EControl::Clutch);
        Bite = 1-FMath::SmoothStep(.25f,.75f,Foot);
        if (Foot>.75f && !bClutchHeld) { PressClutch(); KnockLeft = 1; }
        else if (Foot<.68f && bClutchHeld && KnockLeft>0) { ReleaseClutch(); KnockLeft = 0; }
    }
    else Bite = 1;
    if (const auto Gate = Desk.Gate())
    {
        const float Speed = Drive->GetForwardSpeed();
        if (bClutchHeld) { if (!((*Gate<0 && Speed>50) || (*Gate>0 && Speed<-50))) ClutchGear = *Gate; }
        else if (*Gate!=Drive->GetTargetGear()) Engage(*Gate);
    }

    // The motor. The rack turns the column 14.5 times less strongly, and the pump of the power steering does most of the rest, less so with speed.
    const auto& Wanted = FSimSettings::Get();
    const float Speed = FMath::Abs(Drive->GetForwardSpeed())/100, Fast = FMath::SmoothStep(2.f,30.f,Speed);
    const float Column = Movement->RackTorque()/14.5f*FMath::Lerp(.26f,.46f,Fast)*FMath::SmoothStep(.3f,3.f,Speed);
    WheelForce += (Column-WheelForce)*FMath::Min(1.f,Dt*110);
    // The hydraulics slow the rim down, which keeps it from swinging to and fro with nobody holding it.
    const float Rim = Desk.Value(EControl::Steer)*FMath::DegreesToRadians(Wanted.WheelTurn/2);
    RimRate += ((Dt>0 ? (Rim-LastRim)/Dt : 0)-RimRate)*FMath::Min(1.f,Dt*60);
    LastRim = Rim;
    // One wheel over a bump tugs at the rim.
    const FVector2D Hubs(Movement->Corner(0).Velocity,Movement->Corner(1).Velocity);
    const float Bumps = float(Hubs.X-Hubs.Y)*.9f;
    // Eight newton metres are full strength; beyond that it bends over instead of stopping dead.
    float Push = (WheelForce+Bumps*Wanted.RoadForce*2)/8*Wanted.Force*1.2f;
    Push = FMath::Tanh(Push)-FMath::Clamp(RimRate*Wanted.WheelDamping*.16f,-.25f,.25f);
    // Cheap motors do nothing at all below some strength.
    if (FMath::Abs(Push)>.003f) Push = FMath::Sign(Push)*(Wanted.LeastForce+(1-Wanted.LeastForce)*FMath::Abs(Push));
    // At the ends of the rack.
    if (Desk.Wheel())
        if (const float Degrees = Desk.Value(EControl::Steer)*Wanted.WheelTurn/2; FMath::Abs(Degrees)>33*14.5f+4) Push = -FMath::Sign(Degrees)*FMath::Min(1.f,(FMath::Abs(Degrees)-33*14.5f)/15);
    // Tyres that stand still are heavy to turn, more so without the pump.
    const float Rub = Wanted.WheelDamping*(.35f+.65f*(1-FMath::SmoothStep(.5f,6.f,Speed)))+(Systems.Running ? 0 : .5f);
    Desk.Feel(false,{Push,FMath::Min(1.f,Rub),0});
}

void ASkyline::Shift(int Direction)
{
    const float Speed = Drive->GetForwardSpeed();
    if (bClutchHeld)
    {
        // With the clutch pedal down the gearbox is open: preselect any gear
        // without engaging it, then release Shift to drop the clutch.
        const int Next = ClutchGear + Direction;
        if (Next < -1 || Next > 6) return;
        if ((Next < 0 && Speed > 50) || (Next > 0 && Speed < -50)) return;
        ClutchGear = Next;
        return;
    }
    Engage(Drive->GetCurrentGear()+Direction);
}

void ASkyline::Engage(int32 Next)
{
    const float Speed = Drive->GetForwardSpeed();
    const int Gear = Drive->GetCurrentGear();
    if (Gear != Drive->GetTargetGear() || Next < -1 || Next > 6) return;
    if ((Next < 0 && Speed > 50) || (Next > 0 && Speed < -50)) return;
    const float Ratio = Drive->TransmissionSetup.GetGearRatio(Next);
    if (FMath::Abs(Speed * Ratio) * 60 / (2 * PI * 32.66f) > Drive->EngineSetup.MaxRPM) return;
    // At rest Chaos may put the chassis to sleep before the transmission finishes a shift.
    CastChecked<UBoxComponent>(GetRootComponent())->WakeAllRigidBodies();
    Drive->SetSleeping(false);
    Drive->SetTargetGear(Next,FMath::Abs(Speed)<10);
}

void ASkyline::PressClutch()
{
    if (bClutchHeld) return;
    bClutchHeld = true;
    ClutchGear = Drive->GetTargetGear();
    if (ClutchGear < -1 || ClutchGear > 6) ClutchGear = Drive->GetCurrentGear();
    CastChecked<UBoxComponent>(GetRootComponent())->WakeAllRigidBodies();
    Drive->SetSleeping(false);
    // Neutral disconnects the engine so it can rev freely while the car coasts.
    Drive->SetTargetGear(0,true);
}

void ASkyline::ReleaseClutch()
{
    if (!bClutchHeld) return;
    bClutchHeld = false;
    const float Speed = Drive->GetForwardSpeed();
    int Gear = ClutchGear;
    if ((Gear < 0 && Speed > 50) || (Gear > 0 && Speed < -50)) Gear = 0;
    ClutchGear = 0;
    CastChecked<UBoxComponent>(GetRootComponent())->WakeAllRigidBodies();
    Drive->SetSleeping(false);
    Drive->SetTargetGear(Gear,FMath::Abs(Speed)<10);
}

namespace
{
    // Chase, bonnet, driver and front quarter views before the mouse turns them.
    const FVector ViewPosition[] = {{0,0,85},{85,30,72},{-35,34,63},{0,0,42}};
    const FRotator ViewRotation[] = {{-13,0,0},{-5,0,0},{-16,0,0},{-10,149,0}};
    const float ViewArm[] = {690,0,0,610};
}

void ASkyline::ApplyLookInput(float DeltaX, float DeltaY)
{
    const auto& Preferences = FSimSettings::Get();
    LookYaw += DeltaX*LookSensitivity*Preferences.Sensitivity;
    LookPitch += DeltaY*LookSensitivity*Preferences.Sensitivity*(Preferences.InvertY ? -1 : 1);
    if (ViewArm[ViewIndex]>0)
    {
        // Outside, the camera circles the car: all the way round, from just above the ground to nearly overhead.
        LookYaw = FRotator::NormalizeAxis(LookYaw);
        LookPitch = FMath::Clamp(LookPitch,-80.f-float(ViewRotation[ViewIndex].Pitch),3.f-float(ViewRotation[ViewIndex].Pitch));
    }
    else
    {
        LookYaw = FMath::Clamp(LookYaw,-150.f,150.f);
        LookPitch = FMath::Clamp(LookPitch,-55.f,50.f);
    }
}

void ASkyline::AimCamera(float Dt)
{
    // Behind the car the view swings back by itself once the mouse rests and the car is moving.
    if (ViewIndex==0 && LookIdle>2.5f && FMath::Abs(Drive->GetForwardSpeed())>500)
    {
        LookYaw = FMath::FInterpTo(LookYaw,0.f,Dt,2.5f);
        LookPitch = FMath::FInterpTo(LookPitch,0.f,Dt,2.5f);
    }
    const FRotator Base = ViewRotation[ViewIndex];
    Boom->SetRelativeRotation(FRotator(Base.Pitch+LookPitch,Base.Yaw+LookYaw,0));
}

void ASkyline::FeelMotion(float Dt)
{
    auto* PC = Cast<APlayerController>(GetController());
    if (!PC) return;
    const auto* Movement = CastChecked<UR34Movement>(Drive);
    FCameraFeel::FMotion Motion;
    Motion.Velocity = GetActorTransform().InverseTransformVectorNoScale(GetVelocity())/100;
    Motion.TurnRate = CastChecked<UBoxComponent>(GetRootComponent())->GetPhysicsAngularVelocityInDegrees().Z;
    Motion.Inside = Inside();
    Motion.Behind = ViewIndex==0;
    const float Speed = float(Motion.Velocity.Size());
    float Jolt = 0;
    for (int32 I=0; I<4 && I<Drive->GetNumWheels(); ++I)
    {
        const FR34Tire Tire = Movement->TireState(I);
        const FWheelStatus& Wheel = Drive->GetWheelState(I);
        Jolt = FMath::Max(Jolt,FMath::Abs(Movement->Corner(I).Velocity));
        if (!Wheel.bInContact) continue;
        const float Slip = FMath::Max(FMath::Abs(Tire.SlipRatio)/Tire::PeakSlipRatio,
            FMath::Abs(Tire.SlipAngle)/FMath::Max(1.f,float(FMath::RadiansToDegrees(Tire::PeakSlipAngle(Tire.Load)))));
        if (Speed>1 || FMath::Abs(Wheel.SlipMagnitude)>150) Motion.Slide = FMath::Max(Motion.Slide,FMath::Clamp((Slip-1)*.8f,0.f,1.f));
        Motion.Rough += Soft[I]*.25f*FMath::Min(1.f,Speed/14);
    }
    Motion.Rough = FMath::Min(1.f,Motion.Rough+.10f*FMath::Min(1.f,Speed/60));
    // Kerbs and landings come through the suspension; it settles for a moment after the car is set down.
    if (Jolt>.55f && GetWorld()->GetTimeSeconds()>Settled) Feel.Knock(FMath::Clamp((Jolt-.45f)*.42f,0.f,.65f));
    if (const int32 Gear = Drive->GetCurrentGear(); Gear!=FeltGear) { FeltGear = Gear; Feel.Click(.55f); }
    Feel.Advance(Motion,Dt);
    Camera->SetRelativeLocationAndRotation(Feel.Offset,Feel.Turn);
    ApplyFieldOfView();
    Feel.Rumble(PC,!PC->IsPaused() && !PC->bShowMouseCursor);
}

void ASkyline::RecenterLook()
{
    LookYaw = LookPitch = 0.f;
    Boom->SetRelativeRotation(ViewRotation[ViewIndex]);
}

void ASkyline::View()
{
    ViewIndex = (ViewIndex+1)%4;
    LookYaw = LookPitch = 0.f;
    Feel.Reset();
    Camera->SetRelativeLocationAndRotation(FVector::ZeroVector,FRotator::ZeroRotator);
    Boom->TargetArmLength = ViewArm[ViewIndex];
    Boom->SetRelativeLocation(ViewPosition[ViewIndex]);
    Boom->SetRelativeRotation(ViewRotation[ViewIndex]);
    ApplyFieldOfView();
    Camera->PostProcessSettings.bOverride_MotionBlurAmount = Inside();
    Camera->PostProcessSettings.MotionBlurAmount = 0.f;
}

void ASkyline::ApplyFieldOfView()
{
    const auto& Preferences = FSimSettings::Get();
    Camera->SetFieldOfView(ViewIndex==2 ? Preferences.DriverFov+Feel.Widen : ViewIndex==3 ? 59 : Preferences.ChaseFov+Feel.Widen);
}

bool ASkyline::Stopped() const
{
    auto* Chassis = CastChecked<UBoxComponent>(GetRootComponent());
    return Chassis->GetPhysicsLinearVelocity().Size() < 15 &&
        Chassis->GetPhysicsAngularVelocityInDegrees().Size() < 5;
}

bool ASkyline::CanEnter(const AWalker& Walker) const
{
    if (Rival || GetController() || !Stopped() || GetActorUpVector().Z < 0.8) return false;
    const FVector Position = Walker.GetActorLocation();
    const FVector Local = GetActorTransform().InverseTransformPosition(Position);
    const FVector Door = GetActorTransform().TransformPosition({0,Local.Y>0 ? 89. : -89.,30});
    if (FVector::DistSquared(Position, Door) > FMath::Square(155.)) return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(CarEntry), false, this);
    Query.AddIgnoredActor(&Walker);
    return !GetWorld()->LineTraceTestByChannel(Position,Door,ECC_Pawn,Query);
}

void ASkyline::Enter(AWalker& Walker)
{
    auto* PC = Cast<APlayerController>(Walker.GetController());
    if (!PC || !CanEnter(Walker)) return;
    Driver = &Walker;
    Walker.GetCharacterMovement()->StopMovementImmediately();
    Walker.GetCharacterMovement()->DisableMovement();
    Walker.SetActorEnableCollision(false);
    Walker.SetActorHiddenInGame(true);
    Walker.AttachToActor(this,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
    PC->Possess(this);
    Drive->SetHandbrakeInput(false);
    BlockedUntil = 0;
    UseDoor();
}

bool ASkyline::FindExit(FVector& Location) const
{
    const AWalker* Person = Driver ? Driver.Get() : GetDefault<AWalker>();
    const auto* Capsule = Person->GetCapsuleComponent();
    const float Half = Capsule->GetScaledCapsuleHalfHeight();
    const auto Shape = FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(),Half);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(CarExit),false,this);
    if (Driver) Query.AddIgnoredActor(Driver.Get());
    // Try the right-hand driver's door first. Sweep the entire path to avoid crossing walls.
    for (double Side : {1.,-1.})
    {
        const FVector Point = GetActorLocation()+Side*180*GetActorRightVector();
        FHitResult Floor;
        if (!GetWorld()->LineTraceSingleByChannel(Floor,Point+FVector(0,0,45),
            Point-FVector(0,0,115),ECC_Pawn,Query)) continue;
        if (Floor.ImpactNormal.Z < 0.8 || FMath::Abs(Floor.ImpactPoint.Z-GetActorLocation().Z+58)>30) continue;
        Location = Floor.ImpactPoint + FVector(0,0,Half+4);
        FVector Start = GetActorLocation();
        Start.Z = Location.Z;
        if (!GetWorld()->SweepTestByChannel(Start,Location,FQuat::Identity,ECC_Pawn,Shape,Query))
            return true;
    }
    return false;
}

FString ASkyline::ExitPrompt() const
{
    if (!Stopped()) return TEXT("Stop to exit");
    if (GetWorld()->GetTimeSeconds()<BlockedUntil) return TEXT("Exit blocked");
    return TEXT("Tab  Exit");
}

void ASkyline::Walk()
{
    auto* PC = Cast<APlayerController>(GetController());
    if (!PC || !Stopped()) return;
    FVector Location;
    if (!FindExit(Location))
    {
        BlockedUntil = GetWorld()->GetTimeSeconds()+2.5;
        return;
    }
    FRotator Facing = (GetActorLocation()-Location).Rotation();
    Facing.Pitch = 0;
    StepOut(Location,Facing);
}

void ASkyline::StepOut(FVector Location,FRotator Facing)
{
    auto* PC = Cast<APlayerController>(GetController());
    if (!PC) return;
    // Direct starts on the grid have no on-foot pawn yet.
    if (!Driver) Driver = GetWorld()->SpawnActor<AWalker>(Location,Facing);
    if (!Driver) return;
    Driver->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    Driver->SetActorLocationAndRotation(Location,Facing,false,nullptr,ETeleportType::TeleportPhysics);
    Driver->SetActorEnableCollision(true);
    Driver->SetActorHiddenInGame(false);
    Driver->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    ReleaseClutch();
    Drive->SetThrottleInput(0);
    Drive->SetBrakeInput(0);
    Drive->SetSteeringInput(0);
    Drive->SetHandbrakeInput(true);
    MotorSound->TargetLoad.Store(0);
    UseDoor();
    PC->Possess(Driver);
    PC->SetControlRotation(Facing);
}
void ASkyline::ResetCar()
{
    // On the circuit, go back to the nearest piece of road instead of reloading the world.
    const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
    const auto& Track = Game->Track;
    if (Game->Race && Game->Race->Holds(this)) 
    {
        if (Held) return;
        // Marshals get it running again, but the bodywork stays as it is.
        if (Owned && Game->Job) Game->Job->Charge(Damage->Mechanical() ? 500 : 0);
        PlaceAt(Game->Race->Rejoin(this));
        PatchUp();
    }
    else if (Game->Job) Game->Job->Tow();
    else if (Track.Contains(GetActorLocation()))
    {
        PlaceAt(Track.Pose(Track.Locate(GetActorLocation()).S,0,62));
        Repair();
    }
    else UGameplayStatics::OpenLevel(this,TEXT("/Engine/Maps/Entry"),true,TEXT("Drive"));
}

void ASkyline::PlaceAt(const FTransform& Pose)
{
    // Being set down is not a landing.
    Settled = GetWorld()->GetTimeSeconds()+.7;
    Contacts.Reset();
    LastVelocity = NowVelocity = LastSpin = FVector::ZeroVector;
    ReleaseClutch();
    auto* Chassis = CastChecked<UBoxComponent>(GetRootComponent());
    FVector Location = Pose.GetLocation();
    FQuat Lie = Pose.GetRotation();
    // Stand on the wheels along the slope. Dropped cars land with spinning wheels if the throttle is already down.
    FHitResult Ground;
    if (GetWorld()->LineTraceSingleByObjectType(Ground,Location+FVector(0,0,60),Location-FVector(0,0,200),
        FCollisionObjectQueryParams(ECC_TO_BITFIELD(ECC_WorldStatic)|ECC_TO_BITFIELD(ECC_WorldDynamic)),
        FCollisionQueryParams(SCENE_QUERY_STAT(PlaceCar),false,this)))
    {
        constexpr double RideHeight = 54;
        Location = Ground.ImpactPoint+RideHeight*Ground.ImpactNormal;
        Lie = FRotationMatrix::MakeFromZX(Ground.ImpactNormal,Pose.GetUnitAxis(EAxis::X)).ToQuat();
    }
    SetActorLocationAndRotation(Location,Lie,false,nullptr,ETeleportType::TeleportPhysics);
    Chassis->SetPhysicsLinearVelocity(FVector::ZeroVector);
    Chassis->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
    Drive->ResetVehicleState();
    Drive->SetTargetGear(1,true);
    Chassis->WakeAllRigidBodies();
    for (auto& Trail : SkidTrails) Trail.bActive = false;
}

void ASkyline::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (auto* PC = Cast<APlayerController>(GetController()); PC || Rival)
    {
        auto Axis = [PC](FKey Key, FKey Analog)
        {
            return !PC ? 0.f : PC->IsInputKeyDown(Key) ? 1.f : PC->GetInputAnalogKeyState(Analog);
        };
        // Pedals on the floor count beside the keys and the pad.
        const auto& Desk = FControllers::Get();
        const bool Own = PC && !Pilot.On;
        const float Foot = Own ? Desk.Value(EControl::Throttle) : 0.f, Stamp = Own ? FMath::Pow(Desk.Value(EControl::Brake),FSimSettings::Get().BrakeCurve) : 0.f;
        const float Pedal = Held ? 0.f : Pilot.On ? Pilot.Throttle : FMath::Max(Foot,Axis(EKeys::W,EKeys::Gamepad_RightTriggerAxis));
        const float Brake = Held ? 1.f : Pilot.On ? Pilot.Brake : FMath::Max(Stamp,Axis(EKeys::S,EKeys::Gamepad_LeftTriggerAxis));
        WorkWheel(DeltaSeconds);
        ApplySystems(DeltaSeconds,Pedal);
        const float Throttle = Systems.Running ? Pedal : 0.f;
        float Near = 1;
        if (const auto* Listener = PC ? nullptr : UGameplayStatics::GetPlayerPawn(this,0))
            Near = .8f/(1.f+FMath::Square(GetDistanceTo(Listener)/900.f));
        auto* Chassis = CastChecked<UBoxComponent>(GetRootComponent());
        if ((Throttle > 0 || bClutchHeld || Drive->GetTargetGear()!=Drive->GetCurrentGear()) &&
            !Chassis->IsAnyRigidBodyAwake()) Chassis->WakeAllRigidBodies();
        Drive->SetThrottleInput(Throttle);
        UpdateMotorSound(Throttle);
        Drive->SetBrakeInput(Brake);
        Drive->SetSteeringInput(Pilot.On || !PC ? Pilot.Steer : PC->IsInputKeyDown(EKeys::D) - PC->IsInputKeyDown(EKeys::A)
            + PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftX));
        Drive->SetHandbrakeInput(Held || (PC && (PC->IsInputKeyDown(EKeys::SpaceBar) || (Own && Desk.Value(EControl::Handbrake)>.4f))));
        if (PC)
        {
            float DeltaX = 0.f, DeltaY = 0.f;
            if (!PC->bShowMouseCursor) PC->GetInputMouseDelta(DeltaX,DeltaY);
            LookIdle = DeltaX || DeltaY ? 0 : LookIdle+DeltaSeconds;
            ApplyLookInput(DeltaX,DeltaY);
            if (!Posed) { AimCamera(DeltaSeconds); FeelMotion(DeltaSeconds); }
        }
        if (ScreechSound) ScreechSound->TargetGain.Store(Near);
    }
    else
    {
        if (bClutchHeld) ReleaseClutch();
        ApplySystems(DeltaSeconds,0);
        Drive->SetHandbrakeInput(true);
        UpdateMotorSound(0);
        float Attenuation = 0.f;
        if (const auto* Listener = UGameplayStatics::GetPlayerPawn(this,0))
        {
            const float Distance = GetDistanceTo(Listener);
            Attenuation = 1.f/(1.f+FMath::Square(Distance/350.f));
        }
        if (ScreechSound) ScreechSound->TargetGain.Store(Attenuation);
    }
    FeelGround();
    UpdateScreech(DeltaSeconds);
    UpdateRide(DeltaSeconds);
    UpdateSkidMarks();
    if (GetController()) GetWorld()->GetAuthGameMode<ASimGameMode>()->Track.Time(GetActorLocation(),GetWorld()->GetTimeSeconds(),GetActorQuat(),
        FString::Printf(TEXT("%s tyres, %s"),Tire::Kind(Setup.Compound).Name,GetWorld()->GetAuthGameMode<ASimGameMode>()->Weather.Frozen() ? TEXT("winter") : GetWorld()->GetAuthGameMode<ASimGameMode>()->Weather.Wetness>.3f ? TEXT("wet") : TEXT("dry")));
    DistanceKm += FMath::Abs(Drive->GetForwardSpeed())*DeltaSeconds/100000.f;
    UpdateInstruments();
    UpdateLamps(DeltaSeconds);
    UpdateGrime(DeltaSeconds);
    if (auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>(); Game && Systems.Running && FApp::CanEverRender())
    {
        const float Work = FMath::Clamp(Drive->GetEngineRotationSpeed()/7000,0.f,1.f)*(.35f+.65f*Drive->GetThrottleInput());
        // The gas is left behind by a moving car.
        const FVector Blow = GetActorForwardVector()*-(900+1800*Work)-GetVelocity()*.8+FVector(0,0,160);
        Game->Warm(GetActorTransform().TransformPosition(FVector(-229,-47,-29)),Blow.GetSafeNormal(),float(FMath::Clamp(Blow.Size()*.13,130.,420.)),.45f+.55f*Work);
    }
    if (const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>())
    {
        const FVector Wind = Game->Weather.Wind(2);
        const bool Dry = Game->Falling().Covered(GetActorLocation());
        Wipers.Update(WiperLever,Systems.Running,float(FVector::DotProduct(GetVelocity()/100-Wind,GetActorForwardVector())),
            Dry ? 0.f : Game->Weather.Rain,Dry ? 0.f : FMath::Max(Game->Weather.Wetness,.6f*Game->Weather.Snowing()),DeltaSeconds);
        for (int32 I=0; I<4 && I<Drive->GetNumWheels(); ++I)
        {
            const FWheelStatus& Wheel = Drive->GetWheelState(I);
            if (!Wheel.bInContact || Wheel.ContactPoint.IsNearlyZero()) continue;
            // Spinning wheels throw as much as rolling ones. Wet ground holds its dust.
            const float Spin = FMath::Max(0.f,Wheel.SlipMagnitude)*.6f, Wet = Dry ? 0.f : Game->Weather.Wetness;
            // Loose snow flies up as white as spray. A puddle is thrown aside in a sheet.
            const float Flies = FMath::Max3(Wet*(1-.6f*Soft[I]),Dry ? 0.f : .8f*Snowy[I],FMath::Min(1.f,1.5f*Puddle[I]));
            Trace->Fling(Wheel.ContactPoint,GetVelocity(),GetVelocity().Size()+Spin,Flies,Soft[I]*FMath::Max(0.f,1-2.5f*FMath::Max(Wet,Snowy[I])),
                I<2 ? .75f : 1.f,SprayDue[I],DeltaSeconds);
        }
    }
    for (int32 I=0; I<Wheels.Num() && I<Drive->Wheels.Num(); ++I)
    {
        auto* Wheel = Drive->Wheels[I].Get();
        const FR34Corner Corner = CastChecked<UR34Movement>(Drive)->Corner(I);
        const float Side = I%2 ? 1.f : -1.f;
        // Negative camber leans the top of either wheel towards the centreline.
        const FTransform Upright(FRotator(0,Wheel->GetSteerAngle(),0).Quaternion()
            * FQuat(FVector::ForwardVector,FMath::DegreesToRadians(Side*Corner.Camber)),
            Drive->WheelSetups[I].AdditionalOffset+FVector(Damage->Corners[I].Back+Corner.Shift,-Side*Damage->Corners[I].In,Corner.Travel));
        WheelUprights[I]->SetRelativeTransform(Upright);
        Wheels[I]->SetRelativeRotation(FRotator(Wheel->GetRotationAngle(),0,0));
        Suspension.Pose(I,Upright,Corner.Travel,FMath::DegreesToRadians(Wheel->GetRotationAngle()));
    }
}

void ASkyline::UpdateGrime(float Dt)
{
    const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
    if (!Game) return;
    const float Speed = float(GetVelocity().Size()/100), Km = Speed*Dt/1000, Grass = OnGrass();
    const bool Dry = Game->Falling().Covered(GetActorLocation());
    const float Wet = Dry ? 0.f : Game->Weather.Wetness, Rain = Dry ? 0.f : Game->Weather.Liquid();
    auto Grow = [](float& Value,float By) { Value += By*(1-Value); };
    // A clean car is plainly dusty after some fifty kilometres of road, or after one through a field.
    Grow(Grime[0],Km*(.02f+.9f*Grass)*(1+.6f*Wet));
    Grow(Grime[1],Km*Grass*(.6f+5*Wet));
    Grow(Grime[2],FMath::Abs(Drive->GetBrakeInput())*Speed*Dt/2600);
    Grow(Grime[3],Km*(.0006f+.05f*Grass));
    const float Wash = Rain*(.4f+FMath::Min(Speed/20,1.5f))*Dt;
    Grime[0] = FMath::Max(0.f,Grime[0]-Wash/160);
    Grime[1] = FMath::Max(0.f,Grime[1]-Wash/90);
    Grime[2] = FMath::Max(0.f,Grime[2]-Wash/900);
    bool Changed = false;
    for (int32 I=0; I<4; ++I) Changed |= FMath::Abs(Grime[I]-WearShown[I])>.005f;
    if (!Changed || !FApp::CanEverRender()) return;
    TInlineComponentArray<UMeshComponent*> Parts(this);
    // Wheels are measured from their hubs, not from the car.
    if (WearShown[0]<0) for (const auto& Wheel : Wheels)
    {
        TArray<USceneComponent*> Parts_;
        Wheel->GetChildrenComponents(true,Parts_);
        Parts_.Add(Wheel);
        for (auto* Part : Parts_) if (auto* Mesh = Cast<UMeshComponent>(Part)) Mesh->SetCustomPrimitiveDataFloat(5,1);
    }
    for (int32 I=0; I<4; ++I)
    {
        WearShown[I] = Grime[I];
        for (auto* Part : Parts) Part->SetCustomPrimitiveDataFloat(I,Grime[I]);
    }
}

bool ASkyline::HeadlampsLit() const
{
    const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
    const bool Used = GetController() || Rival || Held;
    return Headlamps==LampsOn || (Headlamps==Automatic && Used && Game && Game->LampsLit()>.35f);
}

void ASkyline::UpdateLamps(float Dt)
{
    if (!Lamps) return;
    // The stalk clicks back once the wheel has been turned that way and returned.
    if (Signal)
    {
        const float Angle = SteeringWheelAngle*Signal;
        SignalTurned = FMath::Max(SignalTurned,Angle);
        if (SignalTurned>95 && Angle<25) { Signal = 0; SignalTurned = 0; }
    }
    UCarLamps::FState State;
    State.On = HeadlampsLit();
    State.Main = MainBeam;
    State.Brake = Drive->GetBrakeInput()>.02f && (GetController() || Rival || Held);
    State.Back = Drive->GetCurrentGear()<0 && Systems.Running;
    State.Left = Hazard || Signal<0;
    State.Right = Hazard || Signal>0;
    const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
    State.Fog = State.On && Game && Game->Weather.Mist>.4f;
    for (int32 I=0; I<4; ++I) Lamps->Dead[I] = Damage->Lamps[I];
    Lamps->Set(State,Dt);
    // The dials are lit from behind with the lamps.
    const float Glow = State.On ? .32f : .14f;
    for (auto& Dial : Backlit) Dial->SetScalarParameterValue(TEXT("Glow"),Glow);
}

void ASkyline::UseDoor()
{
    if (!RideSound) return;
    ++RideSound->Opens;
    DoorAjar = .75f;
}

void ASkyline::UpdateRide(float Dt)
{
    const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
    const auto* PC = UGameplayStatics::GetPlayerController(this,0);
    if (!RideSound || !Game || !PC || !PC->PlayerCameraManager) return;
    auto& Ride = *RideSound;
    const bool Own = PC->GetPawn()==this, Dry = Game->Falling().Covered(GetActorLocation());
    const float Metres = float(FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(),GetActorLocation())/100);
    const bool Belted = Own && Inside();
    Ride.Cabin.Store(Belted ? 1.f : 0.f);
    Ride.Shut.Store(!Own && FSoundscape::Enclosed(GetWorld()) ? 1.f : 0.f);
    Ride.Distance.Store(Belted ? 0.f : Metres);
    Ride.Gain.Store(Dt<=0 ? 0.f : Belted ? 1.f : FMath::Min(1.f,7/FMath::Max(Metres,1.f))*FMath::Clamp((220-Metres)/80,0.f,1.f));
    Ride.Speed.Store(float(GetVelocity().Size()/100));
    Ride.Air.Store(float((GetVelocity()/100-Game->Weather.Wind(2)).Size()));
    Ride.Wet.Store(Dry ? 0.f : FMath::Max(Game->Weather.Wetness,(Puddle[0]+Puddle[1]+Puddle[2]+Puddle[3])/4));
    Ride.Rain.Store(Dry ? 0.f : Game->Weather.Liquid());
    Ride.Grass.Store(OnGrass());
    const auto* Movement = CastChecked<UR34Movement>(Drive);
    float Down = 0, Jolt = 0;
    for (int32 I=0; I<4 && I<Drive->GetNumWheels(); ++I)
    {
        const FR34Corner Corner = Movement->Corner(I);
        Down += Corner.Contact ? .25f : 0.f;
        Jolt = FMath::Max(Jolt,FMath::Abs(Corner.Velocity));
    }
    Ride.Touch.Store(Down);
    // Kerbs, joints and landings knock on the suspension.
    JoltRest -= Dt;
    if (Jolt>.55f && JoltRest<=0 && GetWorld()->GetTimeSeconds()>Settled) { JoltRest = .16f; Ride.Bump.Store(FMath::Clamp((Jolt-.4f)/2.2f,.05f,1.f)); }
    if (DoorAjar>0 && (DoorAjar -= Dt)<=0) ++Ride.Slams;
    // Rubber turning over at each end of the stroke.
    const FWiper& Blade = Wipers.Blades[0];
    const bool Wiping = Blade.Into<Blade.Beat;
    Ride.Wipe.Store(Wiping ? float(FMath::Abs(FMath::Sin(UE_DOUBLE_TWO_PI*Blade.Into/Blade.Beat))) : 0.f);
    const int32 Half = Wiping ? 1+(Blade.Into>.5*Blade.Beat) : 0;
    if (Half!=HeardStroke) { HeardStroke = Half; ++Ride.Turns; }
    if (Lamps && Lamps->Blinking()!=HeardBlink) { HeardBlink = !HeardBlink; ++(HeardBlink ? Ride.Ticks : Ride.Tocks); }
    const int32 Gear = Drive->GetCurrentGear();
    if (Gear!=HeardGear) { HeardGear = Gear; if (Own) ++Ride.Shifts; }
    const bool Pulled = Drive->GetHandbrakeInput();
    if (Pulled!=HeardBrake) { HeardBrake = Pulled; if (Own) ++(Pulled ? Ride.Tugs : Ride.Drops); }
    const int32 Stalks = int32(Headlamps)+8*MainBeam+16*Hazard+32*(Signal+1)+128*WiperLever;
    if (Stalks!=HeardStalks) { if (HeardStalks>=0) ++Ride.Knobs; HeardStalks = Stalks; }
}

void ASkyline::UpdateScreech(float DeltaSeconds)
{
    const auto* Movement = CastChecked<UR34Movement>(Drive);
    const float Speed = GetVelocity().Size2D()/100;
    const float Wet = GetWorld()->GetAuthGameMode<ASimGameMode>()->Weather.Wetness;
    float Target = 0, Tear = 0, Burn = 0;
    for (int32 I=0; I<4 && I<Drive->GetNumWheels(); ++I)
    {
        const FR34Tire Tire = Movement->TireState(I);
        const FWheelStatus& Wheel = Drive->GetWheelState(I);
        const float Load = Wheel.bInContact ? Tire.Load/Tire::NominalLoad : 0.f;
        // One is the edge of the grip, along and across the wheel together.
        const float Slide = Wheel.bInContact ? FMath::Sqrt(FMath::Square(Tire.SlipRatio/Tire::PeakSlipRatio)
            +FMath::Square(FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Tire.SlipAngle,-80.f,80.f)))/FMath::Tan(Tire::PeakSlipAngle(Tire.Load)))) : 0.f;
        const float Hard = Slide*(1-FMath::Min(1.f,Soft[I]+Snowy[I]+Icy[I]));
        // A wheel spinning on the spot squeals too.
        const float Moving = FMath::Max(Speed,FMath::Abs(Wheel.SlipMagnitude)/100);
        Burn = FMath::Max(Burn,Moving);
        Target = FMath::Max(Target,FTireSynth::Voice(Hard,Load,Moving,Wet));
        Tear = FMath::Max(Tear,Soft[I]*FMath::Clamp((Slide-1)/2,0.f,1.f));
        UpdateSmoke(I,Hard,Load,Wet,DeltaSeconds);
        if (ScreechSound) { ScreechSound->Slide[I].Store(Hard); ScreechSound->Load[I].Store(Load); }
    }
    TireScreechLevel = FMath::FInterpTo(TireScreechLevel,Target,DeltaSeconds,Target>TireScreechLevel ? 25.f : 9.f);
    if (TireScreechLevel < 0.002f) TireScreechLevel = 0.f;
    ScreechPeakLevel = FMath::Max(ScreechPeakLevel,TireScreechLevel);
    if (ScreechSound)
    {
        ScreechSound->Speed.Store(Burn);
        ScreechSound->Wet.Store(Wet);
        ScreechSound->Grass.Store(OnGrass());
        ScreechSound->Tear.Store(Tear);
        const auto* Viewer = Cast<ASkyline>(UGameplayStatics::GetPlayerPawn(this,0));
        ScreechSound->Cabin.Store(Viewer && Viewer->ViewIndex==2 ? 1.f : 0.f);
    }
}

void ASkyline::UpdateSmoke(int32 I,float Slide,float Load,float Wet,float Dt)
{
    const FWheelStatus& Wheel = Drive->GetWheelState(I);
    // Rubber smokes with the work done in the contact patch: how fast it is dragged, and how hard it is pressed.
    const float Drag = FMath::Sqrt(FMath::Square(Wheel.SlipMagnitude)+FMath::Square(Wheel.SkidMagnitude))/100;
    const float Work = Slide>1.15f ? FMath::Clamp((Drag-2.2f)/9,0.f,1.f)*FMath::Clamp(Load,0.f,1.6f)*FMath::Max(0.f,1-1.5f*Wet) : 0.f;
    Scorch[I] = FMath::FInterpTo(Scorch[I],Work,Dt,Work>Scorch[I] ? 3.5f : 5.f);
    SmokeDue[I] -= Dt;
    if (!Trace || Scorch[I]<.07f || Work<=0 || SmokeDue[I]>0 || Wheel.ContactPoint.IsNearlyZero()) return;
    const float Thick = FMath::Clamp(Scorch[I]*1.5f,0.f,1.f);
    SmokeDue[I] = FMath::Lerp(.10f,.035f,Thick);
    const FVector Going = GetVelocity();
    // A spinning wheel throws it backwards, a sliding one drags it along.
    const FVector Thrown = GetActorForwardVector()*-FMath::Clamp(Wheel.SlipMagnitude,-900.f,900.f)*.25f;
    Trace->Smoke(Wheel.ContactPoint+FMath::VRand()*9+FVector(0,0,14),Going*.22+Thrown+FMath::VRand()*55+FVector(0,0,55),
        FMath::Lerp(110.f,340.f,Thick)*FMath::FRandRange(.75f,1.25f),FMath::FRandRange(1.1f,1.8f)+1.5f*Thick,.16f+.55f*Thick);
}

void ASkyline::Service()
{
    if (Owned || !PanelOpen || !Stopped() || Systems.Running || Systems.Starter>0) return;
    Systems = {};
    CastChecked<UR34Movement>(Drive)->FitNewTires();
    Damage->Repair();
    Systems.Running = false;
    Systems.Coolant = Systems.Oil = 21;
}

FR34Setup ASkyline::Chosen()
{
    const auto& S = FSimSettings::Get();
    FR34Setup Out;
    Out.Compound = FMath::RoundToInt32(S.Tyres);
    Out.Pressure[0] = S.PressureF; Out.Pressure[1] = S.PressureR;
    Out.Spring[0] = S.SpringF; Out.Spring[1] = S.SpringR;
    Out.Damper[0] = S.DamperF; Out.Damper[1] = S.DamperR;
    Out.Bar[0] = S.BarF; Out.Bar[1] = S.BarR;
    Out.BrakeFront = S.BrakeF;
    return Out;
}

void ASkyline::Fit(const FR34Setup& New)
{
    auto* Movement = CastChecked<UR34Movement>(Drive);
    const bool Tyres = New.Compound!=Setup.Compound;
    Setup = New;
    Movement->SetSetup(New);
    if (Tyres) Movement->FitNewTires();
}

FR34Setup ASkyline::Wanted() const
{
    FR34Setup Out = Chosen();
    if (Compound) Out.Compound = *Compound;
    return Out;
}

void ASkyline::Load(const FCarWear& Wear)
{
    Owned = true;
    Compound = Wear.Compound;
    Fit(Wanted());
    CastChecked<UR34Movement>(Drive)->FitWorn(Wear.Parts);
    Damage->Restore(Wear.Body);
    Systems = {};
    Systems.Fuel = Wear.Fuel;
    Systems.Burnt = Wear.Clutch;
    for (int32 I=0; I<4; ++I) Grime[I] = Wear.Grime[I];
}

void ASkyline::Store(FCarWear& Wear) const
{
    Wear.Compound = Setup.Compound;
    Wear.Parts = CastChecked<UR34Movement>(Drive)->Wear();
    Wear.Body = Damage->Record();
    Wear.Fuel = Systems.Fuel;
    Wear.Clutch = Systems.Burnt;
    for (int32 I=0; I<4; ++I) Wear.Grime[I] = Grime[I];
}

void ASkyline::Repair()
{
    Damage->Repair();
    Contacts.Reset();
    Systems = {};
    // Washed and polished as well.
    for (int32 I=0; I<4; ++I) Grime[I] = I ? 0.f : .04f;
    CastChecked<UR34Movement>(Drive)->FitNewTires();
    for (int32 I=0; I<4; ++I) CastChecked<UR34Movement>(Drive)->TakeShock(I);
}

void ASkyline::PatchUp()
{
    Damage->Patch();
    Contacts.Reset();
    Systems.Leak = Systems.Puncture = Systems.Seized = false;
    Systems.Pressure = 2.3f;
    Systems.Coolant = FMath::Min(Systems.Coolant,88.f);
    Systems.Clutch = 90;
    if (!Owned) Systems.Burnt = 0;
    if (Owned && Systems.Fuel<3) Systems.Fuel = 3;
    Systems.Running = Systems.Fuel>0;
}

void ASkyline::Struck(AActor*,AActor* Other,FVector Impulse,const FHitResult& Hit)
{
    if (!Other || Other==this || Impulse.ContainsNaN() || FSimSettings::Get().Damage<.5f) return;
    FContact C;
    C.Point = Hit.ImpactPoint;
    C.Impulse = Impulse.Size()*.01;     // N s
    C.Normal = Impulse.GetSafeNormal();
    if (C.Normal.IsZero()) C.Normal = Hit.ImpactNormal;
    // Always from the obstacle into the car, which is convex enough to tell by its middle.
    if ((C.Normal|(GetActorLocation()-C.Point))<0) C.Normal *= -1;
    C.Ground = !Cast<ASkyline>(Other) && Hit.ImpactNormal.Z*FMath::Sign(GetActorLocation().Z-C.Point.Z)>.7;
    C.Other = Cast<ASkyline>(Other);
    Contacts.Add(C);
    // A tap at walking pace is about 1500 N s, a heavy crash 20000.
    if (GetWorld()->GetTimeSeconds()>Settled) Feel.Knock(float(FMath::Clamp(C.Impulse/14000,0.,1.)));
}

void ASkyline::ApplyDamage(float Dt)
{
    auto* Movement = CastChecked<UR34Movement>(Drive);
    const float Level = FSimSettings::Get().Damage;
    if (Contacts.Num() && Dt>0)
    {
        // Contacts facing the same way are one blow.
        const auto* Box = CastChecked<UBoxComponent>(GetRootComponent());
        const FVector Middle = Box->GetCenterOfMass();
        const FTransform& Body = GetActorTransform();
        const FVector Inertia = Box->GetInertiaTensor()*1e-4;     // kg m2
        for (int32 I=0; I<Contacts.Num(); ++I)
        {
            FContact Sum = Contacts[I];
            FVector Point = Sum.Point*FMath::Max(Sum.Impulse,1e-3);
            double Weight = FMath::Max(Sum.Impulse,1e-3);
            for (int32 J=Contacts.Num()-1; J>I; --J)
            {
                if ((Contacts[J].Normal|Sum.Normal)<.85) continue;
                const double W = FMath::Max(Contacts[J].Impulse,1e-3);
                Point += Contacts[J].Point*W;
                Weight += W;
                Sum.Impulse += Contacts[J].Impulse;
                Contacts.RemoveAt(J);
            }
            Sum.Point = Point/Weight;
            // Speed lost at the contact itself: off centre, part of the car's mass turns out of the way.
            const FVector Lever = Body.InverseTransformVectorNoScale(
                ((Sum.Point-Middle)*.01).Cross(Sum.Normal));
            const double Give = 1./Drive->Mass+Lever.X*Lever.X/FMath::Max(Inertia.X,1.)
                +Lever.Y*Lever.Y/FMath::Max(Inertia.Y,1.)+Lever.Z*Lever.Z/FMath::Max(Inertia.Z,1.);
            // Leaning on something is not a crash.
            double Speed = FMath::Max(0.,Sum.Impulse/(1+Bounce)-14*Drive->Mass*Dt)*Give;
            // Never harder than the car was actually moving in, as the solver also pushes overlaps apart.
            const FVector Arm = (Sum.Point-Middle)*.01;
            FVector Approach = LastVelocity+LastSpin.Cross(Arm);
            if (Sum.Other.IsValid()) Approach -= Sum.Other->LastVelocity;
            // Something else may have run into a standing car, though.
            const double Closing = -(Approach|Sum.Normal);
            const double Most = Closing>1 || Sum.Other.IsValid() ? FMath::Max(0.,Closing)*1.05+.3 : 25;
            Speed = FMath::Min(Speed,Most);
            const FVector Past = Box->GetPhysicsLinearVelocityAtPoint(Sum.Point);
            const double Sliding = FVector::VectorPlaneProject(Past,Sum.Normal).Size()*.01;
            Damage->Strike(Speed,Sliding,Sum.Point,Sum.Normal,Sum.Ground,Most);
        }
    }
    Contacts.Reset();
    // Read a little late by the other car, which may have ticked already; both keep one frame back.
    const auto* Shell = CastChecked<UBoxComponent>(GetRootComponent());
    LastVelocity = NowVelocity;
    NowVelocity = Shell->GetPhysicsLinearVelocity()*.01;
    LastSpin = Shell->GetPhysicsAngularVelocityInRadians();
    for (int32 I=0; I<4; ++I)
        if (const float Blow = Movement->TakeShock(I); Blow>0 && Level>.5f && GetWorld()->GetTimeSeconds()>Settled) Damage->Shock(I,Blow);
    Damage->Advance(Dt,FMath::Abs(Drive->GetForwardSpeed())*.01f,Systems.Running,Systems.Coolant);
    // Bodywork only: the car looks wrecked and drives as new.
    const bool Full = Level>1.5f;
    FR34Damage State;
    if (Full) Damage->Publish(State);
    Movement->SetDamage(State);
    Systems.Holed = Full && Damage->Radiator>.03f ? .12f+.6f*Damage->Radiator : 0.f;
    Systems.Cooler = Full ? Damage->Intercooler : 0.f;
    Systems.Broken = Full ? Damage->Engine : 0.f;
}

void ASkyline::WorkClutch(float Dt,float Throttle)
{
    const int32 Gear = Drive->GetCurrentGear();
    const float Turn = FMath::Abs(Drive->GetForwardSpeed()*Drive->TransmissionSetup.GetGearRatio(Gear))/32.66f;
    RoadRevs = Gear ? Turn*30/PI : 0;
    const bool Full = FSimSettings::Get().Damage>1.5f;
    if (!Full) { Systems.Clutch = 90; Systems.Burnt = 0; LastGear = Gear; return; }
    float Slip = 0, Jolt = 0;
    if (Gear && Systems.Running)
    {
        // The plate has to bring the engine to the gearbox's speed when a gear goes in.
        if (!LastGear) Jolt = .5f*.32f*FMath::Square((FreeRevs-RoadRevs)*PI/30);
        // Below pulling away revs the engine runs ahead of the wheels.
        Slip = FMath::Max(0.f,900+2300*Throttle+3000*(1-Bite)*Throttle-RoadRevs)*PI/30*Throttle;
        Damage->OverRev(Dt,RoadRevs);
    }
    else if (!Gear) FreeRevs = Drive->GetEngineRotationSpeed();
    Systems.SlipClutch(Dt,Drive->EngineSetup.MaxTorque*.6f*Throttle,Slip,Jolt);
    LastGear = Gear;
}

void ASkyline::ApplySystems(float Dt,float Throttle)
{
    ApplyDamage(Dt);
    WorkClutch(Dt,Throttle);
    const auto& Weather = GetWorld()->GetAuthGameMode<ASimGameMode>()->Weather;
    const float Before = Systems.Fuel;
    Systems.Advance(Dt,Throttle,FMath::Abs(Drive->GetForwardSpeed())*.01f,Weather.TemperatureC(),
        Drive->GetEngineRotationSpeed());
    Systems.Fuel = FMath::Max(0.f,Systems.Fuel-(Before-Systems.Fuel)*(Use-1));
    // The workshop is open except while racing.
    if (const auto* Race = GetWorld()->GetAuthGameMode<ASimGameMode>()->Race.Get(); !Rival && (!Race || Race->Phase==ARace::EPhase::Lights))
        if (const FR34Setup Want = Wanted(); !(Want==Setup)) Fit(Want);
    const float Power = Systems.Power()*Systems.ClutchGrip()*Bite;
    if (Power!=LastPower)
    {
        Drive->SetMaxEngineTorque(Drive->EngineSetup.MaxTorque*Power);
        LastPower = Power;
    }
    // Summer asphalt runs well above the air; rain brings it back down.
    Tire::FEnvironment Env;
    Env.Air = Weather.TemperatureC();
    Env.Water = Weather.Wetness;
    Env.Winter = Weather.Frozen();
    Env.Use = Use;
    Env.Road = Env.Air+(Weather.Season==FSimWeather::Summer ? 15.f : Weather.Frozen() ? 1.f : 6.f)*(1.f-FMath::Max3(Weather.Rain,Weather.Mist,Weather.Wetness))-2.f*Weather.Wetness;
    RoadTemperature = Env.Road;
    // A puncture loses gas; the tyre model turns that into less pressure and grip.
    CastChecked<UR34Movement>(Drive)->SetTireEnvironment(Env,
        FMath::Clamp((Systems.Pressure+1.013f)/3.313f-(Systems.Puncture ? (2.3f-Systems.Pressure)*.12f : 0.f),0.f,1.f));
    FR34Air Air;
    const FVector Gust = Weather.Wind(1);
    Air.Wind = FVector(Gust.X,Gust.Y,Gust.Z);
    Air.Density = Aero::Density(Weather.TemperatureC(),Weather.PressureHpa(),Weather.HumidityPct());
    const auto* Traffic = GetWorld()->GetAuthGameMode<ASimGameMode>()->Traffic.Get();
    Air.Wake = Traffic ? Traffic->Wake(GetActorLocation(),GetActorForwardVector()) : 0.f;
    if (const auto* Race = GetWorld()->GetAuthGameMode<ASimGameMode>()->Race.Get()) Air.Wake = FMath::Max(Air.Wake,Race->Wake(this));
    Air.Wing = FMath::RoundToInt(FSimSettings::Get().RearWing);
    CastChecked<UR34Movement>(Drive)->SetAirEnvironment(Air);
}

void ASkyline::DrawSystems(AHUD& Hud,float Width) const
{
    const auto& S = Systems;
    // The weakest and hottest corner decide the warning.
    const auto* Movement = CastChecked<UR34Movement>(Drive);
    float Braking = 1, Disc = 0, Fluid = 0, Pad = Brake::NewPad;
    for (int32 I=0; I<4; ++I)
    {
        const Brake::FState B = Movement->BrakeState(I);
        // Cold pads are normal; only heat, boiling and wear count as a fault.
        if (B.Surface>420 || B.Vapour>.02f || B.Pad<1) Braking = FMath::Min(Braking,Brake::Effectiveness(B));
        Disc = FMath::Max(Disc,B.Surface);
        Fluid = FMath::Max(Fluid,B.Fluid);
        Pad = FMath::Min(Pad,B.Pad);
    }
    const bool Hurt = Damage->Mechanical() && FSimSettings::Get().Damage>1.5f && (PanelOpen || FSimSettings::Get().CarPanels);
    const bool Hot = S.ClutchGrip()<.97f;
    const bool Warn = Hurt || Hot || S.Leak || S.Puncture || Braking<.95f || !S.Running || S.Fuel<5;
    const float X = Width-363;
    Hud.DrawRect(FLinearColor(.005f,.017f,.034f,.9f),X,107,343,PanelOpen ? 235+(Hurt ? 20+Damage->Faults().Num()*15 : 0) : 30);
    Hud.DrawText(FString::Printf(TEXT("M   R34      %s     %.2f L     %s"),S.Status(),S.Fuel,
        S.Leak ? TEXT("LEAK") : S.Puncture ? TEXT("FLAT") : Hot ? TEXT("CLUTCH") : Hurt ? TEXT("DAMAGE") : Braking<.95f ? TEXT("FADE") : TEXT("")),
        Warn ? FLinearColor::Yellow : FLinearColor::White,X+10,115);
    if (!PanelOpen) return;
    auto Row = [&](float Y,const FString& Line) { Hud.DrawText(Line,FLinearColor::White,X+10,Y); };
    Row(137,FString::Printf(TEXT("Water %.0f C   Oil %.0f C   Power %.0f%%  %s"),S.Coolant,S.Oil,S.Power()*100,S.Leak ? TEXT("COOLANT LEAK") : TEXT("")));
    Row(157,FString::Printf(TEXT("Discs %.0f C   Fluid %.0f C   Pads %.1f mm"),Disc,Fluid,Pad));
    Row(177,FString::Printf(TEXT("Road %.0f C   Clutch %.0f C, %.0f%%   %s"),RoadTemperature,S.Clutch,S.ClutchGrip()*100,
        S.Puncture ? TEXT("FRONT RIGHT PUNCTURE") : TEXT("")));
    Row(199,TEXT("I  Ignition     7  Puncture     8  Coolant leak"));
    Row(219,TEXT("P  Repair and refuel when stopped, engine off"));
    Row(243,TEXT("Suspension    travel mm    tire load N    camber"));
    const TCHAR* Names[] = {TEXT("FL"),TEXT("FR"),TEXT("RL"),TEXT("RR")};
    for (int32 I=0; I<4; ++I)
    {
        const FR34Corner C = Movement->Corner(I);
        Row(259+I*14,FString::Printf(TEXT("%s    %+4.0f    %5.0f    %+.1f"),Names[I],C.Travel*10,C.TireLoad,C.Camber));
    }
    const Aero::FForces Air = Movement->AeroState();
    Row(319,FString::Printf(TEXT("Air %3.0f km/h   drag %4.0f N   down %3.0f / %3.0f N"),
        Air.AirSpeed*3.6f,FMath::Abs(Air.X),Air.FrontDown,Air.RearDown));
    if (!Hurt) return;
    Hud.DrawText(TEXT("Crash damage"),FLinearColor::Yellow,X+10,342);
    const auto Faults = Damage->Faults();
    for (int32 I=0; I<Faults.Num(); ++I) Row(358+I*15,Faults[I]);
}

void ASkyline::DrawTires(AHUD& Hud,float Width,float Height) const
{
    const auto* Movement = CastChecked<UR34Movement>(Drive);
    const float X = Width-248, Y = Height-336;
    Hud.DrawRect(FLinearColor(.005f,.017f,.034f,.82f),X,Y,228,176);
    // Blue is cold, green is in the working range, red is overheating.
    const auto Heat = [](float T)
    {
        const FLinearColor Cold(.05f,.22f,.75f), Good(.04f,.5f,.1f), Warm(.8f,.5f,.02f), Hot(.8f,.04f,.02f);
        return T<60 ? FMath::Lerp(Cold,Good,FMath::Clamp((T-20)/40,0.f,1.f)) : T<95 ? Good :
            T<120 ? FMath::Lerp(Good,Warm,(T-95)/25) : FMath::Lerp(Warm,Hot,FMath::Clamp((T-120)/40,0.f,1.f));
    };
    for (int32 I=0; I<4; ++I)
    {
        const FR34Tire T = Movement->TireState(I);
        const float BoxX = X+8+(I%2)*114, BoxY = Y+6+(I/2)*85;
        for (int32 Zone=0; Zone<3; ++Zone)
        {
            // Inner edges face each other across the car.
            const int32 Shown = I%2 ? Zone : 2-Zone;
            Hud.DrawRect(Heat(T.State.Tread[Shown]),BoxX+Zone*12,BoxY,11,42);
            Hud.DrawText(FString::Printf(TEXT("%.0f"),T.State.Tread[Shown]),FLinearColor::White,BoxX+Zone*13-1,BoxY+43,nullptr,.75f);
        }
        // Remaining tread as a bar.
        const float Left = Tire::Depth(T.State)/Tire::NewDepth;
        Hud.DrawRect(FLinearColor(.1f,.1f,.1f),BoxX+38,BoxY,4,42);
        Hud.DrawRect(Left>.2f ? FLinearColor::White : FLinearColor::Red,BoxX+38,BoxY+42*(1-Left),4,42*Left);
        Hud.DrawText(FString::Printf(TEXT("%.2f bar"),Tire::PressureBar(T.State)),
            Tire::PressureBar(T.State)<1.7f ? FLinearColor::Red : FLinearColor::White,BoxX+46,BoxY,nullptr,.85f);
        Hud.DrawText(FString::Printf(TEXT("core %.0f"),T.State.Carcass),Heat(T.State.Carcass+10),BoxX+46,BoxY+14,nullptr,.85f);
        const bool Sliding = FMath::Abs(T.SlipRatio)>.16f || FMath::Abs(T.SlipAngle)>9;
        Hud.DrawText(FString::Printf(TEXT("mu %.2f"),T.Friction),Sliding ? FLinearColor::Yellow : FLinearColor::White,
            BoxX+46,BoxY+28,nullptr,.85f);
        const TCHAR* Wear = T.State.FlatSpot>.1f ? TEXT("FLAT SPOT") : T.State.Blister>.05f ? TEXT("BLISTER") :
            T.State.Graining>.15f ? TEXT("GRAINING") : T.Abs ? TEXT("ABS") : nullptr;
        if (Wear) Hud.DrawText(Wear,FLinearColor::Yellow,BoxX+46,BoxY+43,nullptr,.75f);
        const Brake::FState B = Movement->BrakeState(I);
        const FLinearColor Glow = B.Surface<420 ? FLinearColor(.75f,.8f,.85f) : B.Surface<600 ?
            FLinearColor(1,.6f,.05f) : FLinearColor(1,.12f,.02f);
        Hud.DrawText(FString::Printf(TEXT("disc %.0f%s"),B.Surface,B.Vapour>.02f ? TEXT("  BOIL") : TEXT("")),
            B.Vapour>.02f ? FLinearColor::Red : Glow,BoxX,BoxY+54,nullptr,.75f);
    }
}
