#include "Skyline.h"
#include "SimGameMode.h"
#include "SimSettings.h"
#include "R34MirrorLayout.h"
#include "VehicleArt.h"
#include "ProceduralMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"

void ASkyline::BuildMirrors(const FVehicleArt& Art,FVector Road)
{
    for (const FR34MirrorDefinition& Definition : R34Mirrors)
    {
        TArray<TPair<FName,UMaterialInstanceDynamic*>> Materials;
        auto* Surface = Art.MountSoft(Definition.Layer,GetRootComponent(),Road+Definition.Origin,
            Definition.Rotation,&Materials);
        Surface->SetCastShadow(false);
        MirrorSurfaces.Add(Surface);
        if (!FApp::CanEverRender() || Rival) continue;

        auto* Image = NewObject<UTextureRenderTarget2D>(this);
        Image->ClearColor = FLinearColor(.025f,.028f,.03f);
        Image->InitCustomFormat(Definition.Convex ? 640 : 768,Definition.Convex ? 384 : 224,
            PF_FloatRGBA,true);
        Image->UpdateResourceImmediate(true);
        auto* Capture = NewObject<USceneCaptureComponent2D>(this);
        Capture->SetupAttachment(GetRootComponent());
        Capture->CaptureSource = SCS_FinalColorHDR;
        Capture->PostProcessSettings = Camera->PostProcessSettings;
        Capture->PostProcessSettings.bOverride_MotionBlurAmount = true;
        Capture->PostProcessSettings.MotionBlurAmount = 0;
        // The eye's own exposure, set at each capture.
        Capture->PostProcessSettings.bOverride_AutoExposureMethod = true;
        Capture->PostProcessSettings.AutoExposureMethod = AEM_Manual;
        Capture->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
        Capture->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure = false;
        Capture->PostProcessSettings.bOverride_AutoExposureBias = true;
        Capture->TextureTarget = Image;
        Capture->bCaptureEveryFrame = false;
        Capture->bCaptureOnMovement = false;
        Capture->bAlwaysPersistRenderingState = true;
        Capture->bUseCustomProjectionMatrix = true;
        // A mirror is a few hundred pixels wide. Leave out what cannot be told apart at that size,
        // since each capture otherwise costs much of a full frame.
        Capture->ShowFlags.SetLumenGlobalIllumination(false);
        Capture->ShowFlags.SetLumenReflections(false);
        Capture->ShowFlags.SetContactShadows(false);
        Capture->ShowFlags.SetVolumetricFog(false);
        Capture->ShowFlags.SetBloom(false);
        Capture->ShowFlags.SetLensFlares(false);
        Capture->ShowFlags.SetMotionBlur(false);
        Capture->LODDistanceFactor = 2.f;
        Capture->MaxViewDistanceOverride = 150000.f;
        Capture->bOverride_CustomNearClippingPlane = true;
        Capture->RegisterComponent();
        for (const auto& Pair : Materials)
        {
            if (Pair.Key!=FName(TEXT("mirror:glass"))) continue;
            Pair.Value->SetTextureParameterValue(TEXT("Road"),Image);
            Pair.Value->SetScalarParameterValue(TEXT("Reflectance"),Definition.Convex ? .87f : .91f);
        }
        if (Definition.Convex) SideMirrors.Add(Capture);
        else RearView = Capture;
    }
    // Suppress recursive reflections in all three views.
    if (RearView)
    {
        for (const auto& Surface : MirrorSurfaces)
        {
            RearView->HideComponent(Surface);
            for (const auto& Capture : SideMirrors) Capture->HideComponent(Surface);
        }
    }
}

bool ASkyline::CaptureMirror(int32 Index,const FVector& Eye)
{
    auto* Surface = MirrorSurfaces[Index].Get();
    auto* Capture = Index==0 ? RearView.Get() : SideMirrors[Index-1].Get();
    const auto& Definition = R34Mirrors[Index];
    const FVector Origin = Surface->GetComponentLocation();
    const FVector Normal = -Surface->GetForwardVector();
    const FVector Right = -Surface->GetRightVector();
    const FVector Up = Surface->GetUpVector();
    const FVector ToEye = Eye-Origin;
    const double Distance = FVector::DotProduct(ToEye,Normal);
    if (Distance<5. || Distance<ToEye.Size()*.12) return false;

    // Reflect the eye across the mirror. Its off-axis frustum passes through
    // the physical aperture, with additional field of view for convex glass.
    const FVector VirtualEye = Eye-2*Distance*Normal;
    const FVector ToCenter = Origin-VirtualEye;
    const double CenterX = FVector::DotProduct(ToCenter,Right);
    const double CenterY = FVector::DotProduct(ToCenter,Up);
    const double HalfWidth = Definition.Width*.5*Definition.FieldScale;
    const double HalfHeight = Definition.Height*.5*Definition.FieldScale;
    const double Near = Distance+.8;
    Capture->SetWorldLocationAndRotation(VirtualEye,FRotationMatrix::MakeFromXZ(Normal,Up).Rotator());
    // Reversed Z infinite projection. Clip at the glass plane so the shell
    // and geometry between the virtual camera and aperture cannot obscure it.
    Capture->CustomProjectionMatrix = FMatrix(
        FPlane(Distance/HalfWidth,0,0,0),
        FPlane(0,Distance/HalfHeight,0,0),
        FPlane(-CenterX/HalfWidth,-CenterY/HalfHeight,0,1),
        FPlane(0,0,Near,0));
    Capture->CustomNearClippingPlane = Near;
    // The picture in the glass has been exposed once. Take the eye's part out again, or it would count twice.
    const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
    const float Stops = Game ? Game->Sight.Stops+Game->Sight.Extra : 0.f;
    Capture->PostProcessSettings.AutoExposureBias = FEyesight::Base+Stops;
    for (int32 I=0; I<Surface->GetNumMaterials(); ++I)
        if (auto* Glass = Cast<UMaterialInstanceDynamic>(Surface->GetMaterial(I)))
            Glass->SetScalarParameterValue(TEXT("Reflectance"),(Definition.Convex ? .87f : .91f)*FMath::Pow(2.f,-Stops));
    Capture->CaptureScene();
    return true;
}

void ASkyline::UpdateMirrors()
{
    if (!FSimSettings::Get().Mirrors) return;
    if (!RearView || SideMirrors.Num()!=2 || MirrorSurfaces.Num()!=3) return;
    auto* PC = GetWorld()->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager) return;
    const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
    const double Now = GetWorld()->GetTimeSeconds();
    // Never more than one capture in a frame, and none for glass that is not on screen.
    auto Seen = [&](int32 Index) { return Now-MirrorSurfaces[Index]->GetLastRenderTimeOnScreen()<.25; };
    if (GetController() && Inside())
    {
        if (Now>=NextMirror && Seen(0))
        {
            CaptureMirror(0,Eye);
            NextMirror = Now+1./20.;
        }
        else if (Now>=NextSideMirror)
        {
            if (!Seen(NextSide+1)) NextSide = 1-NextSide;
            if (Seen(NextSide+1))
            {
                CaptureMirror(NextSide+1,Eye);
                NextSide = 1-NextSide;
                NextSideMirror = Now+1./20.;
            }
        }
    }
    else if (FVector::DistSquared(Eye,GetActorLocation())<FMath::Square(900.) && Now>=NextExteriorCapture)
    {
        // From outside the glass is small, so a slow refresh is enough.
        for (int32 Try=0; Try<3; ++Try)
        {
            const int32 Index = NextExteriorMirror;
            NextExteriorMirror = (NextExteriorMirror+1)%3;
            if (!Seen(Index)) continue;
            CaptureMirror(Index,Eye);
            NextExteriorCapture = Now+1./8.;
            break;
        }
    }
}
