#include "SimGameMode.h"
#include "Components/PointLightComponent.h"
#include "SimSettings.h"
#include "Engine/TextureRenderTarget2D.h"
#include "RenderingThread.h"
#include "TextureResource.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/RectLightComponent.h"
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
    // The world is level, so the planet goes along with whoever travels far.
    Atmosphere->TransformMode = ESkyAtmosphereTransformMode::PlanetTopAtComponentTransform;
    Atmosphere->SetMobility(EComponentMobility::Movable);
    Atmosphere->SetUsingAbsoluteLocation(true);
    Atmosphere->SetWorldLocation(FVector::ZeroVector);
    Atmosphere->RegisterComponent();
    Planet = Atmosphere;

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
    // Compared with plain ACES (weaker blacks) and AgX (flat and grey in these scenes) on 29 December 2026, and kept.
    // Filmic curve: deep but open blacks, a long shoulder that keeps colour in bright clouds and paint.
    SET(FilmSlope,.90f); SET(FilmToe,.61f); SET(FilmShoulder,.30f); SET(FilmBlackClip,.0f); SET(FilmWhiteClip,.04f);
    // FEyesight sets the exposure.
    SET(AutoExposureMethod,AEM_Manual); SET(AutoExposureApplyPhysicalCameraExposure,false); SET(AutoExposureBias,FEyesight::Base);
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
        Backdrop->SetUsingAbsoluteLocation(true);
        Backdrop->SetUsingAbsoluteRotation(true);
        Dome = Backdrop;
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

// Clouds seen from the air are thick where it rains, and open elsewhere.
void ASimGameMode::MapClouds()
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now-CloudsMapped<1) return;
    CloudsMapped = Now;
    static const TCHAR* Path = TEXT("/Game/Environment/T_Weather.T_Weather");
    auto* Sheet = LoadObject<UTextureRenderTarget2D>(nullptr,Path);
    auto* Target = Sheet ? Sheet->GameThread_GetRenderTargetResource() : nullptr;
    if (!Target) return;
    constexpr int32 Side = FSimWeather::Side;
    TArray<float> Cover;
    Cover.SetNumUninitialized(Side*Side);
    const auto& Region = Weather.Region();
    for (int32 I=0; I<Side*Side; ++I)
    {
        const FWeatherState& S = Region.IsEmpty() ? Weather : Region[I];
        Cover[I] = FMath::Min(1.f,S.Rain+.7f*S.Mist);
    }
    ENQUEUE_RENDER_COMMAND(WeatherMap)([Target,Data=MoveTemp(Cover)](FRHICommandListImmediate& List)
    {
        if (FRHITexture* Texture = Target->GetRenderTargetTexture())
            List.UpdateTexture2D(Texture,0,FUpdateTextureRegion2D(0,0,0,0,Side,Side),Side*sizeof(float),reinterpret_cast<const uint8*>(Data.GetData()));
    });
}

void ASimGameMode::UpdateDaylight()
{
    if (!Haze) return;
    // Closed is the sky over the ground here. Above the tops of the clouds the sun shines whatever falls below them.
    const float Closed = FMath::Min(1.f,Weather.Rain+.7f*Weather.Mist);
    const auto* Viewer = GetWorld()->GetFirstPlayerController();
    if (Planet.IsValid() && Viewer && Viewer->PlayerCameraManager)
    {
        const FVector Eye = Viewer->PlayerCameraManager->GetCameraLocation(), At = Planet->GetComponentLocation();
        if (FVector::Dist2D(Eye,At)>1500000) 
        {
            Planet->SetWorldLocation({Eye.X,Eye.Y,0});
            if (Dome.IsValid()) Dome->SetWorldLocation({Eye.X,Eye.Y,0});
        }
    }
    const double Height_ = Viewer && Viewer->PlayerCameraManager ? Viewer->PlayerCameraManager->GetCameraLocation().Z : 0;
    const double Base = FMath::Lerp(155000.,90000.,double(Closed)), Top = Base+(1.1+1.1*Closed)*100000;
    const float Cover = Closed*(1-FMath::SmoothStep(float(Top-60000),float(Top+20000),float(Height_)));
    const FSunClock::FLook Look = Clock.Look();
    const FVector Way = Clock.Sun(), Moon = Clock.Moon();
    const float Dark = Clock.Dark(), High = Clock.Height();
    // How much of the photographed daylight is left. Its own sun sat at 48 degrees.
    const float Day = FMath::SmoothStep(16.f,34.f,High);
    auto Peak = [](const FLinearColor& C) { return FMath::Max3(C.R,C.G,C.B); };
    const float Share = Peak(Look.Shade)/ClearSky;                      // light from the sky, against a clear afternoon
    const float Level = FMath::Lerp(ClearSky,CloudySky,Cover)*Share;
    const float SunPeak = Peak(Look.Sun);
    // In steps far smaller than the sun is wide: any move at all has every shadow in view drawn afresh.
    auto Turn = [](UDirectionalLightComponent& Light,const FVector& From)
    {
        static const double Least = FMath::Cos(FMath::DegreesToRadians(.02));
        if ((Light.GetForwardVector()|-From)<Least) Light.SetWorldRotation((-From).Rotation());
    };
    Turn(*Sunlight,Way);
    Sunlight->SetVisibility(High>-.5f);
    Sunlight->SetIntensity(SunPeak*(1-.95f*Cover)*FMath::Clamp((High+.5f)/2,0.f,1.f));
    if (SunPeak>0) Sunlight->SetLightColor(Look.Sun/SunPeak);
    const float Moonshine = FMath::Clamp((-1.5f-High)/6,0.f,1.f)*FMath::Clamp(float(Moon.Z)*5,0.f,1.f);
    Turn(*Moonlight,Moon);
    Moonlight->SetVisibility(High<=-1.5f && Cover<.98f);
    Moonlight->SetIntensity(.34f*Moonshine*(1-.96f*Cover));
    Ambient->SetIntensity(Level);
    // A closed sky is grey whatever the height of the sun behind it, except near sunset.
    const float Grey_ = FMath::Max(Day,Cover*FMath::SmoothStep(3.f,11.f,High));
    Ambient->SetLightColor(FMath::Lerp(Look.Shade/Peak(Look.Shade),FLinearColor(.93f,.97f,1.f),Grey_*(1-Day)));
    Sight.Outside(High,Cover,(Sunlight->IsVisible() ? Sunlight->Intensity*float(FMath::Max(0.,Way.Z)) : 0)+(Moonlight->IsVisible() ? Moonlight->Intensity*float(FMath::Max(0.,Moon.Z)) : 0),Level*UE_PI);
    LampLevel = FMath::Max(Dark,.8f*FMath::Clamp(Cover*1.4f-.5f,0.f,1.f));
    if (FApp::CanEverRender()) MapClouds();
    if (WorldState)
    {
        auto* State = GetWorld()->GetParameterCollectionInstance(WorldState);
        // Calm air for flying still carries a light breeze through the leaves.
        const FVector Wind = Weather.Wind(4)+FVector(-1.9,.8,0)*(1+.35*FMath::Sin(Weather.Clock*.21)*FMath::Sin(Weather.Clock*.077));
        State->SetScalarParameterValue(TEXT("Wetness"),Weather.Wetness);
        State->SetScalarParameterValue(TEXT("Rain"),Weather.Liquid());
        State->SetScalarParameterValue(TEXT("Pools"),Weather.Pools);
        State->SetScalarParameterValue(TEXT("Snow"),Weather.Snow);
        State->SetScalarParameterValue(TEXT("RoadSnow"),Weather.Road);
        State->SetScalarParameterValue(TEXT("Ice"),Weather.Ice);
        // How yellow the leaves are, how bare the birches, and how faded the grass.
        static const float Gold[] = {0,1,0,0}, Bare[] = {0,.15f,1,.8f}, Faded[] = {0,.45f,1,.75f};
        State->SetScalarParameterValue(TEXT("Gold"),Gold[Weather.Season]);
        State->SetScalarParameterValue(TEXT("Bare"),Bare[Weather.Season]);
        State->SetScalarParameterValue(TEXT("Faded"),Faded[Weather.Season]);
        State->SetScalarParameterValue(TEXT("Dark"),LampLevel);
        State->SetScalarParameterValue(TEXT("Lamp"),Sight.Lamp);
        // The photograph is the sky of someone on the ground. On the way up it gives way to clouds with a place in the world,
        // the same ones whose shade drifts over the land.
        Aloft = FMath::SmoothStep(float(Base*.50),float(Base*.85),float(Height_));
        const FVector High_ = Weather.Wind(900);
        const double Now = GetWorld()->GetTimeSeconds();
        CloudDrift += FVector2D(High_.X-6,High_.Y+5)*100*FMath::Clamp(Now-DriftAt,0.,1.);
        DriftAt = Now;
        State->SetScalarParameterValue(TEXT("Overcast"),Closed);
        State->SetScalarParameterValue(TEXT("Aloft"),Aloft);
        State->SetVectorParameterValue(TEXT("Drift"),FLinearColor(float(CloudDrift.X),float(CloudDrift.Y),0));
        State->SetVectorParameterValue(TEXT("SunWay"),FLinearColor(Way.X,Way.Y,Way.Z));
        State->SetVectorParameterValue(TEXT("Shadow"),FLinearColor(float(Base),(.80f*(1-Cover)*FMath::Clamp(High/12,0.f,1.f)),(1.1f+1.1f*Closed)*100000));
        if (Clouds)
        {
            Clouds->SetLayerBottomAltitude(float(Base/100000));
            Clouds->SetLayerHeight(1.1f+1.1f*Closed);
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
    Haze->SetFogDensity(.0008f+(Weather.Frozen() ? .07f : .030f)*Weather.Rain+.16f*Weather.Mist);
    Haze->SetFogHeightFalloff(.0075f+.04f*Weather.Rain+.65f*Weather.Mist);
    // The colours of the photographed horizon.
    const FLinearColor Clear = FMath::Lerp(Look.Low*1.05f,FLinearColor(.86f,1.f,1.27f)*Level*.92f,Day);
    Haze->SetFogInscatteringColor(FMath::Lerp(Clear,FMath::Lerp(Look.Shade/Peak(Look.Shade),FLinearColor(.88f,.94f,1.04f),Grey_)*(.63f*Level),Cover));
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
        // The grade of the hour: neutral at noon, warm light with open shadows when the sun is low, less colour for eyes in the
        // dark, soft and cool under cloud, and white balanced to the lamps in a lit room.
        struct FTone
        {
            float White, Colour, Contrast; FVector3f High, Low;
            FTone To(const FTone& B,float T) const
            { return {FMath::Lerp(White,B.White,T),FMath::Lerp(Colour,B.Colour,T),FMath::Lerp(Contrast,B.Contrast,T),FMath::Lerp(High,B.High,T),FMath::Lerp(Low,B.Low,T)}; }
        };
        static const FTone Noon{6250,1.09f,1.09f,{1.02f,1,.965f},{.96f,1,1.05f}}, Gold{6350,1.10f,1.05f,{1.05f,1,.93f},{1.03f,1,.93f}},
            Late{6200,.86f,1.08f,{1.03f,1,.95f},{.97f,1,1.02f}}, Grey{6450,.99f,1.04f,{1,1,1},{.98f,1,1.03f}}, Lamps{5000,1.f,1.05f,{1,1,1},{1,1,1}};
        const FTone Tone = Noon.To(Gold,1-FMath::SmoothStep(7.f,24.f,High)).To(Late,1-FMath::SmoothStep(-7.f,-1.f,High)).To(Grey,Cover*(1-.6f*Dark)).To(Lamps,Sight.Indoors);
        Lens.WhiteTemp = Tone.White;
        Lens.ColorSaturation = FVector4(Tone.Colour,Tone.Colour,Tone.Colour,1);
        Lens.ColorContrast = FVector4(Tone.Contrast,Tone.Contrast,Tone.Contrast,1);
        Lens.ColorGainHighlights = FVector4(Tone.High.X,Tone.High.Y,Tone.High.Z,1);
        Lens.ColorGainShadows = FVector4(Tone.Low.X,Tone.Low.Y,Tone.Low.Z,1);
        const float Blur = FSimSettings::Get().MotionBlur;
        Grade->Settings.bOverride_MotionBlurAmount = true;
        Grade->Settings.MotionBlurAmount = .7f*Blur;
    }
    // Asphalt bakes in high sun and cools within minutes under rain.
    const float Bake = (Weather.Season==FSimWeather::Summer ? 1.f : 0.f)*FMath::Clamp((High-22)/16,0.f,1.f)*FMath::Square(1-Cover)*(1-Weather.Wetness);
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

TArray<ULightComponent*> ASimGameMode::Ceiling(const FBox& Room,TConstArrayView<FVector> Places,FVector2D Size,float Lumens,float Kelvin)
{
    FEyesight::FRoom Lit;
    Lit.Box = Room;
    Lit.Lumens = Lumens*Places.Num();
    TArray<ULightComponent*> Made;
    auto* Holder = GetWorld()->SpawnActor<AActor>();
    auto* Root = NewObject<USceneComponent>(Holder);
    Holder->SetRootComponent(Root);
    Root->RegisterComponent();
    const FLinearColor Tone = FLinearColor::MakeFromColorTemperature(Kelvin);
    for (const FVector& Place : Places)
    {
        auto* Light = NewObject<URectLightComponent>(Holder);
        Light->SetupAttachment(Root);
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetWorldLocationAndRotation(Place-FVector(0,0,6),FRotator(-90,0,0));
        Light->SetIntensityUnits(ELightUnits::Lumens);
        // Width runs along Y once the light looks down.
        Light->SetSourceWidth(float(Size.Y));
        Light->SetSourceHeight(float(Size.X));
        Light->SetBarnDoorAngle(88);
        Light->SetBarnDoorLength(2);
        Light->SetUseTemperature(true);
        Light->SetTemperature(Kelvin);
        Light->SetAttenuationRadius(float(FMath::Max(1200.,Room.GetSize().Size()*.75)));
        Light->SetVolumetricScatteringIntensity(.3f);
        Light->RegisterComponent();
        Made.Add(Light);
        Lit.Lights.Add(Light);
        // Of many lamps every other one, crosswise, makes do without shadows below the highest quality.
        const int32 Turn = Lit.Lights.Num()-1;
        FFitting Fitting{Light,nullptr,Lumens,Sight.Rooms.Num(),Places.Num()<=4 || (Turn/2+Turn)%2==0};
        if (FApp::CanEverRender())
        {
            // The diffuser, and a white tray around it.
            for (const bool Tube : {true,false})
            {
                auto* Mesh = NewObject<UStaticMeshComponent>(Holder);
                Mesh->SetupAttachment(Root);
                Mesh->SetMobility(EComponentMobility::Movable);
                Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
                Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Mesh->SetCastShadow(false);
                Mesh->SetWorldLocation(Place+FVector(0,0,Tube ? -3 : 1));
                Mesh->SetWorldScale3D(FVector(Size.X+(Tube ? 0 : 5),Size.Y+(Tube ? 0 : 5),Tube ? 3 : 7)/100);
                Mesh->RegisterComponent();
                auto* Look = Mesh->CreateDynamicMaterialInstance(0,LoadObject<UMaterialInterface>(nullptr,Tube ? TEXT("/Game/Environment/M_Tube.M_Tube") : TEXT("/Game/Environment/M_Paint.M_Paint")));
                Look->SetVectorParameterValue(TEXT("Color"),Tube ? Tone : FLinearColor(.75f,.75f,.73f));
                if (Tube) Fitting.Tube = Look;
            }
        }
        Fittings.Add(Fitting);
    }
    // One lamp as large as the ceiling's row of them. From outside nobody can tell, at a fraction of the cost.
    if (Places.Num()>1)
    {
        const FBox Span(Places.GetData(),Places.Num());
        auto* Whole = NewObject<URectLightComponent>(Holder);
        Whole->SetupAttachment(Root);
        Whole->SetMobility(EComponentMobility::Movable);
        Whole->SetWorldLocationAndRotation(Span.GetCenter()-FVector(0,0,6),FRotator(-90,0,0));
        Whole->SetIntensityUnits(ELightUnits::Lumens);
        Whole->SetSourceWidth(float(Span.GetSize().Y+Size.Y));
        Whole->SetSourceHeight(float(Span.GetSize().X+Size.X));
        Whole->SetBarnDoorAngle(88);
        Whole->SetBarnDoorLength(2);
        Whole->SetUseTemperature(true);
        Whole->SetTemperature(Kelvin);
        Whole->SetAttenuationRadius(float(FMath::Max(1200.,Room.GetSize().Size()*.75)));
        Whole->SetVolumetricScatteringIntensity(.3f);
        Whole->SetVisibility(false);
        Whole->RegisterComponent();
        Lit.Whole = Whole;
    }
    // Without traced light the ceiling would be black: a third of the light comes back from below.
    auto* Floor = NewObject<URectLightComponent>(Holder);
    Floor->SetupAttachment(Root);
    Floor->SetMobility(EComponentMobility::Movable);
    const FVector Centre = Room.GetCenter(), Wide = Room.GetSize();
    Floor->SetWorldLocationAndRotation(FVector(Centre.X,Centre.Y,Room.Min.Z+3),FRotator(90,0,0));
    Floor->SetIntensityUnits(ELightUnits::Lumens);
    Floor->SetSourceWidth(float(Wide.Y*.85));
    Floor->SetSourceHeight(float(Wide.X*.85));
    Floor->SetBarnDoorAngle(88);
    Floor->SetBarnDoorLength(2);
    Floor->SetUseTemperature(true);
    Floor->SetTemperature(Kelvin*.93f);
    Floor->SetAttenuationRadius(float(FMath::Max(1000.,Wide.Size()*.6)));
    Floor->SetCastShadows(false);
    Floor->SetSpecularScale(0);
    Floor->SetVolumetricScatteringIntensity(0);
    Floor->RegisterComponent();
    Lit.Floor = Floor;
    Sight.Rooms.Add(Lit);
    return Made;
}

void ASimGameMode::ShineInside(float Seconds)
{
    const auto* PC = GetWorld()->GetFirstPlayerController();
    const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
    for (auto& Room : Sight.Rooms)
        if (auto* Whole = Room.Whole.Get())
        {
            Room.Near = FMath::FInterpConstantTo(Room.Near,Room.Box.ExpandBy(FVector(800,800,400)).IsInside(Eye) ? 1.f : 0.f,Seconds,2.f);
            const float Lumens = Room.Lumens*Sight.Lamp*(1-Room.Near);
            Whole->SetVisibility(Room.On() && Room.Near<1);
            if (!FMath::IsNearlyEqual(Whole->Intensity,Lumens,Lumens*.004f)) Whole->SetIntensity(Lumens);
            Whole->SetCastShadows(FVector::Dist(Whole->GetComponentLocation(),Eye)<25000);
        }
    for (const FFitting& Fitting : Fittings)
    {
        auto* Light = Fitting.Light.Get();
        if (!Light) continue;
        const float Lumens = Fitting.Lumens*Sight.Lamp;
        const float Near = Sight.Rooms[Fitting.Room].Near, Shines = Lumens*Near;
        if (!FMath::IsNearlyEqual(Light->Intensity,Shines,Shines*.004f)) Light->SetIntensity(Shines);
        // The switch works its visibility, so it is put out of sight by distance instead.
        if (const float Reach = Near>0 ? 0.f : 1.f; Light->MaxDrawDistance!=Reach)
        {
            Light->MaxDrawDistance = Reach;
            Light->MarkRenderStateDirty();
        }
        Light->SetCastShadows(Fitting.Sharp || Scalability::GetQualityLevels().ShadowQuality>=4);
        // A diffuser is far brighter than the room it lights: lumens over pi and its area, held to what a screen can bear.
        if (auto* Tube = Fitting.Tube.Get())
        {
            const float Area = Light->SourceWidth*Light->SourceHeight/10000;
            Tube->SetScalarParameterValue(TEXT("Glow"),Light->IsVisible() ? FMath::Min(Lumens/(UE_PI*Area),14.f/FMath::Pow(2.f,Sight.Stops)) : 0.f);
        }
    }
    const bool Traced = Grade && Grade->Settings.DynamicGlobalIlluminationMethod==EDynamicGlobalIlluminationMethod::Lumen;
    for (const auto& Room : Sight.Rooms)
        if (auto* Floor = Room.Floor.Get())
        {
            Floor->SetVisibility(Room.On() && !Traced);
            const float Lumens = Room.Lumens*Sight.Lamp*.3f;
            if (!FMath::IsNearlyEqual(Floor->Intensity,Lumens,Lumens*.004f)) Floor->SetIntensity(Lumens);
        }
    const bool Within = Sight.Room(Eye)!=nullptr;
    // Through the open door comes daylight, and under a roof the sky reaches fewer corners.
    const double Open = GarageDoor.IsValid() ? FMath::Clamp((GarageDoor->GetActorLocation().Y-DoorShut)/300,0.,1.) : 1.;
    if (Bounced.IsValid()) Bounced->SetIntensity(float(FMath::Lerp(.25,2.4,Open))*FMath::Min(1.f,Clock.Look().Shade.GetMax()/.47f));
    if (Ambient)
    {
        const float Least = Within ? .16f : .38f;
        if (Ambient->MinOcclusion!=Least) { Ambient->SetMinOcclusion(Least); Ambient->OcclusionMaxDistance = Within ? 2500.f : 900.f; Ambient->MarkRenderStateDirty(); }
    }
}
