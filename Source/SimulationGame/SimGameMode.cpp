#include "SimGameMode.h"
#include "Controllers.h"
#include "Airfields.h"
#include "GhostCar.h"
#include "PhotoMode.h"
#include "CarDamage.h"
#include "Race.h"
#include "Career.h"
#include "CareerJob.h"
#include "Film.h"
#include "Misc/ScopeExit.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "HelsinkiTraffic.h"
#include "Components/InputComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UseTarget.h"
#include "VehicleMesh.h"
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
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "CanvasItem.h"
#include "GlobalRenderResources.h"
#include "Engine/PointLight.h"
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
}

void ASimGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    Super::InitGame(MapName, Options, ErrorMessage);
    ColdStart = UGameplayStatics::HasOption(Options,TEXT("Cold"));
    RaceStart = UGameplayStatics::HasOption(Options,TEXT("Race"));
    Depart = UGameplayStatics::HasOption(Options,TEXT("Depart"));
    Origin = EndOf(UGameplayStatics::ParseOption(Options,TEXT("From")));
    Goal = EndOf(UGameplayStatics::ParseOption(Options,TEXT("To")));
    // A season asked for on the way in holds until the menu changes it.
    static const TCHAR* Seasons[] = {TEXT("Summer"),TEXT("Autumn"),TEXT("Winter"),TEXT("Spring")};
    for (int32 I=0; I<4; ++I) if (UGameplayStatics::HasOption(Options,Seasons[I]) || FParse::Param(FCommandLine::Get(),Seasons[I])) SeasonAsked = I;
    if (const FString Hour = UGameplayStatics::ParseOption(Options,TEXT("Hour")); !Hour.IsEmpty()) Clock.Set(FCString::Atof(*Hour));
    // A sky asked for holds too, and is there from the start.
    if (const FString Sky = UGameplayStatics::ParseOption(Options,TEXT("Sky")); !Sky.IsEmpty())
    {
        Weather.Mode = Sky==TEXT("Fog") ? FSimWeather::Fog : Sky==TEXT("Shower") ? FSimWeather::Shower : FSimWeather::Clear;
        Weather.Mist = Weather.Mode==FSimWeather::Fog;
        Weather.Rain = Weather.Mode==FSimWeather::Shower;
        if (SeasonAsked!=FSimWeather::Winter) Weather.Wetness = Weather.Rain;
    }
    Surface = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/M_Surface.M_Surface"));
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
    if (auto* Soil = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/M_Slabs.M_Slabs")))
    {
        auto* Look = Yard->GetStaticMeshComponent()->CreateDynamicMaterialInstance(0,Soil);
        Look->SetVectorParameterValue(TEXT("Color"),FLinearColor(.2f,.205f,.21f));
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

    BuildDaylight();

    auto* Fill = World->SpawnActor<APointLight>(FVector(HX+550,HY+0,220), FRotator::ZeroRotator);
    Fill->GetLightComponent()->SetMobility(EComponentMobility::Movable);
    auto* Bounce = CastChecked<UPointLightComponent>(Fill->GetLightComponent());
    Bounce->SetIntensityUnits(ELightUnits::Candelas);
    Bounce->SetIntensity(3.f);
    Bounced = Bounce;
    GarageDoor = Door;
    DoorShut = Door->GetActorLocation().Y;
    // Two rows of fluorescent battens, 4500 lumens each. The switch by the door turns them on.
    TArray<FVector> Battens;
    for (double X : {455.,745.}) for (double Y : {-265.,265.}) Battens.Add({HX+X,HY+Y,295});
    TArray<ULightComponent*> Lamps = Ceiling(FBox(FVector(HX+312,HY-530,0),FVector(HX+890,HY+530,300)),Battens,{24,150},4500,4000);
    for (auto* Lamp : Lamps) Lamp->SetVisibility(false);
    // Hangar 01: high-bay lamps under the roof trusses, always on. Each stands for several: 21 of 28,000 lumens in all.
    TArray<FVector> Bays;
    for (double X : {-2400.,-960.,960.,2400.}) for (double Y : {-1300.,1300.}) Bays.Add({X,Helsinki::Stand+Y,1700});
    Ceiling(FBox(FVector(-3100,Helsinki::Stand-2480,0),FVector(3100,Helsinki::Stand+2480,1900)),Bays,{60,240},73500,5000);

    // Through-wall switches are reachable from either side of the entrance.
    auto Switch = [&](double Y, AActor* Panel, TConstArrayView<ULightComponent*> Bulbs, FVector Color)
    {
        auto* Button = World->SpawnActor<AUseTarget>(FVector(HX+325,HY+Y,160), FRotator::ZeroRotator);
        Button->SetActorScale3D({0.86,0.32,0.44});
        Button->Configure(Panel, Bulbs);
        auto* Mesh = CastChecked<UStaticMeshComponent>(Button->GetRootComponent());
        Mesh->SetMaterial(0, Surface);
        Mesh->SetVectorParameterValueOnMaterials(TEXT("Color"), Color);
    };
    Switch(-190, Door, {}, {0.1,0.55,0.9});
    Switch(-240, nullptr, Lamps, {1,0.65,0.1});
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
    if (!Land.Load()) { UE_LOG(LogTemp,Error,TEXT("Content/Land/Helsinki.land is missing: the world ends at the airport")); }
    else
    {
        Land.North = MakeShared<FLand>();
        if (!Land.North->Load(TEXT("Tampere"))) Land.North.Reset();
    }
    Map.Land = &Land;
    for (const FBox2D& Part : Land.OwnGround())
        Box(FVector(Part.GetCenter(),-60),FVector(Part.GetSize(),120),{0.095f,0.205f,0.055f})->SetActorHiddenInGame(true);
    BuildHelsinki();
    BuildPirkkala();
    if (Pavement)
    {
        // These are boxes without the measures that roads carry.
        auto* Plain = Course->GetStaticMeshComponent()->CreateDynamicMaterialInstance(0,Pavement->GetMaterial());
        Plain->SetVectorParameterValue(TEXT("Color"),VehicleMesh::Palette[VehicleMesh::Asphalt]);
        Plain->SetScalarParameterValue(TEXT("Roads"),0);
        Approach->GetStaticMeshComponent()->SetMaterial(0,Plain);
    }
    if (!Land.Ready()) Box({0,0,-100},{4000000,4000000,200},{0.095f,0.205f,0.055f});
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
        InputComponent->BindKey(EKeys::F5,IE_Pressed,this,&ASimGameMode::StepClock);
        InputComponent->BindKey(EKeys::F8,IE_Pressed,this,&ASimGameMode::TeleportToAircraft);
        InputComponent->BindKey(EKeys::F9,IE_Pressed,this,&ASimGameMode::TeleportToTrack);
        BindMenuKeys();
        Ghost = GetWorld()->SpawnActor<AGhostCar>();
        if (const FJob* What = FCareer::Find(UGameplayStatics::ParseOption(OptionsString,TEXT("Job"))))
        {
            Job = GetWorld()->SpawnActor<ACareerJob>();
            if (Job && !Job->Begin(*What)) { Job->Destroy(); Job = nullptr; }
        }
        if (auto* Car = Cast<ASkyline>(PC->GetPawn()); Car && Track.Contains(Car->GetActorLocation()))
        {
            if (RaceStart) StartRace(*Car);
            else Car->PlaceAt(Track.Pose(-8,-310,62));
        }
    }
    // Rain goes where the camera ended up, so it is placed after everything has moved.
    EachFrame = FWorldDelegates::OnWorldPostActorTick.AddWeakLambda(this,[this](UWorld* World,ELevelTick,float Dt)
    {
        if (World!=GetWorld()) return;
        Rehearsal.Advance(*this);
        if (const auto* PC = World->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
            Trod.Follow(*this,PC->PlayerCameraManager->GetCameraLocation(),World->IsPaused() ? 0.f : Dt);
        if (Grade) Sight.Advance(World->IsPaused() ? 0.f : Dt,*Grade);
        Rainfall.Update(*this,World->IsPaused() ? 0.f : Dt);
        Surroundings.Update(*this,World->IsPaused() ? 0.f : Dt);
        Soundscape.Update(*this,World->IsPaused() ? 0.f : Dt);
    });
    BeforeFrame = FWorldDelegates::OnWorldPreActorTick.AddWeakLambda(this,[this](UWorld* World,ELevelTick,float) { if (World==GetWorld()) FControllers::Get().Update(*World); });
    AfterFrame = FWorldDelegates::OnWorldTickEnd.AddWeakLambda(this,[this](UWorld* World,ELevelTick,float) { if (World==GetWorld()) Surroundings.Draw(World); });
    // The engine's advice to level designers has no place over the game.
    GAreScreenMessagesEnabled = false;
    FSimSettings::Get().Load();
    FSimSettings::Get().Apply();
    FSimSettings::UpgradeGraphics();
    Rehearsal.Begin(*this);
    if (UGameplayStatics::HasOption(OptionsString,TEXT("Film"))) GetWorld()->SpawnActor<AFilm>();
}

void ASimGameMode::EndPlay(const EEndPlayReason::Type Reason)
{
    FWorldDelegates::OnWorldPreActorTick.Remove(BeforeFrame);
    FWorldDelegates::OnWorldPostActorTick.Remove(EachFrame);
    FWorldDelegates::OnWorldTickEnd.Remove(AfterFrame);
    Super::EndPlay(Reason);
}

void ASimGameMode::Tread(bool Force)
{
    const auto* PC = GetWorld()->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager) return;
    const FVector Eye = Force && PC->GetPawn() ? PC->GetPawn()->GetActorLocation() : PC->PlayerCameraManager->GetCameraLocation();
    TArray<FVector> Solid;
    auto Add = [&](const FVector& P) { if (P.Z-Land.Height(FVector2D(P))<40000) Solid.Add(P); };
    Add(Eye);
    for (TActorIterator<ASkyline> It(GetWorld()); It; ++It) Add(It->GetActorLocation());
    for (TActorIterator<AWalker> It(GetWorld()); It; ++It) Add(It->GetActorLocation());
    Land.Stream(Eye,Solid);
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
    Bind(EKeys::F10,&ASimGameMode::TogglePhoto);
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
    if (!PC || Front.Open() || Photo || Rehearsal.Busy()) return;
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

void ASimGameMode::TogglePhoto()
{
    if (Photo) { Photo->End(); return; }
    if (Front.Screen==FMainMenu::EScreen::Loading || Rehearsal.Busy()) return;
    if (Map.Open) ToggleMap();
    if (Front.Open())
    {
        Menu.Open = false;
        Front.Show(*this,FMainMenu::EScreen::Closed);
        SetMouseFree(false);
    }
    if (!APhotoMode::Begin(*this)) UGameplayStatics::SetGamePaused(this,false);
}

void ASimGameMode::ToggleMenu()
{
    using EScreen = FMainMenu::EScreen;
    if (FControllers::Get().Asking()) { FControllers::Get().Skip(); return; }
    if (Photo) { Photo->End(); return; }
    if (Map.Open) { ToggleMap(); return; }
    if (Front.Screen==EScreen::Loading || Rehearsal.Busy()) return;
    if (Front.Screen==EScreen::NewGame || Front.Screen==EScreen::Options || Front.Screen==EScreen::Career)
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

void ASimGameMode::OpenOptions(const TCHAR* Title)
{
    Front.Show(*this,FMainMenu::EScreen::Options);
    FControllers::Get().Look();
    Menu.Build(*this);
    Menu.Page = FMath::Max(0,Menu.Pages.IndexOfByPredicate([Title](const FSettingsMenu::FPage& P) { return Title && P.Title==Title; }));
    Menu.Row = 0;
    Menu.Open = true;
}

void ASimGameMode::OpenCareer()
{
    if (!Front.Open()) ToggleMenu();
    if (Front.Open()) Front.Show(*this,FMainMenu::EScreen::Career);
}

void ASimGameMode::StartGame(const FString& Options)
{
    if (Front.Screen==FMainMenu::EScreen::Loading) return;
    Menu.Open = false;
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
    if (Race && !Race->Begin(Car,Job && Car.Owned ? Job->Job->Rules : ARace::Chosen())) Race->End();
}

void ASimGameMode::HideResults()
{
    if (Photo) return;
    if (Job && Job->Over()) { OpenCareer(); return; }
    if (Race) Race->SkipQualifying();
    if (Race && Race->Phase==ARace::EPhase::Over) Race->ShowResults = !Race->ShowResults;
}

void ASimGameMode::TeleportToTrack()
{
    // A job starts over from the career menu, not here.
    if (Job) return;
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
    if (const auto* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
        Woods.Stream(PC->PlayerCameraManager->GetCameraLocation(),Seconds);
        Tread();
    {
        const auto* PC = GetWorld()->GetFirstPlayerController();
        Weather.SetSeason(FSimWeather::ESeason(SeasonAsked>=0 ? SeasonAsked : FMath::Clamp(FMath::RoundToInt32(FSimSettings::Get().Season),0,3)));
        Clock.Season(Weather.Season);
        if (PC && PC->PlayerCameraManager) Weather.Advance(Seconds,FVector2D(PC->PlayerCameraManager->GetCameraLocation()));
        else Weather.Advance(Seconds);
    }
    Clock.Advance(Seconds,FSimSettings::Get().TimeRate);
    UpdateDaylight();
    if (const auto* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
        Lamplight.Follow(PC->PlayerCameraManager->GetCameraLocation(),PC->PlayerCameraManager->GetCameraRotation().Vector(),LampLevel,Sight.Lamp);
    Sight.Meter(*this);
    ShineInside(Seconds);
}

void ASimHUD::DrawHUD()
{
    Super::DrawHUD();
    if (!Canvas || !PlayerOwner) return;
    // The film is drawn larger than it is shown; its instruments are laid out for the size it is shown at.
    static const bool Filmed = FCString::Strifind(FCommandLine::Get(),TEXT("-Film="))!=nullptr;
    const int32 Wide = Canvas->SizeX, Tall = Canvas->SizeY;
    const float Larger = Filmed ? FMath::Max(1.f,Tall/1080.f) : 1.f;
    if (Larger>1)
    {
        Canvas->SizeX = FMath::RoundToInt(Wide/Larger);
        Canvas->SizeY = FMath::RoundToInt(Tall/Larger);
        Canvas->Canvas->PushAbsoluteTransform(FScaleMatrix(FVector(Larger,Larger,1)));
    }
    ON_SCOPE_EXIT
    {
        if (Larger<=1) return;
        Canvas->Canvas->PopTransform();
        Canvas->SizeX = Wide;
        Canvas->SizeY = Tall;
    };
    // Tell the launcher to drop its loading screen once frames are settling.
    auto* Mode = GetWorld()->GetAuthGameMode<ASimGameMode>();
    if (Mode && Mode->Rehearsal.Busy())
    {
        FMainMenu::Wait(*this,*Canvas,Canvas->SizeX,Canvas->SizeY,Mode->Rehearsal.Share());
        return;
    }
    if (FString Ready; ++DrawnFrames==2 && FParse::Value(FCommandLine::Get(),TEXT("ReadyFile="),Ready))
        FFileHelper::SaveStringToFile(TEXT("ready"),*Ready);
    const FSimSettings& Preferences = FSimSettings::Get();
    if (Mode && Mode->Photo) { Mode->Photo->Draw(*this,*Canvas); return; }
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
    if (Mode && Mode->Job)
    {
        if (Preferences.Hud) Mode->Job->DrawPanel(*this,*Canvas);
        Mode->Job->DrawResult(*this,*Canvas);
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
            DrawRect(FLinearColor(0,0,0,.8f),Canvas->SizeX-343,Canvas->SizeY-188,323,31);
            DrawText(FString::Printf(TEXT("%.0f lux    EV %.1f    eye %+.1f stops"),Game->Sight.Lux,FEyesight::Exposure(Game->Sight.Lux),Game->Sight.Stops),
                FLinearColor::White,Canvas->SizeX-330,Canvas->SizeY-179);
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
            DrawRect(FLinearColor(0,0.01f,0.03f,0.85f),20,20,1110,40);
            DrawText(FString(TEXT("W/S Drive  A/D Steer  Q/E Shift  Shift Clutch  Space Brake  Mouse Look  L Lights  K Main beam  Z/X Signal  V Wipers  C View  R Reset  F8 737  F9 Track  F10 Photo  N Map  Esc Menu  ")) + Car->ExitPrompt(), FLinearColor::White,30,32);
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
    DrawText(TEXT("F8  737     F9  Race track     F10  Photo     N  Map"), FLinearColor::White, 28, 66);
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

void ASimHUD::DrawWeather(const FSimWeather& Sky,bool Readout)
{
    FVector Eye;
    FRotator Look;
    PlayerOwner->GetPlayerViewPoint(Eye,Look);
    const FVector Wind = Sky.Wind(Eye.Z*.01);
    const float W = Canvas->SizeX;
    if (!Readout) return;
    DrawRect(FLinearColor(0,.01f,.03f,.78f),W-363,20,343,51);
    DrawText(FString::Printf(TEXT("F5  %s   F6  %s   %s %.0f%%   %s %.0f%%   Wind %.0f m/s"),
        *GetWorld()->GetAuthGameMode<ASimGameMode>()->Clock.Text(),Sky.Name(),Sky.Frozen() ? TEXT("Snow") : TEXT("Rain"),Sky.Rain*100,
        Sky.Frozen() ? TEXT("On roads") : TEXT("Wet"),(Sky.Frozen() ? Sky.Road : Sky.Wetness)*100,Wind.Size2D()),FLinearColor::White,W-352,29);
    DrawText(FString::Printf(TEXT("%s   %.0f C     %.0f hPa     Humidity %.0f%%"),Sky.SeasonName(),
        Sky.TemperatureC(),Sky.PressureHpa(),Sky.HumidityPct()),FLinearColor(.67f,.85f,1),W-352,47);
}
