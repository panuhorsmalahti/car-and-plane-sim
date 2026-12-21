#include "SimGameMode.h"
#include "UseTarget.h"
#include "Walker.h"
#include "Helsinki.h"
#include "Airliner.h"
#include "Skyline.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PointLight.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

ASimGameMode::ASimGameMode()
{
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
    Box({0,0,-12}, {6000,6000,20}, {0.14f,0.33f,0.09f});
    Box({0,0,-5}, {2000,1100,10}, {0.32f,0.32f,0.32f});
    Box({900,0,150}, {20,1100,300}, Timber);
    for (int Sign : {-1, 1})
    {
        Box({Sign*2990.,0,55}, {20,6000,114}, Trim);
        Box({600,Sign*540.,150}, {600,20,300}, Timber);
        Box({300,Sign*350.,150}, {20,380,300}, Timber);
        // Keep the panel pocket inaccessible from inside.
        Box({350,Sign*350.,150}, {20,380,300}, Timber);
    }
    Box({300,0,270}, {20,320,60}, Trim);
    Box({600,0,310}, {690,1180,20}, Trim);
    auto* Door = Box({325,0,120}, {12,320,240}, {0.12f,0.21f,0.31f});

    auto* Sun = World->SpawnActor<ADirectionalLight>(FVector(0,0,900), FRotator(-45,25,0));
    Sun->GetLightComponent()->SetMobility(EComponentMobility::Movable);
    auto* Sunlight = CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
    Sunlight->SetIntensity(6.f);
    Sunlight->SetAtmosphereSunLight(true);
    auto* Sky = NewObject<USkyAtmosphereComponent>(Sun);
    Sky->RegisterComponent();

    // Capture the summer sky once, above the roof, to light surfaces in shade.
    auto* Ambient = World->SpawnActor<ASkyLight>(FVector(0,0,600), FRotator::ZeroRotator)->GetLightComponent();
    Ambient->SetMobility(EComponentMobility::Movable);
    Ambient->SetIntensity(8.f);
    Ambient->SetLightColor(FLinearColor(1.f, 0.78f, 0.55f));
    Ambient->RecaptureSky();

    auto* Fill = World->SpawnActor<APointLight>(FVector(550,0,220), FRotator::ZeroRotator);
    Fill->GetLightComponent()->SetMobility(EComponentMobility::Movable);
    auto* Bounce = CastChecked<UPointLightComponent>(Fill->GetLightComponent());
    Bounce->SetIntensityUnits(ELightUnits::Candelas);
    Bounce->SetIntensity(3.f);
    auto* Fixture = World->SpawnActor<APointLight>(FVector(600,0,260), FRotator::ZeroRotator);
    auto* Lamp = CastChecked<UPointLightComponent>(Fixture->GetLightComponent());
    Lamp->SetMobility(EComponentMobility::Movable);
    Lamp->SetIntensityUnits(ELightUnits::Candelas);
    Lamp->SetIntensity(24.f);
    Lamp->SetVisibility(false);

    // Through-wall switches are reachable from either side of the entrance.
    auto Switch = [&](double Y, AActor* Panel, UPointLightComponent* Bulb, FVector Color)
    {
        auto* Button = World->SpawnActor<AUseTarget>(FVector(325,Y,160), FRotator::ZeroRotator);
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
    Box({0,-2990,55},{6000,20,114},Trim);
    Box({-1960,2990,55},{2080,20,114},Trim);
    Box({1540,2990,55},{2920,20,114},Trim);
    Box({-420,4275,-10},{1000,7450,20},Asphalt);
    Box({0,20000,-10},{80000,24000,20},Asphalt);
    MarkCourse();
    for (double Sign : {-1.,1.})
    {
        Box({-420+Sign*510,5500,45},{20,5000,90},Trim);
        Box({Sign*40000,20000,45},{60,24000,90},Trim);
    }
    for (double Sign : {-1.,1.}) Box({Sign*21000,32000,45},{38000,60,90},Trim);
    // Giant scaled cube LODs can cover paint. Keep collision separate from the tiled visual ground.
    Box({0,516000,-25},{2000000,968000,50},{0.095f,0.205f,0.055f})->SetActorHiddenInGame(true);
    BuildHelsinki();
    Box({0,0,-115},{4000000,4000000,200},{0.095f,0.205f,0.055f})->SetActorHiddenInGame(true);
    if (UGameplayStatics::HasOption(Options,TEXT("Fly")))
    {
        World->SpawnActor<ASkyline>(FVector(-420,140,75),FRotator(0,90,0));
        DefaultPawnClass = AAirliner::StaticClass();
        DrivewayStart = World->SpawnActor<APlayerStart>(AAirliner::Start,FRotator::ZeroRotator);
        return;
    }
    World->SpawnActor<AAirliner>(FVector(0,Helsinki::Stand,330),FRotator::ZeroRotator);
    Box({-20460,8000,45},{39080,60,90},Trim);
    Box({20040,8000,45},{39920,60,90},Trim);
    if (UGameplayStatics::HasOption(Options,TEXT("Drive")))
    {
        DefaultPawnClass = ASkyline::StaticClass();
        DrivewayStart = World->SpawnActor<APlayerStart>(FVector(-32000,14000,100), FRotator::ZeroRotator);
    }
    else
    {
        const bool AtAirport = UGameplayStatics::HasOption(Options,TEXT("Airport"));
        World->SpawnActor<ASkyline>(AtAirport ? FVector(180,Helsinki::Parking-825,75) : FVector(-420,140,75),FRotator(0,90,0));
        if (AtAirport)
            DrivewayStart = World->SpawnActor<APlayerStart>(FVector(1080,Helsinki::Stand-2660,100),FRotator(0,90,0));
        else DrivewayStart = World->SpawnActor<APlayerStart>(FVector(-730,-85,100), FRotator(0,36,0));
    }
}

AActor* ASimGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
    return DrivewayStart ? DrivewayStart.Get() : Super::ChoosePlayerStart_Implementation(Player);
}

void ASimHUD::DrawHUD()
{
    Super::DrawHUD();
    if (!Canvas || !PlayerOwner) return;
    if (auto* Jet = Cast<AAirliner>(PlayerOwner->GetPawn()))
    {
        Jet->Instruments(*this, Canvas->SizeY);
        return;
    }
    if (auto* Car = Cast<ASkyline>(PlayerOwner->GetPawn()))
    {
        const int Gear = Car->Drive->GetCurrentGear();
        const int RPM = FMath::RoundToInt(Car->Drive->GetEngineRotationSpeed());
        const int Speed = FMath::RoundToInt(FMath::Abs(Car->Drive->GetForwardSpeed()) * 0.036f);
        const FString Label = Gear < 0 ? TEXT("R") : Gear == 0 ? TEXT("N") : FString::FromInt(Gear);
        DrawRect(FLinearColor(0,0.01f,0.03f,0.85f),20,20,640,40);
        DrawText(FString(TEXT("W/S  Drive / Brake    A/D  Steer    Q/E  Shift    Space  Handbrake    C  View    R  Reset    ")) + Car->ExitPrompt(), FLinearColor::White,30,32);
        const FVector P = Car->GetActorLocation();
        const bool Returning = P.Y>Helsinki::Bend ? Car->GetActorForwardVector().X<-0.5 : Car->GetActorForwardVector().Y<-0.5;
        FString Route = Returning ? TEXT("HELSINKI     /     Follow the road back to the oval and garage") :
            P.Y<32000 ? TEXT("EFHK    /    Cross the oval toward the airport signs") :
            P.Y>Helsinki::Bend && P.X>-4500 ? TEXT("HANGAR 01    /    Park in the white bays. Walk to the blue switch.") :
            P.Y>Helsinki::Bend-15000 ? TEXT("EFHK    /    Slow for the right bend to Hangar 01") :
            FString::Printf(TEXT("%s    /    HELSINKI-VANTAA    %.1f km"),P.Y<310000 ? TEXT("HELSINKI") : TEXT("VANTAA"),
                (Helsinki::Bend-P.Y+41000)/100000.);
        DrawRect(FLinearColor(0,0.06f,0.12f,0.9f),20,66,465,32);
        DrawText(Route,FLinearColor::White,30,74);
        const float X0 = Canvas->SizeX - 332;
        const float Y0 = Canvas->SizeY - 112;
        DrawRect(FLinearColor(0,0.01f,0.03f,0.9f),X0,Y0,312,92);
        DrawText(FString::Printf(TEXT("%03d km/h    %s"), Speed,*Label), FLinearColor::White,X0+16,Y0+10,nullptr,2.1f);
        DrawText(FString::Printf(TEXT("%d RPM    /    SKYLINE GT-R    R34"),RPM), FLinearColor::White,X0+16,Y0+49);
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
