#include "Skyline.h"
#include "SkylineSound.h"
#include "Components/AudioComponent.h"
#include "Camera/CameraComponent.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/BoxComponent.h"
#include "Components/InputComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"

UR34RearWheel::UR34RearWheel(const FObjectInitializer& Init) : Super(Init)
{
    AxleType = EAxleType::Rear;
    WheelRadius = 32.66f; // 245/40 R18
    WheelWidth = 24.5f;
    bAffectedByEngine = true;
    bAffectedByHandbrake = true;
    bABSEnabled = true;
    MaxBrakeTorque = 1200;
    SpringRate = 480;
    SpringPreload = 100;
    SuspensionDampingRatio = 0.65f;
    SuspensionMaxDrop = 10;
    SuspensionMaxRaise = 9;
    WheelLoadRatio = 0.85f;
    FrictionForceMultiplier = 1.6f;
}

UR34FrontWheel::UR34FrontWheel(const FObjectInitializer& Init) : Super(Init)
{
    AxleType = EAxleType::Front;
    bAffectedByHandbrake = false;
    bAffectedBySteering = true;
    MaxSteerAngle = 33;
    MaxBrakeTorque = 2100;
    SpringRate = 540;
}

ASkyline::ASkyline()
{
    PrimaryActorTick.bCanEverTick = true;
    auto* Chassis = CreateDefaultSubobject<UBoxComponent>(TEXT("Chassis"));
    SetRootComponent(Chassis);
    Chassis->InitBoxExtent(FVector(226,87,37));
    Chassis->SetCollisionProfileName(TEXT("Vehicle"));
    Chassis->SetSimulatePhysics(true);
    Chassis->SetUseCCD(true);
    Drive = CreateDefaultSubobject<UChaosWheeledVehicleMovementComponent>(TEXT("Drive"));
    Drive->SetUpdatedComponent(Chassis);
    Drive->Mass = 1560;
    Drive->ChassisWidth = 178;
    Drive->ChassisHeight = 136;
    Drive->bEnableCenterOfMassOverride = true;
    Drive->CenterOfMassOverride = FVector(13,0,-4);
    Drive->DragCoefficient = 0.35f;
    Drive->DownforceCoefficient = 0.08f;
    Drive->bReverseAsBrake = false;
    Drive->bThrottleAsBrake = false;
    Drive->SteeringSetup.SteeringType = ESteeringType::Ackermann;
    Drive->DifferentialSetup.DifferentialType = EVehicleDifferential::AllWheelDrive;
    Drive->DifferentialSetup.FrontRearSplit = 0.7f;

    auto& Motor = Drive->EngineSetup;
    Motor.MaxRPM = 8000;
    Motor.EngineIdleRPM = 900;
    Motor.MaxTorque = 392;
    auto* Curve = Motor.TorqueCurve.GetRichCurve();
    Curve->Reset();
    Curve->AddKey(0,0.42f);
    Curve->AddKey(1800,0.55f);
    Curve->AddKey(3200,0.84f);
    Curve->AddKey(4400,1.f);
    Curve->AddKey(5500,0.9f);
    Curve->AddKey(6800,0.738f);
    Curve->AddKey(8000,0.56f);
    auto& Box = Drive->TransmissionSetup;
    Box.bUseAutomaticGears = false;
    Box.ForwardGearRatios = {3.827f,2.36f,1.685f,1.312f,1.f,0.793f};
    Box.ReverseGearRatios = {3.28f};
    Box.FinalRatio = 3.545f;
    Box.GearChangeTime = 0.24f;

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
    Camera->PostProcessSettings.bOverride_AutoExposureMethod = true;
    Camera->PostProcessSettings.AutoExposureMethod = AEM_Manual;
    Camera->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
    Camera->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure = false;
    Camera->PostProcessSettings.bOverride_AutoExposureBias = true;
    Camera->PostProcessSettings.AutoExposureBias = -0.25f;
}

UPawnMovementComponent* ASkyline::GetMovementComponent() const { return Drive; }

void ASkyline::BeginPlay()
{
    Super::BeginPlay();
    BuildBody();
    Drive->SetUseAutomaticGears(false);
    Drive->SetTargetGear(1,true);
    MotorSound = NewObject<USkylineSound>(this);
    UGameplayStatics::SpawnSoundAttached(MotorSound,GetRootComponent(),NAME_None,
        FVector::ZeroVector,EAttachLocation::KeepRelativeOffset,true);
}

void ASkyline::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    Input->BindKey(EKeys::E,IE_Pressed,this,&ASkyline::Up);
    Input->BindKey(EKeys::Q,IE_Pressed,this,&ASkyline::Down);
    Input->BindKey(EKeys::C,IE_Pressed,this,&ASkyline::View);
    Input->BindKey(EKeys::R,IE_Pressed,this,&ASkyline::ResetCar);
    Input->BindKey(EKeys::Tab,IE_Pressed,this,&ASkyline::Walk);
}

void ASkyline::Shift(int Direction)
{
    const int Gear = Drive->GetCurrentGear();
    const int Next = Gear + Direction;
    if (Gear != Drive->GetTargetGear() || Next < -1 || Next > 6) return;
    const float Speed = Drive->GetForwardSpeed();
    if ((Next < 0 && Speed > 50) || (Next > 0 && Speed < -50)) return;
    const float Ratio = Drive->TransmissionSetup.GetGearRatio(Next);
    if (FMath::Abs(Speed * Ratio) * 60 / (2 * PI * 32.66f) > Drive->EngineSetup.MaxRPM) return;
    // At rest Chaos may put the chassis to sleep before the transmission finishes a shift.
    CastChecked<UBoxComponent>(GetRootComponent())->WakeAllRigidBodies();
    Drive->SetSleeping(false);
    Drive->SetTargetGear(Next,FMath::Abs(Speed)<10);
}

void ASkyline::View()
{
    Hood = !Hood;
    Boom->TargetArmLength = Hood ? 0 : 690;
    Boom->SetRelativeLocation(Hood ? FVector(85,30,72) : FVector(0,0,85));
    Boom->SetRelativeRotation(FRotator(Hood ? -5 : -13,0,0));
}

void ASkyline::Walk() { UGameplayStatics::OpenLevel(this,TEXT("/Engine/Maps/Entry")); }
void ASkyline::ResetCar() { UGameplayStatics::OpenLevel(this,TEXT("/Engine/Maps/Entry"),true,TEXT("Drive")); }

void ASkyline::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (auto* PC = Cast<APlayerController>(GetController()))
    {
        auto Axis = [PC](FKey Key, FKey Analog)
        {
            return PC->IsInputKeyDown(Key) ? 1.f : PC->GetInputAnalogKeyState(Analog);
        };
        const float Throttle = Axis(EKeys::W,EKeys::Gamepad_RightTriggerAxis);
        auto* Chassis = CastChecked<UBoxComponent>(GetRootComponent());
        if ((Throttle > 0 || Drive->GetTargetGear()!=Drive->GetCurrentGear()) &&
            !Chassis->IsAnyRigidBodyAwake()) Chassis->WakeAllRigidBodies();
        Drive->SetThrottleInput(Throttle);
        MotorSound->TargetLoad.Store(Throttle);
        MotorSound->TargetRPM.Store(FMath::Clamp(Drive->GetEngineRotationSpeed(),900.f,8000.f));
        Drive->SetBrakeInput(Axis(EKeys::S,EKeys::Gamepad_LeftTriggerAxis));
        Drive->SetSteeringInput(PC->IsInputKeyDown(EKeys::D) - PC->IsInputKeyDown(EKeys::A)
            + PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftX));
        Drive->SetHandbrakeInput(PC->IsInputKeyDown(EKeys::SpaceBar));
    }
    for (int32 I=0; I<Wheels.Num() && I<Drive->Wheels.Num(); ++I)
    {
        auto* Wheel = Drive->Wheels[I].Get();
        Wheels[I]->SetRelativeLocationAndRotation(Drive->WheelSetups[I].AdditionalOffset
            + FVector(0,0,Wheel->GetSuspensionOffset()), FRotator(Wheel->GetRotationAngle(),Wheel->GetSteerAngle(),0));
    }
}
