#include "SimGameMode.h"
#include "CarDamage.h"
#include "Race.h"
#include "Film.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "HelsinkiTraffic.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Components/InputComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UseTarget.h"
#include "Walker.h"
#include "Helsinki.h"
#include "Airliner.h"
#include "Skyline.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "CanvasItem.h"
#include "GlobalRenderResources.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PointLight.h"
#include "Engine/SkyLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Camera/CameraComponent.h"
#include "SimSettings.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

ASimGameMode::ASimGameMode()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickInterval = 0.1f;
    DefaultPawnClass = AWalker::StaticClass();
    HUDClass = ASimHUD::StaticClass();
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Shape(TEXT("/Engine/BasicShapes/Cube.Cube"));
    Cube = Shape.Object;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Paint(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    Surface = Paint.Object;
}

void ASimGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    Super::InitGame(MapName, Options, ErrorMessage);
    ColdStart = UGameplayStatics::HasOption(Options,TEXT("Cold"));
    RaceStart = UGameplayStatics::HasOption(Options,TEXT("Race"));
    Depart = UGameplayStatics::HasOption(Options,TEXT("Depart"));
    UWorld* World = GetWorld();
    if (!MapName.EndsWith(TEXT("Entry"))) return;

    // Build before player login so the spawn and walkable floor already exist.
    auto Box = [&](FVector Center, FVector Size, FLinearColor Color)
    {
        auto* Block = World->SpawnActor<AStaticMeshActor>(Center, FRotator::ZeroRotator);
        auto* Mesh = Block->GetStaticMeshComponent();
        Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetStaticMesh(Cube);
        Mesh->SetMaterial(0, Surface);
        Mesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));
        Mesh->SetVectorParameterValueOnMaterials(TEXT("Color"), FVector(Color.R, Color.G, Color.B));
        Block->SetActorScale3D(Size / 100.);
        return Block;
    };

    const FLinearColor Timber(0.42f, 0.12f, 0.07f);
    const FLinearColor Trim(0.85f, 0.85f, 0.78f);
    // Home, garage, driveway and handling course now sit beside Helsinki-Vantaa.
    const double HX = Helsinki::HomeX, HY = Helsinki::HomeY;
    auto HB = [&](FVector Center, FVector Size, FLinearColor Color)
    {
        return Box(Center + FVector(HX, HY, 0), Size, Color);
    };
    auto* Lawn = HB({0,0,-12}, {6000,6000,20}, {0.082f,0.185f,0.046f});
    if (auto* Soil = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/M_Ground.M_Ground")))
    {
        auto* Look = Lawn->GetStaticMeshComponent()->CreateDynamicMaterialInstance(0,Soil);
        Look->SetVectorParameterValue(TEXT("Color"),FLinearColor(.082f,.185f,.046f));
        Look->SetScalarParameterValue(TEXT("Dry"),0.f);
    }
    auto* Yard = HB({0,0,-5}, {2000,1100,10}, {0.15f,0.155f,0.16f});
    if (auto* Soil = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/M_Ground.M_Ground")))
    {
        auto* Look = Yard->GetStaticMeshComponent()->CreateDynamicMaterialInstance(0,Soil);
        Look->SetVectorParameterValue(TEXT("Color"),FLinearColor(.15f,.155f,.16f));
        Look->SetScalarParameterValue(TEXT("Dry"),0.f);
    }
    // Brick skin for the home's timber-coloured walls.
    UMaterialInterface* Brickwork = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/M_Brick.M_Brick"));
    auto Skin = [&](AStaticMeshActor* Block)
    {
        if (!Brickwork) return;
        Block->GetStaticMeshComponent()->CreateDynamicMaterialInstance(0,Brickwork)
            ->SetVectorParameterValue(TEXT("Color"),Timber);
    };
    Skin(HB({900,0,150}, {20,1100,300}, Timber));
    for (int Sign : {-1, 1})
    {
        HB({Sign*2990.,0,55}, {20,6000,114}, Trim);
        Skin(HB({600,Sign*540.,150}, {600,20,300}, Timber));
        Skin(HB({300,Sign*350.,150}, {20,380,300}, Timber));
        // Keep the panel pocket inaccessible from inside.
        HB({350,Sign*350.,150}, {20,380,300}, Timber);
    }
    HB({300,0,270}, {20,320,60}, Trim);
    HB({600,0,310}, {690,1180,20}, Trim);
    auto* Door = HB({325,0,120}, {12,320,240}, {0.12f,0.21f,0.31f});

    auto* Sun = World->SpawnActor<ADirectionalLight>(FVector(0,0,900), FRotator(-45,25,0));
    Sun->GetLightComponent()->SetMobility(EComponentMobility::Movable);
    Sunlight = CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
    Sunlight->SetIntensity(7.f);
    // Soft-edged contact shadows under cars, gear and grass-level detail.
    Sunlight->ContactShadowLength = .03f;
    Sunlight->SetAtmosphereSunLight(true);
    auto* Sky = NewObject<USkyAtmosphereComponent>(Sun);
    Sky->RegisterComponent();

    // Capture the summer sky once, above the roof, to light surfaces in shade.
    Ambient = World->SpawnActor<ASkyLight>(FVector(0,0,600), FRotator::ZeroRotator)->GetLightComponent();
    Ambient->SetMobility(EComponentMobility::Movable);
    Ambient->SetIntensity(3.5f);
    Ambient->SetLightColor(FLinearColor(1.f, 0.86f, 0.68f));
    Ambient->RecaptureSky();
    // One grade for every camera: a little more contrast and colour than the flat default.
    auto* Grade = World->SpawnActor<APostProcessVolume>();
    Grade->bUnbound = true;
    auto& Look = Grade->Settings;
    Look.bOverride_ColorContrast = true;
    Look.ColorContrast = FVector4(1.08,1.08,1.08,1);
    Look.bOverride_ColorSaturation = true;
    Look.ColorSaturation = FVector4(.95,.95,.95,1);
    Look.bOverride_FilmToe = true;
    Look.FilmToe = .6f;
    Look.bOverride_BloomIntensity = true;
    Look.BloomIntensity = .45f;
    Look.bOverride_VignetteIntensity = true;
    Look.VignetteIntensity = .25f;
    Look.bOverride_AmbientOcclusionIntensity = true;
    Look.AmbientOcclusionIntensity = .7f;
    Haze = World->SpawnActor<AExponentialHeightFog>()->GetComponent();
    Haze->SetMobility(EComponentMobility::Movable);
    Haze->SetFogDensity(0);
    if (FApp::CanEverRender())
    {
        Clouds = NewObject<UVolumetricCloudComponent>(Sun);
        Clouds->SetMobility(EComponentMobility::Movable);
        Clouds->SetMaterial(LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst")));
        Clouds->SetViewSampleCountScale(.5f);
        Clouds->SetLayerBottomAltitude(2.4f);
        Clouds->SetLayerHeight(.65f);
        Clouds->RegisterComponent();
    }
    Haze->SetFogInscatteringColor(FLinearColor(.44f,.53f,.62f));

    auto* Fill = World->SpawnActor<APointLight>(FVector(HX+550,HY+0,220), FRotator::ZeroRotator);
    Fill->GetLightComponent()->SetMobility(EComponentMobility::Movable);
    auto* Bounce = CastChecked<UPointLightComponent>(Fill->GetLightComponent());
    Bounce->SetIntensityUnits(ELightUnits::Candelas);
    Bounce->SetIntensity(3.f);
    auto* Fixture = World->SpawnActor<APointLight>(FVector(HX+600,HY+0,260), FRotator::ZeroRotator);
    auto* Lamp = CastChecked<UPointLightComponent>(Fixture->GetLightComponent());
    Lamp->SetMobility(EComponentMobility::Movable);
    Lamp->SetIntensityUnits(ELightUnits::Candelas);
    Lamp->SetIntensity(24.f);
    Lamp->SetVisibility(false);

    // Through-wall switches are reachable from either side of the entrance.
    auto Switch = [&](double Y, AActor* Panel, UPointLightComponent* Bulb, FVector Color)
    {
        auto* Button = World->SpawnActor<AUseTarget>(FVector(HX+325,HY+Y,160), FRotator::ZeroRotator);
        Button->SetActorScale3D({0.86,0.32,0.44});
        Button->Configure(Panel, Bulb);
        auto* Mesh = CastChecked<UStaticMeshComponent>(Button->GetRootComponent());
        Mesh->SetMaterial(0, Surface);
        Mesh->SetVectorParameterValueOnMaterials(TEXT("Color"), Color);
    };
    Switch(-190, Door, nullptr, {0.1,0.55,0.9});
    Switch(-240, nullptr, Lamp, {1,0.65,0.1});
    // Connect the driveway to the oval with a 10 m wide access road.
    const FLinearColor Asphalt(0.055f,0.062f,0.073f);
    HB({0,-2990,55},{6000,20,114},Trim);
    HB({-1960,2990,55},{2080,20,114},Trim);
    HB({1540,2990,55},{2920,20,114},Trim);
    auto* Approach = HB({-420,4275,-10},{1000,7450,20},Asphalt);
    auto* Course = HB({0,20000,-10},{80000,24000,20},Asphalt);
    MarkCourse();
    // Garage yard, access road and handling course.
    Map.AddPaving({HX,HY},{2000,1100});
    Map.AddPaving({HX-420,HY+4275},{1000,7450});
    Map.AddPaving({HX,HY+20000},{80000,24000});
    for (double Sign : {-1.,1.})
    {
        HB({-420+Sign*510,5500,45},{20,5000,90},Trim);
        HB({Sign*40000,20000,45},{60,24000,90},Trim);
    }
    for (double Sign : {-1.,1.}) HB({Sign*21000,32000,45},{38000,60,90},Trim);
    // Giant scaled cube LODs can cover paint. Keep collision separate from the tiled visual ground.
    Box({0,516000,-25},{2000000,968000,50},{0.095f,0.205f,0.055f})->SetActorHiddenInGame(true);
    // The same level under the city; the slab below is only a safety net and lies deeper.
    Box({0,-109000,-25},{2000000,282000,50},{0.095f,0.205f,0.055f})->SetActorHiddenInGame(true);
    BuildHelsinki();
    if (Pavement)
    {
        Approach->GetStaticMeshComponent()->SetMaterial(0,Pavement);
        Course->GetStaticMeshComponent()->SetMaterial(0,Pavement);
    }
    Box({0,0,-115},{4000000,4000000,200},{0.095f,0.205f,0.055f})->SetActorHiddenInGame(true);
    if (UGameplayStatics::HasOption(Options,TEXT("Fly")))
    {
        World->SpawnActor<ASkyline>(FVector(HX-420,HY+140,75),FRotator(0,90,0));
        DefaultPawnClass = AAirliner::StaticClass();
        DrivewayStart = World->SpawnActor<APlayerStart>(AAirliner::Start,FRotator::ZeroRotator);
        return;
    }
    World->SpawnActor<AAirliner>(FVector(0,Helsinki::Stand,330),FRotator::ZeroRotator);
    HB({-20460,8000,45},{39080,60,90},Trim);
    HB({20040,8000,45},{39920,60,90},Trim);
    if (UGameplayStatics::HasOption(Options,TEXT("Lake")))
    {
        DefaultPawnClass = ASkyline::StaticClass();
        DrivewayStart = World->SpawnActor<APlayerStart>(FVector(FLakeRoad::JunctionX+12500,FLakeRoad::Y-240,95),
            FRotator(0,180,0));
    }
    else if (UGameplayStatics::HasOption(Options,TEXT("Track")) && Track.Ready())
    {
        DefaultPawnClass = ASkyline::StaticClass();
        const FTransform Grid = Track.Pose(-8,-310,75);
        DrivewayStart = World->SpawnActor<APlayerStart>(Grid.GetLocation(),FRotator(0,Grid.Rotator().Yaw,0));
    }
    else if (UGameplayStatics::HasOption(Options,TEXT("Drive")))
    {
        DefaultPawnClass = ASkyline::StaticClass();
        DrivewayStart = World->SpawnActor<APlayerStart>(FVector(HX-32000,HY+14000,100), FRotator::ZeroRotator);
    }
    else
    {
        const bool AtCrossing = UGameplayStatics::HasOption(Options,TEXT("Traffic"));
        const bool AtAirport = AtCrossing || UGameplayStatics::HasOption(Options,TEXT("Airport"));
        World->SpawnActor<ASkyline>(AtAirport ? FVector(180,Helsinki::Parking-825,75) : FVector(HX-420,HY+140,75),FRotator(0,90,0));
        if (AtCrossing)
            DrivewayStart = World->SpawnActor<APlayerStart>(FVector(-4050,Helsinki::Parking-760,100),FRotator(0,39,0));
        else if (AtAirport)
            DrivewayStart = World->SpawnActor<APlayerStart>(FVector(1080,Helsinki::Stand-2660,100),FRotator(0,90,0));
        else DrivewayStart = World->SpawnActor<APlayerStart>(FVector(HX-730,HY-85,100), FRotator(0,36,0));
    }
}

AActor* ASimGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
    return DrivewayStart ? DrivewayStart.Get() : Super::ChoosePlayerStart_Implementation(Player);
}

void ASimGameMode::BeginPlay()
{
    Super::BeginPlay();
    if (auto* PC = GetWorld()->GetFirstPlayerController())
    {
        EnableInput(PC);
        InputComponent->BindKey(EKeys::F7,IE_Pressed,this,&ASimGameMode::ToggleStats);
        InputComponent->BindKey(EKeys::F6,IE_Pressed,this,&ASimGameMode::CycleWeather);
        InputComponent->BindKey(EKeys::F8,IE_Pressed,this,&ASimGameMode::TeleportToAircraft);
        InputComponent->BindKey(EKeys::F9,IE_Pressed,this,&ASimGameMode::TeleportToTrack);
        BindMenuKeys();
        if (auto* Car = Cast<ASkyline>(PC->GetPawn()); Car && Track.Contains(Car->GetActorLocation()))
        {
            if (RaceStart) StartRace(*Car);
            else Car->PlaceAt(Track.Pose(-8,-310,62));
        }
    }
    FSimSettings::Get().Load();
    FSimSettings::Get().Apply();
    FSimSettings::UpgradeGraphics();
    if (UGameplayStatics::HasOption(OptionsString,TEXT("Film"))) GetWorld()->SpawnActor<AFilm>();
}

void ASimGameMode::BindMenuKeys()
{
    // These stay live while paused and never take keys away from the vehicles.
    auto Bind = [this](FKey Key,void (ASimGameMode::*Handler)())
    {
        auto& Binding = InputComponent->BindKey(Key,IE_Pressed,this,Handler);
        Binding.bExecuteWhenPaused = true;
        Binding.bConsumeInput = false;
    };
    Bind(EKeys::Escape,&ASimGameMode::ToggleMenu);
    Bind(EKeys::N,&ASimGameMode::ToggleMap);
    Bind(EKeys::Up,&ASimGameMode::MenuUp);
    Bind(EKeys::W,&ASimGameMode::MenuUp);
    Bind(EKeys::Down,&ASimGameMode::MenuDown);
    Bind(EKeys::S,&ASimGameMode::MenuDown);
    Bind(EKeys::Left,&ASimGameMode::MenuLeft);
    Bind(EKeys::A,&ASimGameMode::MenuLeft);
    Bind(EKeys::Right,&ASimGameMode::MenuRight);
    Bind(EKeys::D,&ASimGameMode::MenuRight);
    Bind(EKeys::Q,&ASimGameMode::MenuPrevious);
    Bind(EKeys::E,&ASimGameMode::MenuNext);
    Bind(EKeys::Enter,&ASimGameMode::MenuActivate);
    Bind(EKeys::LeftMouseButton,&ASimGameMode::MenuClick);
}

void ASimGameMode::ToggleMap()
{
    auto* PC = GetWorld()->GetFirstPlayerController();
    if (!PC || Front.Open()) return;
    Map.Open = !Map.Open;
    Map.Follow = true;
    if (!MapInput)
    {
        MapInput = NewObject<UInputComponent>(this,TEXT("MapInput"));
        MapInput->RegisterComponent();
        MapInput->BindKey(EKeys::MouseScrollUp,IE_Pressed,this,&ASimGameMode::MapCloser);
        MapInput->BindKey(EKeys::MouseScrollDown,IE_Pressed,this,&ASimGameMode::MapFarther);
        MapInput->BindKey(EKeys::RightMouseButton,IE_Pressed,this,&ASimGameMode::MapFollow);
        MapInput->BindKey(EKeys::LeftMouseButton,IE_Pressed,this,&ASimGameMode::MapGrab);
    }
    if (Map.Open) PC->PushInputComponent(MapInput);
    else PC->PopInputComponent(MapInput);
    SetMouseFree(Map.Open);
}

void ASimGameMode::MapZoom(double Steps)
{
    float X,Y;
    auto* PC = GetWorld()->GetFirstPlayerController();
    Map.Zoom(Steps,PC && PC->GetMousePosition(X,Y) && Map.Big.Screen.IsInside(FVector2D(X,Y)) ? FVector2D(X,Y) : Map.Big.Screen.GetCenter());
}

void ASimGameMode::ToggleMenu()
{
    using EScreen = FMainMenu::EScreen;
    if (Map.Open) { ToggleMap(); return; }
    if (Front.Screen==EScreen::Loading) return;
    if (Front.Screen==EScreen::NewGame || Front.Screen==EScreen::Options)
    {
        Menu.Open = false;
        Front.Show(*this,EScreen::Main);
        return;
    }
    const bool Open = !Front.Open();
    Front.Show(*this,Open ? EScreen::Main : EScreen::Closed);
    bViewStale = true;
    SetMouseFree(Open);
    UGameplayStatics::SetGamePaused(this,Open);
}

void ASimGameMode::OpenOptions()
{
    Front.Show(*this,FMainMenu::EScreen::Options);
    Menu.Build(*this);
    Menu.Page = Menu.Row = 0;
    Menu.Open = true;
}

void ASimGameMode::StartGame(const FString& Options)
{
    if (Front.Screen==FMainMenu::EScreen::Loading) return;
    Front.Show(*this,FMainMenu::EScreen::Loading);
    // The viewport outlives this world, so hand the mouse back to the game now.
    SetMouseFree(false);
    UGameplayStatics::SetGamePaused(this,false);
    // Loading blocks the game. Leave time to draw the screen that stays up meanwhile.
    FTimerHandle Timer;
    GetWorldTimerManager().SetTimer(Timer,FTimerDelegate::CreateWeakLambda(this,[this,Options]
    {
        UGameplayStatics::OpenLevel(this,TEXT("/Engine/Maps/Entry"),true,Options);
    }),.15f,false);
}

void ASimGameMode::MenuClick()
{
    float X,Y;
    auto* PC = GetWorld()->GetFirstPlayerController();
    if (!PC || !PC->GetMousePosition(X,Y)) return;
    if (Front.Active()) Front.Click(*this,{X,Y});
    else if (Menu.Open) Menu.Click({X,Y});
}

void ASimGameMode::SetMouseFree(bool Free)
{
    auto* PC = GetWorld()->GetFirstPlayerController();
    if (!PC) return;
    PC->SetShowMouseCursor(Free);
    auto* Viewport = GetWorld()->GetGameViewport();
    if (Free)
    {
        FInputModeGameAndUI Mode;
        Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        Mode.SetHideCursorDuringCapture(false);
        PC->SetInputMode(Mode);
    }
    else PC->SetInputMode(FInputModeGameOnly());
    if (Viewport)
    {
        // With no capture at all the engine drops mouse presses, so hold it while a button is down.
        Viewport->SetMouseCaptureMode(Free ? EMouseCaptureMode::CaptureDuringMouseDown :
            EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown);
        Viewport->SetMouseLockMode(Free ? EMouseLockMode::DoNotLock : EMouseLockMode::LockOnCapture);
    }
}

void ASimGameMode::ApplyViewSettings()
{
    auto* Player = UGameplayStatics::GetPlayerPawn(this,0);
    ViewedPawn = Player;
    if (auto* Car = Cast<ASkyline>(Player)) Car->ApplyFieldOfView();
    else if (auto* Jet = Cast<AAirliner>(Player)) Jet->ApplyFieldOfView();
    else if (Player)
        if (auto* Eyes = Player->FindComponentByClass<UCameraComponent>())
            Eyes->SetFieldOfView(FSimSettings::Get().WalkFov);
}

void ASimGameMode::TeleportToAircraft()
{
    auto* PC = GetWorld()->GetFirstPlayerController();
    AAirliner* Jet = nullptr;
    for (TActorIterator<AAirliner> It(GetWorld()); It; ++It) { Jet = *It; break; }
    // Nothing to do from the flight deck.
    if (!PC || !Jet || PC->GetPawn()==Jet) return;

    // A short step outboard of AAirliner's boarding point, facing the door.
    const FRotator Heading(0,Jet->GetActorRotation().Yaw,0);
    FVector Spot = Jet->GetActorLocation()+Heading.RotateVector({1300,-500,-230});
    const FRotator Facing(0,Heading.Yaw+90,0);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(AircraftTeleport),false,Jet);
    if (PC->GetPawn()) Query.AddIgnoredActor(PC->GetPawn());
    FHitResult Floor;
    if (GetWorld()->LineTraceSingleByChannel(Floor,Spot+FVector(0,0,150),Spot-FVector(0,0,400),ECC_Pawn,Query))
        Spot.Z = Floor.ImpactPoint.Z+100;

    if (auto* Car = Cast<ASkyline>(PC->GetPawn())) Car->StepOut(Spot,Facing);
    else if (auto* Walker = Cast<AWalker>(PC->GetPawn()))
    {
        Walker->GetCharacterMovement()->StopMovementImmediately();
        Walker->SetActorLocation(Spot,false,nullptr,ETeleportType::TeleportPhysics);
        PC->SetControlRotation(Facing);
    }
}

void ASimGameMode::StartRace(ASkyline& Car)
{
    if (Race) Race->End();
    Race = GetWorld()->SpawnActor<ARace>();
    if (Race && !Race->Begin(Car)) Race->End();
}

void ASimGameMode::HideResults()
{
    if (Race && Race->Phase==ARace::EPhase::Over) Race->ShowResults = !Race->ShowResults;
}

void ASimGameMode::TeleportToTrack()
{
    // During a race this starts it over.
    if (Race)
    {
        if (auto* Racer = Race->Entrants[0].Car.Get()) StartRace(*Racer);
        return;
    }
    auto* PC = GetWorld()->GetFirstPlayerController();
    if (!PC || !Track.Ready()) return;
    auto* Walker = Cast<AWalker>(PC->GetPawn());
    auto* Car = Cast<ASkyline>(PC->GetPawn());
    // From the flight deck, leave the aircraft first.
    if (!Car && !Walker) return;
    if (!Car)
        for (TActorIterator<ASkyline> It(GetWorld()); It; ++It) { Car = *It; break; }
    if (!Car) return;
    Car->PlaceAt(Track.Pose(-8,-310,62));
    if (!Walker) return;
    Walker->SetActorLocation(Car->GetActorTransform().TransformPosition({0,150,45}),false,nullptr,ETeleportType::TeleportPhysics);
    Car->Enter(*Walker);
}

void ASimGameMode::Tick(float Seconds)
{
    Super::Tick(Seconds);
    // A newly possessed pawn, or a change made in the menu just closed.
    if (ViewedPawn.Get()!=UGameplayStatics::GetPlayerPawn(this,0) || bViewStale) ApplyViewSettings();
    bViewStale = false;
    if (!Haze) return;
    if (FApp::CanEverRender() && RegionActor)
        if (auto* Player = UGameplayStatics::GetPlayerPawn(this,0))
            Lake.Stream(RegionActor,Cube,TreeShape,Surface,Player->GetActorLocation(),Seconds);
    Weather.Advance(Seconds);
    const float Cover = FMath::Min(1.f,Weather.Rain+.7f*Weather.Mist);
    if (Clouds)
    {
        Clouds->SetLayerBottomAltitude(2.4f-1.6f*Cover);
        Clouds->SetLayerHeight(.65f+2.f*Cover);
    }
    Sunlight->SetIntensity(7.f-6.2f*Cover);
    Ambient->SetLightColor(FMath::Lerp(FLinearColor(1,.78f,.55f),FLinearColor(.5f,.64f,.83f),Cover));
    Haze->SetFogHeightFalloff(.05f+Weather.Mist*.65f);
    Haze->SetFogDensity(.032f*Weather.Rain+.16f*Weather.Mist);
    if (Pavement) Pavement->SetScalarParameterValue(TEXT("Wetness"),Weather.Wetness);
}

void ASimHUD::DrawHUD()
{
    Super::DrawHUD();
    if (!Canvas || !PlayerOwner) return;
    // Tell the launcher to drop its loading screen once frames are settling.
    if (FString Ready; ++DrawnFrames==20 && FParse::Value(FCommandLine::Get(),TEXT("ReadyFile="),Ready))
        FFileHelper::SaveStringToFile(TEXT("ready"),*Ready);
    const FSimSettings& Preferences = FSimSettings::Get();
    auto* Mode = GetWorld()->GetAuthGameMode<ASimGameMode>();
    if (Mode && Mode->Front.Open() && !Mode->Menu.Open)
    {
        float X,Y;
        if (PlayerOwner->GetMousePosition(X,Y) && FVector2D(X,Y)!=MenuPointer)
        {
            MenuPointer = {X,Y};
            Mode->Front.Hover(MenuPointer);
        }
        Mode->Front.Draw(*this,*Canvas,Mode->Track,Canvas->SizeX,Canvas->SizeY);
        return;
    }
    if (Mode && Mode->Menu.Open)
    {
        float X,Y;
        if (PlayerOwner->GetMousePosition(X,Y) && FVector2D(X,Y)!=MenuPointer)
        {
            MenuPointer = {X,Y};
            Mode->Menu.Hover(MenuPointer);
        }
        if (PlayerOwner->GetMousePosition(X,Y))
            Mode->Menu.Drag({X,Y},PlayerOwner->IsInputKeyDown(EKeys::LeftMouseButton));
        Mode->Menu.Draw(*this,*Canvas,Canvas->SizeX,Canvas->SizeY);
        return;
    }
    if (Mode && Mode->Map.Open)
    {
        float X = -1, Y = -1;
        const bool Pointing = PlayerOwner->GetMousePosition(X,Y);
        Mode->Map.DrawFull(*this,*Canvas,*Mode,{X,Y},Pointing && PlayerOwner->IsInputKeyDown(EKeys::LeftMouseButton));
        return;
    }
    const auto* Aloft = Cast<AAirliner>(PlayerOwner->GetPawn());
    const auto* Driven = Cast<ASkyline>(PlayerOwner->GetPawn());
    if (Mode && Preferences.Hud && Preferences.Radar && !(Aloft && Aloft->UsingCursor()))
        Mode->Map.DrawRadar(*this,*Canvas,*Mode,(Aloft && Aloft->CleanCockpit()) || (Driven && Driven->CleanCabin()));
    const auto* Racing = Mode ? Mode->Race.Get() : nullptr;
    if (Racing)
    {
        if (Preferences.Hud) Racing->DrawPanel(*this);
        Racing->DrawBanners(*this,*Canvas);
    }
    if (const auto* Car = Cast<ASkyline>(PlayerOwner->GetPawn()); Car && Car->CleanCabin()) return;
    if (const auto* Aircraft = Cast<AAirliner>(PlayerOwner->GetPawn()))
    {
        if (Aircraft->UsingCursor())
        {
            Aircraft->DrawCursor(*this,Canvas->SizeX,Canvas->SizeY);
            return;
        }
        Aircraft->DrawWindowFog(*this,*Canvas);
        Aircraft->DrawRadio(*this,Canvas->SizeX);
        if (Aircraft->CleanCockpit()) return;
    }
    if (!Preferences.Hud)
    {
        if (Mode) DrawWeather(Mode->Weather,false);
        return;
    }
    if (auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>())
    {
        DrawWeather(Game->Weather,true);
        const double Now = FPlatformTime::Seconds();
        ++Frames;
        if (Now-SampleStart>.5)
        {
            FPS = Frames/(Now-SampleStart);
            Frames = 0;
            SampleStart = Now;
        }
        if (Game->ShowStats && FPS>0)
        {
            DrawRect(FLinearColor(0,0,0,.8f),Canvas->SizeX-343,Canvas->SizeY-154,323,31);
            DrawText(FString::Printf(TEXT("%.0f FPS    %.1f ms    Lake detail %d / %d"),
                FPS,1000/FPS,Game->Lake.Active,Game->Lake.Chunks.Num()),FLinearColor::White,
                Canvas->SizeX-330,Canvas->SizeY-145);
        }
        if (Game->Traffic && PlayerOwner->GetPawn() && PlayerOwner->GetPawn()->GetActorLocation().Y>Helsinki::HomeY+29000)
        {
            DrawRect(FLinearColor(0,.06f,.12f,.85f),Canvas->SizeX-363,74,343,28);
            DrawText(Game->Traffic->ArrivalStatus(),FLinearColor::White,Canvas->SizeX-352,81);
        }
    }
    if (auto* Jet = Cast<AAirliner>(PlayerOwner->GetPawn()))
    {
        Jet->DrawSystems(*this,Canvas->SizeX);
        Jet->Instruments(*this, Canvas->SizeY);
        return;
    }
    if (auto* Car = Cast<ASkyline>(PlayerOwner->GetPawn()))
    {
        const int Gear = Car->Drive->GetCurrentGear();
        Car->DrawSystems(*this,Canvas->SizeX);
        if (Preferences.CarPanels) Car->DrawTires(*this,Canvas->SizeX,Canvas->SizeY);
        if (Preferences.CarPanels && Car->Damage->Any()) Car->Damage->DrawHud(*this,Canvas->SizeX-368,Canvas->SizeY-336);
        const int RPM = Car->Systems.Running ? FMath::RoundToInt(Car->Drive->GetEngineRotationSpeed()) : 0;
        const int Speed = FMath::RoundToInt(FMath::Abs(Car->Drive->GetForwardSpeed()) * (Preferences.Mph ? 0.022369f : 0.036f));
        const FString Label = Gear < 0 ? TEXT("R") : Gear == 0 ? TEXT("N") : FString::FromInt(Gear);
        if (Preferences.ControlHints)
        {
            DrawRect(FLinearColor(0,0.01f,0.03f,0.85f),20,20,890,40);
            DrawText(FString(TEXT("W/S Drive  A/D Steer  Q/E Shift  Shift Clutch  Space Brake  Mouse Look  H Center  J HUD  C View  R Reset  F8 737  F9 Track  N Map  Esc Menu  ")) + Car->ExitPrompt(), FLinearColor::White,30,32);
        }
        const FVector P = Car->GetActorLocation();
        // The garage is about 1 km south-west of Hangar 01; join the airport
        // parking approach from the relocated handling course via the access road.
        const double ToAirport = FVector::Dist2D(FVector(P.X,P.Y,0),FVector(1080,Helsinki::Stand-2660,0))/100000.;
        const bool AtAirport = P.Y>Helsinki::HomeY+29200 && P.X>-26500;
        FString Route = AtAirport ? TEXT("EFHK    /    HANGAR 01    /    Park in the white bays. Walk to the blue switch.") :
            FString::Printf(TEXT("HOME  >  EFHK    /    Follow the oval and access road to Hangar 01    %.1f km"),ToAirport);
        if (P.X<-143000 || (P.Y>Helsinki::HomeY+32300 && P.X<Helsinki::HomeX-3100))
        {
            const double Km = FVector::Dist2D(P,FVector(FLakeRoad::JunctionX,FLakeRoad::Y,0))/100000.;
            Route = P.X<FLakeRoad::JunctionX+8500 ? TEXT("LAKE LOOP    /    Parking at the east shore    /    HEL via east junction") :
                FString::Printf(TEXT("LAKE ROAD    /    %.1f km to shore    /    Follow signs for HEL"),Km);
        }
        else if (P.Y>Helsinki::HomeY+27000 && FMath::Abs(P.X-Helsinki::HomeX)<3000)
            Route = TEXT("JUNCTION    /    Left to lake loop     Right to airport");
        auto* Venue = GetWorld()->GetAuthGameMode<ASimGameMode>();
        if (Venue && Venue->Track.Contains(P))
        {
            Route = TEXT("AHVENISTO    /    2.8 km clockwise    /    R puts the car back on the road");
            // The lap panel stays behind with the road.
            if (!Venue->Race && Venue->Track.Locate(P).Away<4000) Venue->Track.DrawLaps(*this,P);
        }
        DrawRect(FLinearColor(0,0.06f,0.12f,0.9f),20,66,465,32);
        DrawText(Route,FLinearColor::White,30,74);
        const float X0 = Canvas->SizeX - 332;
        const float Y0 = Canvas->SizeY - 112;
        DrawRect(FLinearColor(0,0.01f,0.03f,0.9f),X0,Y0,312,92);
        DrawText(FString::Printf(TEXT("%03d %s    %s"), Speed,Preferences.Mph ? TEXT("mph") : TEXT("km/h"),*Label), FLinearColor::White,X0+16,Y0+10,nullptr,2.1f);
        DrawText(FString::Printf(TEXT("%d RPM    %s    /    SKYLINE GT-R    R34"),RPM,
            Car->IsClutchHeld() ? TEXT("CLUTCH") : (Car->Inside() ? TEXT("MOUSE LOOK") : TEXT(""))), FLinearColor::White,X0+16,Y0+49);
        DrawRect(RPM>6800 ? FLinearColor::Red : FLinearColor(0.03f,0.6f,1),X0+16,Y0+73,280*FMath::Clamp(RPM/8000.f,0.f,1.f),6);
        return;
    }
    auto* Walker = Cast<AWalker>(PlayerOwner->GetPawn());
    if (!Walker) return;
    const float X = Canvas->SizeX * 0.5f;
    const float Y = Canvas->SizeY * 0.5f;
    auto* Target = Walker->Focus();
    DrawRect(FLinearColor::Black, X-4, Y-4, 8, 8);
    DrawRect(Target ? FLinearColor::Yellow : FLinearColor::White, X-2, Y-2, 4, 4);
    DrawRect(FLinearColor(0,0,0,0.75f), 16, 16, 700, 42);
    DrawText(TEXT("WASD  Run     Shift  Walk     Ctrl  Crouch     Space  Jump     Mouse  Look     E  Use     Tab  Board vehicle"), FLinearColor::White, 28, 28, nullptr, 1.15f);
    DrawRect(FLinearColor(0,0,0,0.75f), 16, 62, 330, 26);
    DrawText(TEXT("F8  Jump to the 737     F9  Race track     N  Map"), FLinearColor::White, 28, 66);
    if (Target)
    {
        DrawRect(FLinearColor(0,0,0,0.8f), X-100, Y+20, 200, 36);
        DrawText(FString(TEXT("[E]  ")) + Target->Prompt(), FLinearColor::White, X-86, Y+28, nullptr, 1.15f);
    }
    if (Walker->NearbyJet())
    {
        DrawRect(FLinearColor(0,0,0,0.8f),X-120,Y+72,240,40);
        DrawText(TEXT("[Tab]  Board United 737-800"),FLinearColor::White,X-106,Y+82,nullptr,1.15f);
    }
    else if (Walker->NearbyCar())
    {
        DrawRect(FLinearColor(0,0,0,0.8f),X-120,Y+72,240,40);
        DrawText(TEXT("[Tab]  Enter Skyline GT-R"),FLinearColor::White,X-106,Y+82,nullptr,1.15f);
    }
}

void ASimHUD::DrawWeather(const FSummerWeather& Sky,bool Readout)
{
    FVector Eye;
    FRotator Look;
    PlayerOwner->GetPlayerViewPoint(Eye,Look);
    const FVector Wind = Sky.Wind(Eye.Z*.01);
    const float W = Canvas->SizeX, H = Canvas->SizeY;
    if (Sky.Rain>0 && Eye.Z<160000)
    {
        APawn* Pawn = PlayerOwner->GetPawn();
        const auto* Car = Cast<ASkyline>(Pawn);
        const auto* Jet = Cast<AAirliner>(Pawn);
        const bool Glass = (Car && Car->Inside()) || (Jet && Jet->Inside());
        FCollisionQueryParams Query(SCENE_QUERY_STAT(RainCover),false,Pawn);
        if (!GetWorld()->LineTraceTestByChannel(Eye,Eye+FVector(0,0,5000),ECC_Visibility,Query))
        {
            FRandomStream Drops(737);
            const float T = GetWorld()->GetTimeSeconds();
            const float Drift = FVector::DotProduct(Wind,FRotationMatrix(Look).GetUnitAxis(EAxis::Y))
                *(Glass ? .015f : .065f);
            const double LocalRain = Sky.Rain*FMath::Clamp((160000.-Eye.Z)/80000.,0.,1.);
            // Canvas lines ignore alpha. Batch tapered drops with translucent vertex colours.
            FCanvasTriangleItem Streaks(FVector2D::ZeroVector,FVector2D::ZeroVector,FVector2D::ZeroVector,GWhiteTexture);
            Streaks.BlendMode = SE_BLEND_Translucent;
            Streaks.TriangleList.Reset(650);
            for (int I=0; I<650*LocalRain; ++I)
            {
                const float Speed = Drops.FRandRange(.7f,1.6f);
                const float Phase = FMath::Frac(Drops.FRand()+T*Speed*(Glass ? .32f : 1.4f));
                const float X = W*FMath::Frac(1+Drops.FRand()+Phase*Drift);
                const float Y = H*Phase;
                if (Glass)
                {
                    if (Y>H*(Jet ? .39f : .52f) || X<W*.12f || X>W*.88f) continue;
                    DrawRect(FLinearColor(.01f,.03f,.05f,.22f),X,Y,2,Speed*2);
                    DrawRect(FLinearColor(.84f,.93f,1,.5f),X,Y,1.3f,1);
                }
                else
                {
                    const float Length = Speed*H*.016f;
                    auto& Drop = Streaks.TriangleList.AddDefaulted_GetRef();
                    Drop.V0_Pos = FVector2D(X,Y);
                    Drop.V1_Pos = FVector2D(X+Drift*Length*W/H,Y+Length);
                    Drop.V2_Pos = Drop.V1_Pos+FVector2D(1.45f*FMath::Max(1.f,H/720),0);
                    Drop.V0_UV = Drop.V1_UV = Drop.V2_UV = FVector2D::ZeroVector;
                    Drop.V0_Color = FLinearColor(.66f,.8f,1,.025f);
                    Drop.V1_Color = Drop.V2_Color = FLinearColor(.66f,.8f,1,.19f*Speed);
                }
            }
            if (!Streaks.TriangleList.IsEmpty()) Canvas->DrawItem(Streaks);
        }
    }
    if (!Readout) return;
    DrawRect(FLinearColor(0,.01f,.03f,.78f),W-363,20,343,51);
    DrawText(FString::Printf(TEXT("F6  %s     Rain %.0f%%     Wet %.0f%%     Wind %.1f m/s"),
        Sky.Name(),Sky.Rain*100,Sky.Wetness*100,Wind.Size2D()),FLinearColor::White,W-352,29);
    DrawText(FString::Printf(TEXT("Surface   %.0f C     %.0f hPa     Humidity %.0f%%"),
        Sky.TemperatureC(),Sky.PressureHpa(),Sky.HumidityPct()),FLinearColor(.67f,.85f,1),W-352,47);
}
