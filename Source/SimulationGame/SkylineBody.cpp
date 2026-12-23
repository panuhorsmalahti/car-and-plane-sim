#include "Skyline.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "ProceduralMeshComponent.h"
#include "VehicleArt.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/CanvasRenderTarget2D.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "CanvasItem.h"
#include "Components/TextRenderComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

void ASkyline::BuildBody()
{
    FVehicleArt Art;
    if (!ensureMsgf(Art.Read(TEXT("Skyline")),TEXT("Failed to load Skyline.vmesh"))) return;
    auto* Chassis = GetRootComponent();
    const FVector Road(0,0,-54.66);
    TArray<TPair<FName,UMaterialInstanceDynamic*>> Materials;
    Art.Mount(TEXT("Body"),Chassis,Road,FRotator::ZeroRotator,&Materials);
    Steering = Art.Mount(TEXT("Steering"),Chassis,Road+FVector(17,34,78));
    Tach = Art.Mount(TEXT("Tach"),Chassis,Road+FVector(36.8,27,88.3));
    Speedometer = Art.Mount(TEXT("Speed"),Chassis,Road+FVector(36.8,42,88.3));
    FuelNeedle = Art.Mount(TEXT("Fuel"),Chassis,Road+FVector(36.8,53.5,85));
    CoolantNeedle = Art.Mount(TEXT("Coolant"),Chassis,Road+FVector(36.8,15,85));
    OilNeedle = Art.Mount(TEXT("Oil"),Chassis,Road+FVector(36.3,27,83.8));
    GearLever = Art.Mount(TEXT("GearLever"),Chassis,Road+FVector(15,0,62));
    HandbrakeLever = Art.Mount(TEXT("Handbrake"),Chassis,Road+FVector(-11,9,55));
    Odometer = NewObject<UTextRenderComponent>(this);
    Odometer->SetupAttachment(Chassis);
    Odometer->SetRelativeLocationAndRotation(Road+FVector(36.49,42,83.5),FRotator(0,180,0));
    Odometer->SetHorizontalAlignment(EHTA_Center);
    Odometer->SetVerticalAlignment(EVRTA_TextCenter);
    Odometer->SetTextRenderColor(FColor(26,30,22));
    Odometer->SetWorldSize(1.35f);
    Odometer->SetText(FText::FromString(TEXT("000000")));
    Odometer->RegisterComponent();
    if (FApp::CanEverRender())
    {
        MfdImage = UCanvasRenderTarget2D::CreateCanvasRenderTarget2D(this,UCanvasRenderTarget2D::StaticClass(),720,400);
        for (const auto& Pair : Materials)
            if (Pair.Key==FName(TEXT("scr:R34_MFD"))) MfdMaterial = Pair.Value;
        if (MfdImage && MfdMaterial)
        {
            MfdImage->ClearColor = FLinearColor::Black;
            MfdImage->OnCanvasRenderTargetUpdate.AddDynamic(this,&ASkyline::RenderMfd);
            MfdMaterial->SetTextureParameterValue(TEXT("Surface"),MfdImage);
            MfdImage->UpdateResource();
        }
        auto MakeMirror = [&](FVector CapturePosition,FRotator Direction,float Fov,FVector Surface,
                              float HalfWidth,float HalfHeight,int32 Width,int32 Height)
        {
            auto* Image = NewObject<UTextureRenderTarget2D>(this);
            Image->InitCustomFormat(Width,Height,PF_B8G8R8A8,false);
            auto* Capture = NewObject<USceneCaptureComponent2D>(this);
            Capture->SetupAttachment(Chassis);
            Capture->SetRelativeLocationAndRotation(CapturePosition,Direction);
            Capture->FOVAngle = Fov;
            Capture->CaptureSource = SCS_FinalColorLDR;
            Capture->PostProcessSettings = Camera->PostProcessSettings;
            Capture->TextureTarget = Image;
            Capture->bCaptureEveryFrame = false;
            Capture->bCaptureOnMovement = false;
            Capture->RegisterComponent();
            auto* Mirror = NewObject<UProceduralMeshComponent>(this);
            Mirror->SetupAttachment(Chassis);
            Mirror->SetRelativeLocation(Surface);
            Mirror->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Mirror->RegisterComponent();
            Mirror->CreateMeshSection(0,{{0,-HalfWidth,HalfHeight},{0,HalfWidth,HalfHeight},
                {0,HalfWidth,-HalfHeight},{0,-HalfWidth,-HalfHeight}},
                {0,2,1,0,3,2},{},{{1,0},{0,0},{0,1},{1,1}},{},{},false);
            auto* Base = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Vehicles/M_RearView.M_RearView"));
            if (auto* Material = Mirror->CreateDynamicMaterialInstance(0,Base))
                Material->SetTextureParameterValue(TEXT("Road"),Image);
            // Exclude the display itself to prevent recursive capture.
            Capture->HideComponent(Mirror);
            return Capture;
        };
        RearView = MakeMirror({-234,0,57},FRotator(-5,180,0),78,Road+FVector(33.58,0,119),9.6f,2.4f,512,128);
        for (double Side : {-1.,1.})
        {
            SideMirrors.Add(MakeMirror(Road+FVector(55.8,Side*94,95),FRotator(-4,180-Side*9,0),
                55,Road+FVector(55.88,Side*94,95),7.4f,3.3f,320,144));
        }
    }
    for (int32 I=0;I<Drive->WheelSetups.Num();++I)
    {
        const FChaosWheelSetup& Hub = Drive->WheelSetups[I];
        auto* Upright = NewObject<USceneComponent>(this);
        Upright->SetupAttachment(Chassis);
        Upright->SetRelativeLocation(Hub.AdditionalOffset);
        Upright->RegisterComponent();
        WheelUprights.Add(Upright);
        auto* Spin = NewObject<USceneComponent>(this);
        Spin->SetupAttachment(Upright);
        Spin->RegisterComponent();
        Wheels.Add(Spin);
        const FRotator Mirrored(0,Hub.AdditionalOffset.Y<0 ? 180 : 0,0);
        Art.Mount(TEXT("Wheel"),Spin,FVector::ZeroVector,Mirrored);
        Art.Mount(I<2 ? TEXT("FrontRotor") : TEXT("RearRotor"),Spin,FVector::ZeroVector,Mirrored);
        const FName BrakeLayer(Hub.AdditionalOffset.Y<0
            ? (I<2 ? TEXT("FrontCaliperLeft") : TEXT("RearCaliperLeft"))
            : (I<2 ? TEXT("FrontCaliper") : TEXT("RearCaliper")));
        Art.Mount(BrakeLayer,Upright);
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
    if (SideMirrors.Num()==2 && GetController() && Inside() && GetWorld()->GetTimeSeconds()>=NextSideMirror)
    {
        SideMirrors[NextSide]->CaptureScene();
        NextSide = 1-NextSide;
        NextSideMirror = GetWorld()->GetTimeSeconds()+1./18.;
    }
    Steering->SetRelativeRotation(FRotator(0,0,Drive->GetSteeringInput()*350));
    const float Rpm = Systems.Running ? Drive->GetEngineRotationSpeed() : 0.f;
    const float Speed = FMath::Abs(Drive->GetForwardSpeed())*.036f;
    Tach->SetRelativeRotation(FRotator(0,0,-138+276*FMath::Clamp(Rpm/10000.f,0.f,1.f)));
    Speedometer->SetRelativeRotation(FRotator(0,0,-138+276*FMath::Clamp(Speed/180.f,0.f,1.f)));
    FuelNeedle->SetRelativeRotation(FRotator(0,0,-135+100*FMath::Clamp(Systems.Fuel/65.f,0.f,1.f)));
    CoolantNeedle->SetRelativeRotation(FRotator(0,0,145-110*FMath::Clamp((Systems.Coolant-40)/90.f,0.f,1.f)));
    OilNeedle->SetRelativeRotation(FRotator(0,0,-128-104*FMath::Clamp(Systems.OilPressure(Rpm)/8.f,0.f,1.f)));
    const int32 Gear = Drive->GetCurrentGear();
    const float Gate = Gear>0 ? (Gear-1)/2-1 : Gear<0 ? 2.f : 0.f;
    const float Fore = Gear>0 ? (Gear%2 ? 10.f : -10.f) : Gear<0 ? -10.f : 0.f;
    GearLever->SetRelativeRotation(FRotator(Fore,0,Gate*10));
    HandbrakeLever->SetRelativeRotation(FRotator(Drive->GetHandbrakeInput() ? 24.f : 0.f,0,0));
    if (GetWorld()->GetTimeSeconds()>=NextMfd)
    {
        NextMfd = GetWorld()->GetTimeSeconds()+.1;
        Odometer->SetText(FText::FromString(FString::Printf(TEXT("%06d"),FMath::FloorToInt(DistanceKm))));
        if (MfdMaterial) MfdMaterial->SetScalarParameterValue(TEXT("Power"),Systems.Running || Systems.Starter>0 ? 1.f : 0.f);
        if (MfdImage && GetController() && Inside()) MfdImage->UpdateResource();
    }
}

void ASkyline::RenderMfd(UCanvas* Canvas,int32 Width,int32 Height)
{
    if (!Canvas || !GEngine || !Drive) return;
    auto* Font = GEngine->GetSmallFont();
    if (!Font) return;
    const FLinearColor Ink(.83f,.86f,.91f), Dim(.18f,.24f,.32f), Green(.09f,.64f,.25f);
    auto Rect = [&](float X,float Y,float W,float H,FLinearColor Color)
    {
        FCanvasTileItem Item(FVector2D(X,Y),FVector2D(W,H),Color);
        Item.BlendMode=SE_BLEND_Opaque;
        Canvas->DrawItem(Item);
    };
    auto Text = [&](float X,float Y,const FString& Value,float Scale)
    {
        FCanvasTextItem Item(FVector2D(X,Y),FText::FromString(Value),Font,Ink);
        Item.Scale=FVector2D(Scale,Scale);
        Canvas->DrawItem(Item);
    };
    Rect(0,0,Width,Height,FLinearColor(.008f,.012f,.026f));
    Text(15,7,TEXT("MULTI FUNCTION DISPLAY"),1.8f);
    const float Speed=FMath::Abs(Drive->GetForwardSpeed())*.036f;
    const float RPM=Systems.Running ? Drive->GetEngineRotationSpeed() : 0.f;
    struct FRow { const TCHAR* Name; FString Value; float Fraction; };
    const FRow Rows[] = {
        {TEXT("THROTTLE"),FString::Printf(TEXT("%.0f %%"),Drive->GetThrottleInput()*100),Drive->GetThrottleInput()},
        {TEXT("OIL PRESS"),FString::Printf(TEXT("%.1f bar"),Systems.OilPressure(RPM)),Systems.OilPressure(RPM)/8.f},
        {TEXT("W-TEMP"),FString::Printf(TEXT("%.0f C"),Systems.Coolant),Systems.Coolant/130},
        {TEXT("FUEL"),FString::Printf(TEXT("%.1f L"),Systems.Fuel),Systems.Fuel/65},
        {TEXT("BRAKE TEMP"),FString::Printf(TEXT("%.0f C"),Systems.Brakes),Systems.Brakes/650},
        {TEXT("TYRE PRESS"),FString::Printf(TEXT("%.2f bar"),Systems.Pressure),Systems.Pressure/3},
        {TEXT("SPEED"),FString::Printf(TEXT("%.0f km/h"),Speed),Speed/180}
    };
    for (int32 I=0;I<UE_ARRAY_COUNT(Rows);++I)
    {
        const float Y=46+I*47;
        Rect(10,Y,700,44,Dim);
        Rect(12,Y+2,696,40,FLinearColor(.012f,.017f,.036f));
        Text(19,Y+11,Rows[I].Name,1.65f);
        Rect(254,Y+8,236,27,FLinearColor(.028f,.037f,.055f));
        Rect(254,Y+8,236*FMath::Clamp(Rows[I].Fraction,0.f,1.f),27,Green);
        Text(506,Y+11,Rows[I].Value,1.65f);
    }
}
