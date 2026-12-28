#include "SimGameMode.h"
#include "SimSettings.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureCube.h"
#include "Engine/World.h"
#include "Scalability.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"

// Light, sky, air and lens. A photographed high dynamic range sky (Tools/Art/photo_assets.py) is the backdrop
// and lights the world; the sun in it is replaced by a real light at the same place in the sky.
// Levels are relative: the photographs are scaled to a mean sky of one, and the sun gives about four times
// the light of a clear sky on level ground.
namespace
{
    constexpr float ClearSky = .47f, CloudySky = .68f, SunLevel = 11.f;
    // The backdrop is a sheet at an unreachable distance. Above the photographed clouds the computed sky takes over.
    constexpr double BackdropCeiling = 210000;
}

void ASimGameMode::BuildDaylight()
{
    auto* World = GetWorld();
    // The elevation of the sun in the photograph, at the yaw the picture was turned to.
    auto* Sun = World->SpawnActor<ADirectionalLight>(FVector(0,0,900),FRotator(-47.9,25,0));
    Sun->GetLightComponent()->SetMobility(EComponentMobility::Movable);
    Sunlight = CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
    Sunlight->SetIntensity(SunLevel);
    Sunlight->SetLightColor(FLinearColor(1.f,.962f,.905f));
    Sunlight->SetLightSourceAngle(.53f);
    // Traced in screen space where the shadow map is too coarse: under cars, sills, tyres and window frames.
    Sunlight->ContactShadowLength = .045f;
    Sunlight->SetAtmosphereSunLight(true);
    Sunlight->SetEnableLightShaftBloom(true);
    Sunlight->SetBloomScale(.035f);
    Sunlight->SetBloomThreshold(.6f);
    auto* Atmosphere = NewObject<USkyAtmosphereComponent>(Sun);
    Atmosphere->RegisterComponent();

    SkyLight[0] = LoadObject<UTextureCube>(nullptr,TEXT("/Game/Environment/Photo/T_LightClear.T_LightClear"));
    SkyLight[1] = LoadObject<UTextureCube>(nullptr,TEXT("/Game/Environment/Photo/T_LightOvercast.T_LightOvercast"));
    Ambient = World->SpawnActor<ASkyLight>(FVector(0,0,600),FRotator::ZeroRotator)->GetLightComponent();
    Ambient->SetMobility(EComponentMobility::Movable);
    Ambient->SourceType = SLS_SpecifiedCubemap;
    Ambient->CubemapResolution = 256;
    Ambient->bLowerHemisphereIsBlack = false;     // the photograph has sunlit ground painted below its horizon
    Ambient->SetIntensity(ClearSky);
    // Shade on a clear day reads cooler than the light, not blue: the eye adapts to it.
    Ambient->SetLightColor(FLinearColor(1.f,.93f,.80f));
    // Even a closed corner gets some light bounced in.
    Ambient->SetMinOcclusion(.38f);
    Ambient->OcclusionMaxDistance = 900.f;
    Ambient->SetCubemap(SkyLight[0]);
    Ambient->MarkRenderStateDirty();

    auto* Air = World->SpawnActor<AExponentialHeightFog>();
    Air->SetActorLocation(FVector::ZeroVector);
    Haze = Air->GetComponent();
    Haze->SetMobility(EComponentMobility::Movable);

    auto* Lens = World->SpawnActor<APostProcessVolume>();
    Lens->bUnbound = true;
    Grade = Lens;
    auto& Look = Lens->Settings;
#define SET(Name,Value) Look.bOverride_##Name = true; Look.Name = Value
    // Filmic curve: deep but open blacks, a long shoulder that keeps colour in bright clouds and paint.
    SET(FilmSlope,.90f); SET(FilmToe,.61f); SET(FilmShoulder,.30f); SET(FilmBlackClip,.0f); SET(FilmWhiteClip,.04f);
    SET(WhiteTemp,6250.f);
    SET(ColorSaturation,FVector4(1.09,1.09,1.09,1));
    SET(ColorContrast,FVector4(1.09,1.09,1.09,1));
    // Slightly warm light against slightly cool shade.
    SET(ColorGainHighlights,FVector4(1.02,1.0,.965,1));
    SET(ColorGainShadows,FVector4(.96,1.0,1.05,1));
    // The eye opens to a dark cabin and closes to the sky in the same picture.
    SET(LocalExposureHighlightContrastScale,.80f);
    SET(LocalExposureShadowContrastScale,.72f);
    SET(LocalExposureDetailStrength,1.08f);
    SET(BloomMethod,BM_SOG); SET(BloomIntensity,.38f); SET(BloomThreshold,-1.f);
    SET(LensFlareIntensity,0.f);
    SET(VignetteIntensity,.30f);
    SET(FilmGrainIntensity,.06f);
    SET(AmbientOcclusionIntensity,.55f); SET(AmbientOcclusionRadius,45.f); SET(AmbientOcclusionPower,1.6f);
    SET(ScreenSpaceReflectionIntensity,100.f); SET(ScreenSpaceReflectionQuality,75.f); SET(ScreenSpaceReflectionMaxRoughness,.45f);
    SET(MotionBlurMax,2.5f); SET(MotionBlurTargetFPS,30); SET(MotionBlurPerObjectSize,.3f);
    SET(LumenSceneLightingQuality,1.f); SET(LumenSceneViewDistance,20000.f); SET(LumenMaxTraceDistance,12000.f);
    SET(LumenMaxRoughnessToTraceReflections,.36f);
#undef SET

    if (!FApp::CanEverRender()) return;
    if (auto* Base = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/M_Sky.M_Sky")))
    {
        Backdrop = NewObject<UStaticMeshComponent>(Sun);
        Backdrop->SetMobility(EComponentMobility::Movable);
        Backdrop->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
        Backdrop->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Backdrop->SetCastShadow(false);
        Backdrop->bAffectDistanceFieldLighting = false;
        Backdrop->bAffectDynamicIndirectLighting = false;
        Backdrop->SetUsingAbsoluteLocation(true);
        Backdrop->SetUsingAbsoluteRotation(true);
        Backdrop->SetUsingAbsoluteScale(true);
        Backdrop->SetWorldScale3D(FVector(160000));
        Backdrop->RegisterComponent();
        SkyLook = Backdrop->CreateDynamicMaterialInstance(0,Base);
        const FVector Way = -Sunlight->GetForwardVector();
        SkyLook->SetVectorParameterValue(TEXT("Sun"),FLinearColor(Way.X,Way.Y,Way.Z,0));
    }
    Clouds = NewObject<UVolumetricCloudComponent>(Sun);
    Clouds->SetMobility(EComponentMobility::Movable);
    Clouds->SetMaterial(LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst")));
    Clouds->SetViewSampleCountScale(.5f);
    Clouds->SetVisibility(false);
    Clouds->RegisterComponent();
    UpdateDaylight();
}

void ASimGameMode::UpdateDaylight()
{
    if (!Haze) return;
    const float Cover = FMath::Min(1.f,Weather.Rain+.7f*Weather.Mist);
    const float Level = FMath::Lerp(ClearSky,CloudySky,Cover);
    Sunlight->SetIntensity(SunLevel*(1-.95f*Cover));
    Ambient->SetIntensity(Level);
    // Filtering a new blend for reflections takes a moment, so it moves in steps.
    const float Step = FMath::RoundToFloat(Cover*16)/16;
    if (Step!=SkyBlend && SkyLight[0] && SkyLight[1])
    {
        SkyBlend = Step;
        if (Step<=0) Ambient->SetCubemap(SkyLight[0]);
        else Ambient->SetCubemapBlend(SkyLight[0],SkyLight[1],Step);
    }
    // Air: a kilometre-deep clear haze that pales the distance, thickened near the ground by rain and mist.
    Haze->SetFogDensity(.0008f+.030f*Weather.Rain+.16f*Weather.Mist);
    Haze->SetFogHeightFalloff(.0075f+.04f*Weather.Rain+.65f*Weather.Mist);
    // The colours of the photographed horizon.
    Haze->SetFogInscatteringColor(FMath::Lerp(FLinearColor(.86f,1.f,1.27f),FLinearColor(.60f,.64f,.71f),Cover)*Level*.92f);
    Haze->SetDirectionalInscatteringColor(FLinearColor(1.f,.86f,.66f)*(.55f*Level*(1-Cover)));
    Haze->SetDirectionalInscatteringExponent(9);
    Haze->SetDirectionalInscatteringStartDistance(20000);
    Haze->SetFogMaxOpacity(FMath::Lerp(.93f,1.f,Cover));
    if (Pavement) Pavement->SetScalarParameterValue(TEXT("Wetness"),Weather.Wetness);
    if (Grade)
    {
        // The highest level of Global illumination traces light through the scene (Lumen), at about twice the cost of a frame.
        // Below it the sky light is blocked by distance fields and the screen reflects itself.
        const bool Trace = (Scalability::GetQualityLevels().GlobalIlluminationQuality>=4);
        auto& Look = Grade->Settings;
        Look.bOverride_DynamicGlobalIlluminationMethod = Look.bOverride_ReflectionMethod = true;
        Look.DynamicGlobalIlluminationMethod = Trace ? EDynamicGlobalIlluminationMethod::Lumen : EDynamicGlobalIlluminationMethod::None;
        Look.ReflectionMethod = Trace ? EReflectionMethod::Lumen : EReflectionMethod::ScreenSpace;
        const float Blur = FSimSettings::Get().MotionBlur;
        Grade->Settings.bOverride_MotionBlurAmount = true;
        Grade->Settings.MotionBlurAmount = .7f*Blur;
    }
    if (!SkyLook) return;
    SkyLook->SetScalarParameterValue(TEXT("Cover"),Cover);
    SkyLook->SetScalarParameterValue(TEXT("Level"),Level);
    const auto* PC = GetWorld()->GetFirstPlayerController();
    if (PC && PC->PlayerCameraManager) Sward.Follow(*this,PC->PlayerCameraManager->GetCameraLocation());
    const bool High = PC && PC->PlayerCameraManager && PC->PlayerCameraManager->GetCameraLocation().Z>BackdropCeiling;
    if (Backdrop->GetVisibleFlag()==High)
    {
        Backdrop->SetVisibility(!High);
        Clouds->SetVisibility(High);
    }
    if (High)
    {
        Clouds->SetLayerBottomAltitude(2.4f-1.6f*Cover);
        Clouds->SetLayerHeight(.65f+2.f*Cover);
    }
}
