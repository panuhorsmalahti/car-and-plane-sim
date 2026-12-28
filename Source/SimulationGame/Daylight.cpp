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
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"

// Light, sky, air and lens. A photographed high dynamic range sky (Tools/Art/photo_assets.py) is the backdrop
// and lights the world; the sun in it is replaced by a real light at the same place in the sky.
// Levels are relative: the photographs are scaled to a mean sky of one, and the sun gives about four times
// the light of a clear sky on level ground.
namespace
{
    constexpr float ClearSky = .47f, CloudySky = .68f;
}

void ASimGameMode::BuildDaylight()
{
    auto* World = GetWorld();
    // The elevation of the sun in the photograph, at the yaw the picture was turned to.
    auto* Sun = World->SpawnActor<ADirectionalLight>(FVector(0,0,900),FRotator(-47.9,25,0));
    Sun->GetLightComponent()->SetMobility(EComponentMobility::Movable);
    Sunlight = CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
    Sunlight->SetLightColor(FLinearColor(1.f,.962f,.905f));
    Sunlight->SetLightSourceAngle(.53f);
    // Traced in screen space where the shadow map is too coarse: under cars, sills, tyres and window frames.
    Sunlight->ContactShadowLength = .045f;
    Sunlight->SetAtmosphereSunLight(true);
    Sunlight->SetEnableLightShaftBloom(true);
    Sunlight->SetBloomScale(.035f);
    Sunlight->SetBloomThreshold(.6f);
    // The moon takes over once the sun has gone. Only one of the two shines at a time.
    auto* Moon = World->SpawnActor<ADirectionalLight>(FVector(0,0,950),FRotator(-35,0,0));
    Moonlight = CastChecked<UDirectionalLightComponent>(Moon->GetLightComponent());
    Moonlight->SetMobility(EComponentMobility::Movable);
    Moonlight->SetLightColor(FLinearColor(.60f,.74f,1.f));
    Moonlight->SetLightSourceAngle(.53f);
    Moonlight->SetAtmosphereSunLight(false);
    Moonlight->ContactShadowLength = .045f;
    Moonlight->SetVisibility(false);
    auto* Atmosphere = NewObject<USkyAtmosphereComponent>(Sun);
    Atmosphere->RegisterComponent();

    WorldState = LoadObject<UMaterialParameterCollection>(nullptr,TEXT("/Game/Environment/MPC_World.MPC_World"));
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
    // The nearest 160 metres are lit in depth, so that trees and lamps cut beams into mist, rain and the low sun.
    Haze->SetVolumetricFog(true);
    Haze->SetVolumetricFogDistance(16000);
    Haze->SetVolumetricFogScatteringDistribution(.55f);
    Haze->SetVolumetricFogAlbedo(FColor(236,240,246));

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
    // Rooms seen at a daylight exposure would be black without more than one honest bounce.
    SET(LumenDiffuseColorBoost,1.7f); SET(LumenSkylightLeaking,.05f); SET(LumenFullSkylightLeakingDistance,1500.f);
    SET(LumenMaxRoughnessToTraceReflections,.36f);
#undef SET

    if (!FApp::CanEverRender()) return;
    if (auto* Hot = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/M_Heat.M_Heat")))
    {
        Shimmer = UMaterialInstanceDynamic::Create(Hot,this);
        Look.AddBlendable(Shimmer,0.f);
    }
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
    }
    Clouds = NewObject<UVolumetricCloudComponent>(Sun);
    Clouds->SetMobility(EComponentMobility::Movable);
    Clouds->SetMaterial(LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/M_Clouds.M_Clouds")));
    Clouds->SetViewSampleCountScale(2.f);
    if (auto* Shade = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/M_CloudShade.M_CloudShade")))
    {
        Sunlight->SetLightFunctionMaterial(Shade);
        Sunlight->SetLightFunctionFadeDistance(3000000.f);
    }
    Clouds->SetVisibility(false);
    Clouds->RegisterComponent();
    UpdateDaylight();
}

void ASimGameMode::ShowHeat(float Sun)
{
    const auto* PC = GetWorld()->GetFirstPlayerController();
    if (!Shimmer || !Grade || !PC || !PC->PlayerCameraManager) { Jets.Reset(); return; }
    const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
    // Seen size decides.
    Jets.Sort([&](const FHotJet& A,const FHotJet& B) { return A.Strength*A.Length/(FVector::Dist(A.At,Eye)+200)>B.Strength*B.Length/(FVector::Dist(B.At,Eye)+200); });
    static const FName At[] = {TEXT("At0"),TEXT("At1"),TEXT("At2")}, Way[] = {TEXT("Way0"),TEXT("Way1"),TEXT("Way2")};
    bool Any = Sun>.01f;
    for (int32 I=0; I<3; ++I)
    {
        const bool Has = Jets.IsValidIndex(I) && Jets[I].Strength>.01f && FVector::Dist(Jets[I].At,Eye)<Jets[I].Length*30+500;
        FLinearColor Mouth(0,0,0,0), Blow(1,0,0,100);
        if (Has)
        {
            Mouth = FLinearColor(FVector3f(Jets[I].At-Eye)); Mouth.A = Jets[I].Strength;
            Blow = FLinearColor(FVector3f(Jets[I].Way)); Blow.A = Jets[I].Length;
        }
        Any |= Has;
        Shimmer->SetVectorParameterValue(At[I],Mouth);
        Shimmer->SetVectorParameterValue(Way[I],Blow);
    }
    Jets.Reset();
    FHitResult Under;
    const bool Known = Sun>.01f && GetWorld()->LineTraceSingleByObjectType(Under,Eye,Eye-FVector(0,0,1500),FCollisionObjectQueryParams(ECC_WorldStatic));
    Shimmer->SetScalarParameterValue(TEXT("Ground"),Known ? Sun : 0.f);
    Shimmer->SetScalarParameterValue(TEXT("Up"),Known ? float(Eye.Z-Under.ImpactPoint.Z) : 1e5f);
    // Costs nothing while no hot air is in sight, and at the lowest level of effects.
    Grade->Settings.WeightedBlendables.Array[0].Weight = Any && Scalability::GetQualityLevels().EffectsQuality>0 ? 1.f : 0.f;
}

void ASimGameMode::UpdateDaylight()
{
    if (!Haze) return;
    const float Cover = FMath::Min(1.f,Weather.Rain+.7f*Weather.Mist);
    const FSunClock::FLook Look = Clock.Look();
    const FVector Way = Clock.Sun(), Moon = Clock.Moon();
    const float Dark = Clock.Dark(), High = Clock.Height();
    // How much of the photographed daylight is left. Its own sun sat at 48 degrees.
    const float Day = FMath::SmoothStep(16.f,34.f,High);
    auto Peak = [](const FLinearColor& C) { return FMath::Max3(C.R,C.G,C.B); };
    const float Share = Peak(Look.Shade)/ClearSky;                      // light from the sky, against a clear afternoon
    const float Level = FMath::Lerp(ClearSky,CloudySky,Cover)*Share;
    const float SunPeak = Peak(Look.Sun);
    Sunlight->SetWorldRotation((-Way).Rotation());
    Sunlight->SetVisibility(High>-.5f);
    Sunlight->SetIntensity(SunPeak*(1-.95f*Cover)*FMath::Clamp((High+.5f)/2,0.f,1.f));
    if (SunPeak>0) Sunlight->SetLightColor(Look.Sun/SunPeak);
    const float Moonshine = FMath::Clamp((-1.5f-High)/6,0.f,1.f)*FMath::Clamp(float(Moon.Z)*5,0.f,1.f);
    Moonlight->SetWorldRotation((-Moon).Rotation());
    Moonlight->SetVisibility(High<=-1.5f && Cover<.98f);
    Moonlight->SetIntensity(.34f*Moonshine*(1-.96f*Cover));
    Ambient->SetIntensity(Level);
    Ambient->SetLightColor(Look.Shade/Peak(Look.Shade));
    LampLevel = FMath::Max(Dark,.8f*FMath::Clamp(Cover*1.4f-.5f,0.f,1.f));
    if (WorldState)
    {
        auto* State = GetWorld()->GetParameterCollectionInstance(WorldState);
        // Calm air for flying still carries a light breeze through the leaves.
        const FVector Wind = Weather.Wind(4)+FVector(-1.9,.8,0)*(1+.35*FMath::Sin(Weather.Clock*.21)*FMath::Sin(Weather.Clock*.077));
        State->SetScalarParameterValue(TEXT("Wetness"),Weather.Wetness);
        State->SetScalarParameterValue(TEXT("Rain"),Weather.Rain);
        State->SetScalarParameterValue(TEXT("Dark"),LampLevel);
        // The photograph is the sky of someone on the ground. On the way up it gives way to clouds with a place in the world,
        // the same ones whose shade drifts over the land.
        const auto* Viewer = GetWorld()->GetFirstPlayerController();
        const double Height_ = Viewer && Viewer->PlayerCameraManager ? Viewer->PlayerCameraManager->GetCameraLocation().Z : 0;
        const double Base = FMath::Lerp(155000.,90000.,double(Cover));
        Aloft = FMath::SmoothStep(float(Base*.50),float(Base*.85),float(Height_));
        const FVector High_ = Weather.Wind(900);
        const double Now = GetWorld()->GetTimeSeconds();
        CloudDrift += FVector2D(High_.X-6,High_.Y+5)*100*FMath::Clamp(Now-DriftAt,0.,1.);
        DriftAt = Now;
        State->SetScalarParameterValue(TEXT("Overcast"),Cover);
        State->SetScalarParameterValue(TEXT("Aloft"),Aloft);
        State->SetVectorParameterValue(TEXT("Drift"),FLinearColor(float(CloudDrift.X),float(CloudDrift.Y),0));
        State->SetVectorParameterValue(TEXT("SunWay"),FLinearColor(Way.X,Way.Y,Way.Z));
        State->SetVectorParameterValue(TEXT("Shadow"),FLinearColor(float(Base),(.80f*(1-Cover)*FMath::Clamp(High/12,0.f,1.f)),(1.1f+1.1f*Cover)*100000));
        if (Clouds)
        {
            Clouds->SetLayerBottomAltitude(float(Base/100000));
            Clouds->SetLayerHeight(1.1f+1.1f*Cover);
            // Shown empty behind the loading screen, so that their shaders are ready before the first climb.
            const bool Show = Aloft>0 || Now<4;
            if (Clouds->GetVisibleFlag()!=Show) Clouds->SetVisibility(Show);
        }
        State->SetVectorParameterValue(TEXT("Wind"),FLinearColor(Wind.X,Wind.Y,Wind.Z,.25f+.75f*FMath::Max(Weather.Rain,FMath::Min(1.f,float(Wind.Size2D())/12))));
        State->SetVectorParameterValue(TEXT("Shade"),Look.Shade*(Level/Peak(Look.Shade)));
    }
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
    const FLinearColor Clear = FMath::Lerp(Look.Low*1.05f,FLinearColor(.86f,1.f,1.27f)*Level*.92f,Day);
    Haze->SetFogInscatteringColor(FMath::Lerp(Clear,FMath::Lerp(Look.Shade/Peak(Look.Shade),FLinearColor(.88f,.94f,1.04f),Day)*(.63f*Level),Cover));
    Haze->SetDirectionalInscatteringColor(FMath::Lerp(Look.Glow*.55f,FLinearColor(1.f,.86f,.66f)*(.55f*Level),Day)*(1-Cover));
    Haze->SetDirectionalInscatteringExponent(9);
    Haze->SetDirectionalInscatteringStartDistance(20000);
    // Morning and evening air holds dew and dust that the low sun picks out.
    Haze->SetVolumetricFogExtinctionScale(1+9*FMath::Clamp(1-FMath::Abs(High-5)/11,0.f,1.f)*(1-Cover));
    Haze->SetFogMaxOpacity(FMath::Lerp(.93f,1.f,Cover));
    if (Grade)
    {
        // Lumen traces light through the scene, at about twice the cost of a frame. Without it the sky light is blocked by
        // distance fields and the screen reflects itself. The highest level of Global illumination always has it.
        const int32 Kind = FMath::RoundToInt(FSimSettings::Get().Light);
        const bool Trace = Kind>0 || Scalability::GetQualityLevels().GlobalIlluminationQuality>=4;
        if (Kind!=LightKind)
        {
            LightKind = Kind;
            // Rays from the graphics card see the true shape and material of what they hit. They need a start with r.RayTracing on.
            auto Set = [](const TCHAR* Name,int32 Value) { if (auto* C = IConsoleManager::Get().FindConsoleVariable(Name)) C->Set(Value,ECVF_SetByCode); };
            const bool Rays = Kind==2 && FSimSettings::TracesRays();
            Set(TEXT("r.Lumen.HardwareRayTracing"),Rays);
            Set(TEXT("r.Lumen.HardwareRayTracing.LightingMode"),Rays ? 2 : 0);
            Set(TEXT("r.RayTracing.Shadows"),Rays);
        }
        auto& Lens = Grade->Settings;
        Lens.bOverride_DynamicGlobalIlluminationMethod = Lens.bOverride_ReflectionMethod = true;
        Lens.DynamicGlobalIlluminationMethod = Trace ? EDynamicGlobalIlluminationMethod::Lumen : EDynamicGlobalIlluminationMethod::None;
        Lens.ReflectionMethod = Trace ? EReflectionMethod::Lumen : EReflectionMethod::ScreenSpace;
        const float Blur = FSimSettings::Get().MotionBlur;
        Grade->Settings.bOverride_MotionBlurAmount = true;
        Grade->Settings.MotionBlurAmount = .7f*Blur;
    }
    // Asphalt bakes in high sun and cools within minutes under rain.
    const float Bake = FMath::Clamp((High-22)/16,0.f,1.f)*FMath::Square(1-Cover)*(1-Weather.Wetness);
    Baked = Baked<=0 && GetWorld()->GetTimeSeconds()<3 ? Bake : FMath::FInterpTo(Baked,Bake,GetWorld()->GetDeltaSeconds(),.05f);
    ShowHeat(Baked);
    if (!SkyLook) return;
    SkyLook->SetScalarParameterValue(TEXT("Cover"),Cover);
    SkyLook->SetScalarParameterValue(TEXT("Level"),Level);
    SkyLook->SetScalarParameterValue(TEXT("Day"),FMath::Lerp(Day,FMath::SmoothStep(-6.f,6.f,High),Cover));
    SkyLook->SetScalarParameterValue(TEXT("Stars"),FMath::Clamp((-3-High)/5,0.f,1.f)*(1-Cover));
    const float Turned = FMath::FindDeltaAngleDegrees(FSunClock::PhotoYaw,float(Way.Rotation().Yaw));
    SkyLook->SetScalarParameterValue(TEXT("Turn"),Turned/360);
    auto Paint = [this](const TCHAR* Name,FLinearColor Value,float W=0) { Value.A = W; SkyLook->SetVectorParameterValue(Name,Value); };
    Paint(TEXT("Sun"),FLinearColor(Way.X,Way.Y,Way.Z));
    Paint(TEXT("Moon"),FLinearColor(Moon.X,Moon.Y,Moon.Z),Moonshine*(1-Cover));
    Paint(TEXT("High"),Look.High); Paint(TEXT("Low"),Look.Low); Paint(TEXT("Glow"),Look.Glow);
    Paint(TEXT("Disk"),FMath::Lerp(Look.Sun*9,FLinearColor(1.f,.93f,.82f)*(90*Level),Day));
    // The map of light turns with the picture, in steps, as filtering it takes a moment.
    const float Around = FMath::GridSnap(Turned,6.f);
    if (Around!=SkyTurn) { SkyTurn = Around; Ambient->SetSourceCubemapAngle(Around); }
    const auto* PC = GetWorld()->GetFirstPlayerController();
    if (PC && PC->PlayerCameraManager)
    {
        Sward.Follow(*this,PC->PlayerCameraManager->GetCameraLocation());
        Wild.Follow(*this,PC->PlayerCameraManager->GetCameraLocation());
    }
}
