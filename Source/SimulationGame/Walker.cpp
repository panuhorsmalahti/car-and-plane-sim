#include "Walker.h"
#include "Airliner.h"
#include "UseTarget.h"
#include "Camera/CameraComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Skyline.h"
#include "EngineUtils.h"

AWalker::AWalker()
{
    auto* Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Eyes"));
    Camera->SetupAttachment(GetRootComponent());
    Camera->SetRelativeLocation(FVector(0, 0, 72));
    Camera->bUsePawnControlRotation = true;
    // Keep the doorway and driveway at a consistent exposure as the lamp switches.
    auto& Exposure = Camera->PostProcessSettings;
    Exposure.bOverride_AutoExposureMethod = true;
    Exposure.AutoExposureMethod = AEM_Manual;
    Exposure.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
    Exposure.AutoExposureApplyPhysicalCameraExposure = false;
    Exposure.bOverride_AutoExposureBias = true;
    Exposure.AutoExposureBias = 0.75f;
    BaseEyeHeight = 72;
    bUseControllerRotationYaw = true;
    GetCharacterMovement()->MaxWalkSpeed = 145;
    GetCharacterMovement()->bEnablePhysicsInteraction = false;
}

void AWalker::RemoveControls()
{
    if (Controls)
    {
        if (auto* PC = Cast<APlayerController>(GetController()))
        {
            if (auto* System = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
                System->RemoveMappingContext(Controls);
        }
        Controls = nullptr;
    }
}

void AWalker::EndPlay(const EEndPlayReason::Type Reason)
{
    RemoveControls();
    Super::EndPlay(Reason);
}

void AWalker::UnPossessed()
{
    RemoveControls();
    Super::UnPossessed();
}

void AWalker::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    Input->BindKey(EKeys::Tab, IE_Pressed, this, &AWalker::EnterVehicle);
    RemoveControls();
    auto* PC = CastChecked<APlayerController>(GetController());
    auto* System = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer());
    if (!System) return;

    auto* Bindings = CastChecked<UEnhancedInputComponent>(Input);
    Controls = NewObject<UInputMappingContext>(this);
    auto* Walk = NewObject<UInputAction>(Controls);
    Walk->ValueType = EInputActionValueType::Axis2D;
    auto* Mouse = NewObject<UInputAction>(Controls);
    Mouse->ValueType = EInputActionValueType::Axis2D;
    auto* Interact = NewObject<UInputAction>(Controls);
    Interact->ValueType = EInputActionValueType::Boolean;

    // Keyboard keys contribute on X. Swizzle forward/back onto Y.
    auto MapWalk = [&](FKey Key, bool ForwardAxis, bool Negative)
    {
        auto& Mapping = Controls->MapKey(Walk, Key);
        if (Negative) Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(Controls));
        if (ForwardAxis) Mapping.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(Controls));
    };
    MapWalk(EKeys::W, true, false);
    MapWalk(EKeys::S, true, true);
    MapWalk(EKeys::A, false, true);
    MapWalk(EKeys::D, false, false);
    Controls->MapKey(Mouse, EKeys::Mouse2D);
    Controls->MapKey(Interact, EKeys::E);
    Bindings->BindAction(Walk, ETriggerEvent::Triggered, this, &AWalker::Move);
    Bindings->BindAction(Mouse, ETriggerEvent::Triggered, this, &AWalker::Look);
    Bindings->BindAction(Interact, ETriggerEvent::Started, this, &AWalker::Use);
    System->AddMappingContext(Controls, 0);
}

void AWalker::Move(const FInputActionValue& Value)
{
    const FVector2D Axis = Value.Get<FVector2D>();
    AddMovementInput(GetActorForwardVector(), Axis.Y);
    AddMovementInput(GetActorRightVector(), Axis.X);
}

void AWalker::Look(const FInputActionValue& Value)
{
    const FVector2D Delta = Value.Get<FVector2D>();
    AddControllerYawInput(Delta.X * 0.1);
    AddControllerPitchInput(-Delta.Y * 0.1);
}

AUseTarget* AWalker::Focus() const
{
    FVector Start;
    FRotator Rotation;
    GetActorEyesViewPoint(Start, Rotation);
    FHitResult Hit;
    const FVector End = Start + Rotation.Vector() * 225;
    GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility,
        FCollisionQueryParams(SCENE_QUERY_STAT(UseTrace), false, this));
    return Cast<AUseTarget>(Hit.GetActor());
}

void AWalker::Use()
{
    if (auto* Target = Focus()) Target->ActivateTarget();
}

ASkyline* AWalker::NearbyCar() const
{
    for (TActorIterator<ASkyline> It(GetWorld()); It; ++It)
        if (It->CanEnter(*this)) return *It;
    return nullptr;
}

AAirliner* AWalker::NearbyJet() const
{
    for (TActorIterator<AAirliner> It(GetWorld()); It; ++It)
        if (It->CanBoard(*this)) return *It;
    return nullptr;
}

void AWalker::EnterVehicle()
{
    if (auto* Car = NearbyCar()) Car->Enter(*this);
    else if (auto* Jet = NearbyJet()) Jet->Board(*this);
}
