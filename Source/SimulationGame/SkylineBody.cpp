#include "Skyline.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "ProceduralMeshComponent.h"
#include "VehicleArt.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

void ASkyline::BuildBody()
{
    FVehicleArt Art;
    if (!ensureMsgf(Art.Read(TEXT("Skyline")),TEXT("Failed to load Skyline.vmesh"))) return;
    auto* Chassis = GetRootComponent();
    const FVector Road(0,0,-54.66);
    Art.Mount(TEXT("Body"),Chassis,Road);
    Steering = Art.Mount(TEXT("Steering"),Chassis,Road+FVector(17,34,88.5));
    Tach = Art.Mount(TEXT("Tach"),Chassis,Road+FVector(38.33,27,87));
    Speedometer = Art.Mount(TEXT("Speed"),Chassis,Road+FVector(38.33,41,87));
    if (FApp::CanEverRender())
    {
        auto* Image = NewObject<UTextureRenderTarget2D>(this);
        Image->InitCustomFormat(512,128,PF_B8G8R8A8,false);
        RearView = NewObject<USceneCaptureComponent2D>(this);
        RearView->SetupAttachment(Chassis);
        RearView->SetRelativeLocationAndRotation({-234,0,57},FRotator(-5,180,0));
        RearView->FOVAngle = 78;
        RearView->CaptureSource = SCS_FinalColorLDR;
        RearView->PostProcessSettings = Camera->PostProcessSettings;
        RearView->TextureTarget = Image;
        RearView->bCaptureEveryFrame = false;
        RearView->bCaptureOnMovement = false;
        RearView->RegisterComponent();
        auto* Mirror = NewObject<UProceduralMeshComponent>(this);
        Mirror->SetupAttachment(Chassis);
        Mirror->SetRelativeLocation(Road+FVector(33.58,0,119));
        Mirror->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mirror->RegisterComponent();
        Mirror->CreateMeshSection(0,{{0,-9.6,2.4},{0,9.6,2.4},{0,9.6,-2.4},{0,-9.6,-2.4}},
            {0,2,1,0,3,2},{},{{1,0},{0,0},{0,1},{1,1}},{},{},false);
        auto* Base = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Vehicles/M_RearView.M_RearView"));
        if (auto* Material = Mirror->CreateDynamicMaterialInstance(0,Base))
            Material->SetTextureParameterValue(TEXT("Road"),Image);
    }
    for (const FChaosWheelSetup& Hub : Drive->WheelSetups)
    {
        auto* Pivot = NewObject<USceneComponent>(this);
        Pivot->SetupAttachment(Chassis);
        Pivot->SetRelativeLocation(Hub.AdditionalOffset);
        Pivot->RegisterComponent();
        Wheels.Add(Pivot);
        Art.Mount(TEXT("Wheel"),Pivot,FVector::ZeroVector,FRotator(0,Hub.AdditionalOffset.Y<0 ? 180 : 0,0));
    }
}

void ASkyline::UpdateInstruments()
{
    if (!Steering) return;
    if (RearView && GetController() && ViewIndex==2 && GetWorld()->GetTimeSeconds()>=NextMirror)
    {
        RearView->CaptureScene();
        NextMirror = GetWorld()->GetTimeSeconds()+1./25.;
    }
    Steering->SetRelativeRotation(FRotator(0,0,Drive->GetSteeringInput()*350));
    Tach->SetRelativeRotation(FRotator(0,0,-126+252*(Systems.Running ? Drive->GetEngineRotationSpeed() : 0.f)/8000));
    Speedometer->SetRelativeRotation(FRotator(0,0,-126+252*FMath::Abs(Drive->GetForwardSpeed())*0.036/320));
}
