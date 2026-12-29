#include "Skyline.h"
#include "CarDamage.h"
#include "Lamps.h"
#include "R34Suspension.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "ProceduralMeshComponent.h"
#include "VehicleArt.h"
#include "Camera/CameraComponent.h"
#include "Engine/CanvasRenderTarget2D.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "CanvasItem.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

void ASkyline::BuildBody()
{
    FVehicleArt Art;
    if (!ensureMsgf(Art.Read(Rival ? TEXT("SkylineRival") : TEXT("Skyline")),TEXT("Failed to load the Skyline model"))) return;
    auto* Chassis = GetRootComponent();
    // Design ride height: hub at -22, tire squashed by its static deflection.
    const FVector Road(0,0,-22-(32.66f-R34Suspension::StaticTireDeflection));
    TArray<TPair<FName,UMaterialInstanceDynamic*>> Materials;
    TArray<UMeshComponent*> Rigid[2];
    auto* Coachwork = Art.MountSoft(TEXT("Coachwork"),Chassis,Road,FRotator::ZeroRotator,&Materials,&Rigid[0]);
    auto* Fittings = Art.MountSoft(TEXT("Body"),Chassis,Road,FRotator::ZeroRotator,&Materials,&Rigid[1]);
    if (Paint.A>0)
        for (const auto& Pair : Materials)
            if (Pair.Key==FName(TEXT("r34:paint"))) Pair.Value->SetVectorParameterValue(TEXT("Tint"),Paint);
    if (Rival) BuildOpponent(Road);
    Steering = Art.Mount(TEXT("Steering"),Chassis,Road+FVector(17,34,78));
    Tach = Art.Mount(TEXT("Tach"),Chassis,Road+FVector(42.05,27.9,89));
    Speedometer = Art.Mount(TEXT("Speed"),Chassis,Road+FVector(42.05,43.1,89));
    FuelNeedle = Art.Mount(TEXT("Fuel"),Chassis,Road+FVector(42.05,53.35,84.2));
    CoolantNeedle = Art.Mount(TEXT("Coolant"),Chassis,Road+FVector(42.05,17.65,84.2));
    OilNeedle = Art.Mount(TEXT("Oil"),Chassis,Road+FVector(42.3,27.9,86.4));
    GearLever = Art.Mount(TEXT("GearLever"),Chassis,Road+FVector(15,0,62));
    HandbrakeLever = Art.Mount(TEXT("Handbrake"),Chassis,Road+FVector(-7.5,12,55.2));
    // Right-hand drive: clutch nearest the centre, throttle by the door.
    for (const TPair<FName,float>& Pedal : {TPair<FName,float>(TEXT("PedalClutch"),24.f),
        TPair<FName,float>(TEXT("PedalBrake"),35.f),TPair<FName,float>(TEXT("PedalThrottle"),46.f)})
        Pedals.Add(Art.Mount(Pedal.Key,Chassis,Road+FVector(58,Pedal.Value,60)));
    Odometer = NewObject<UTextRenderComponent>(this);
    Odometer->SetupAttachment(Chassis);
    Odometer->SetRelativeLocationAndRotation(Road+FVector(42.44,43.1,84.75),FRotator(0,180,0));
    Odometer->SetHorizontalAlignment(EHTA_Center);
    Odometer->SetVerticalAlignment(EVRTA_TextCenter);
    Odometer->SetTextRenderColor(FColor(26,30,22));
    Odometer->SetWorldSize(1.5f);
    Odometer->SetText(FText::FromString(TEXT("000000")));
    Odometer->RegisterComponent();
    if (FApp::CanEverRender() && !Rival)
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
    }
    Lamps = NewObject<UCarLamps>(this);
    Lamps->SetupAttachment(Chassis);
    Lamps->RegisterComponent();
    Lamps->Fit(Materials,Road,Rival ? 1 : 2);
    for (const auto& Pair : Materials)
        if (Pair.Key==FName(TEXT("tex:R34_CLUSTER")) || Pair.Key==FName(TEXT("tex:R34_STACK"))) Backlit.Add(Pair.Value);
    Wipers.Build(Chassis,Road,Materials);
    BuildMirrors(Art,Road);
    TArray<UProceduralMeshComponent*> Glass;
    for (const auto& Surface : MirrorSurfaces) Glass.Add(Surface);
    Damage->Fit({Coachwork,Fittings},Glass,Road);
    Damage->Cover(Coachwork,Rigid[0]);
    Damage->Cover(Fittings,Rigid[1]);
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
        const FString Knuckle = FString(I<2 ? TEXT("FrontKnuckle") : TEXT("RearKnuckle"))
            + (Hub.AdditionalOffset.Y<0 ? TEXT("Left") : TEXT(""));
        Art.Mount(FName(*Knuckle),Upright);
    }
    const FVector Hubs[4] = {Drive->WheelSetups[0].AdditionalOffset,Drive->WheelSetups[1].AdditionalOffset,
        Drive->WheelSetups[2].AdditionalOffset,Drive->WheelSetups[3].AdditionalOffset};
    Suspension.Build(Art,Chassis,Hubs);
}

void ASkyline::BuildOpponent(FVector Road)
{
    // A helmet and shoulders behind the wheel.
    auto Shape = [&](FVector At,FVector Size,FLinearColor Ink)
    {
        auto* Part = NewObject<UStaticMeshComponent>(this);
        Part->SetupAttachment(GetRootComponent());
        Part->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
        Part->SetRelativeLocation(Road+At);
        Part->SetRelativeScale3D(Size/100);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->RegisterComponent();
        if (auto* Finish = Part->CreateDynamicMaterialInstance(0,LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))) Finish->SetVectorParameterValue(TEXT("Color"),Ink);
    };
    Shape({-42,34,111},{27,24,27},FLinearColor(.75f,.76f,.78f));
    Shape({-31,34,112},{12,20,9},FLinearColor(.01f,.01f,.012f));
    Shape({-44,34,82},{28,46,48},FLinearColor(.03f,.032f,.04f));
}

int32 ASkyline::SelectedGear() const
{
    return bClutchHeld ? ClutchGear : Drive->GetTargetGear();
}

void ASkyline::AnimateControls(float Dt)
{
    // The wheel follows the front road wheels through the steering rack (about 2.6
    // turns lock to lock), so it winds at the rate the tyres actually move.
    float Road = 0;
    if (Drive->Wheels.Num()==4)
    {
        // The road wheels also turn a little on their bushes, which the column does not feel.
        const auto* Movement = CastChecked<UR34Movement>(Drive);
        Road = (Drive->Wheels[0]->GetSteerAngle()+Drive->Wheels[1]->GetSteerAngle()-Movement->Corner(0).Give-Movement->Corner(1).Give)*.5f;
    }
    SteeringWheelAngle = FMath::FInterpTo(SteeringWheelAngle,Road*14.5f,Dt,20.f);
    // Spin about the raked column, not the car's forward axis.
    Steering->SetRelativeRotation(FRotator(-20,0,0).Quaternion()*FRotator(0,0,SteeringWheelAngle).Quaternion());

    // H pattern: 1-3-5 forward, 2-4-6 and reverse back. The lever has to return to
    // the neutral gate before it can cross to another plane.
    const int32 Gear = SelectedGear();
    const float Gate = Gear>0 ? float((Gear-1)/2-1) : Gear<0 ? 2.f : 0.f;
    const float Fore = Gear>0 ? (Gear%2 ? 1.f : -1.f) : Gear<0 ? -1.f : 0.f;
    const bool Crossing = !FMath::IsNearlyEqual(LeverGate,Gate,.01f);
    if (Crossing && !FMath::IsNearlyZero(LeverFore,.01f))
        LeverFore = FMath::FInterpConstantTo(LeverFore,0,Dt,11.f);
    else if (Crossing)
        LeverGate = FMath::FInterpConstantTo(LeverGate,Gate,Dt,14.f);
    else
        LeverFore = FMath::FInterpConstantTo(LeverFore,Fore,Dt,11.f);
    GearLever->SetRelativeRotation(FRotator(-LeverFore*12,0,LeverGate*9));

    const bool Shifting = Crossing || !FMath::IsNearlyEqual(LeverFore,Fore,.05f) ||
        Drive->GetCurrentGear()!=Drive->GetTargetGear();
    const float Clutch = GetController() && (bClutchHeld || Shifting) ? 1.f : 0.f;
    ClutchTravel = FMath::FInterpConstantTo(ClutchTravel,Clutch,Dt,Clutch>ClutchTravel ? 10.f : 4.5f);
    const float Travel[] = {ClutchTravel,Drive->GetBrakeInput(),Drive->GetThrottleInput()};
    const float Throw[] = {24.f,13.f,19.f};
    for (int32 I=0; I<Pedals.Num() && I<3; ++I)
        Pedals[I]->SetRelativeRotation(FRotator(Travel[I]*Throw[I],0,0));
}

void ASkyline::UpdateInstruments()
{
    if (!Steering) return;
    UpdateMirrors();
    AnimateControls(GetWorld()->GetDeltaSeconds());
    const float Rpm = Systems.Running ? Drive->GetEngineRotationSpeed() : 0.f;
    const float Speed = FMath::Abs(Drive->GetForwardSpeed())*.036f;
    // The factory scale squeezes the first 3,000 rpm together.
    const float Revs = FMath::Clamp(Rpm/1000.f,0.f,10.f);
    Tach->SetRelativeRotation(FRotator(0,0,Revs<3 ? -127+14.7f*Revs : -83+29.9f*(Revs-3)));
    Speedometer->SetRelativeRotation(FRotator(0,0,-125+250*FMath::Clamp(Speed/180.f,0.f,1.f)));
    FuelNeedle->SetRelativeRotation(FRotator(0,0,-135+100*FMath::Clamp(Systems.Fuel/65.f,0.f,1.f)));
    CoolantNeedle->SetRelativeRotation(FRotator(0,0,145-110*FMath::Clamp((Systems.Coolant-40)/90.f,0.f,1.f)));
    OilNeedle->SetRelativeRotation(FRotator(0,0,-128-104*FMath::Clamp(Systems.OilPressure(Rpm)/8.f,0.f,1.f)));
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
    const FLinearColor Ink(.83f,.86f,.91f), Green(.09f,.64f,.25f);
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
    // Sensor pictograms on a 40 x 36 grid, as the factory display draws them.
    auto Stroke = [&](FVector2D Origin,std::initializer_list<FVector2D> Points)
    {
        const FVector2D* Last=nullptr;
        for (const FVector2D& P : Points)
        {
            if (Last)
            {
                FCanvasLineItem Item(Origin+*Last,Origin+P);
                Item.SetColor(Ink); Item.LineThickness=2.4f;
                Canvas->DrawItem(Item);
            }
            Last=&P;
        }
    };
    auto Pictogram = [&](int32 Row,FVector2D At)
    {
        auto Bulb = [&](float X,float Top)
        {
            Stroke(At,{{X-2,24},{X-2,Top},{X+2,Top},{X+2,24}}); Rect(At.X+X-4,At.Y+23,8,8,Ink);
        };
        auto Waves = [&](float X0,float X1)
        {
            for (float X=X0;X<X1;X+=8) Stroke(At,{{X,33},{X+4,30},{X+8,33}});
        };
        auto Snail = [&]
        {
            Stroke(At,{{20,8},{34,8},{34,14},{27,14},{29,20},{25,28},{16,31},{8,27},{5,19},{9,11},{20,8}});
            Stroke(At,{{17,15},{21,19},{17,23},{13,19},{17,15}});
        };
        switch (Row)
        {
        case 0: Snail(); break;
        case 1: // Throttle body with its plate.
            Stroke(At,{{6,5},{10,12},{10,24},{6,31}}); Stroke(At,{{34,5},{30,12},{30,24},{34,31}});
            Stroke(At,{{13,28},{27,8}}); break;
        case 2: // Injector and its spray.
            Stroke(At,{{34,3},{38,8},{24,21},{19,16},{34,3}}); Stroke(At,{{21,19},{15,24}});
            Stroke(At,{{12,22},{3,24}}); Stroke(At,{{13,26},{6,32}}); Stroke(At,{{17,28},{16,35}}); break;
        case 3: // Oil can under a thermometer.
            Stroke(At,{{4,20},{12,20},{12,33},{30,33},{38,18},{28,23},{26,20}}); Bulb(20,3); break;
        case 4: Bulb(20,3); Stroke(At,{{22,8},{29,8}}); Stroke(At,{{22,14},{29,14}}); Waves(4,14); Waves(26,36); break;
        case 5: // Hot exhaust pipe.
            Stroke(At,{{3,20},{12,20},{14,16},{30,16},{30,31},{14,31},{12,27},{3,27}});
            for (float X : {34.f,38.f}) Stroke(At,{{X,18},{X-2,22},{X,26},{X-2,30}});
            Stroke(At,{{22,12},{22,3}}); break;
        default: Snail(); Stroke(At,{{2,3},{10,3}}); Stroke(At,{{6,3},{6,9}}); break;
        }
    };
    const FLinearColor Back(.006f,.008f,.020f), Frame(.42f,.46f,.56f);
    Rect(0,0,Width,Height,Back);
    struct FRow { const TCHAR* Name; FString Value; float Fraction; };
    const bool Live = Systems.Running;
    const FRow Rows[] = {
        {TEXT("BOOST"),FString::Printf(TEXT("%.0fmmHg"),Systems.Boost),FMath::Max(0.f,Systems.Boost)/760},
        {TEXT("THROTTLE"),FString::Printf(TEXT("%.0f %%"),Drive->GetThrottleInput()*100),Drive->GetThrottleInput()},
        {TEXT("INJECTOR"),FString::Printf(TEXT("%.1f %%"),Systems.Injector),Systems.Injector/100},
        {TEXT("OIL-TEMP"),FString::Printf(TEXT("%.0f \u00B0C"),Systems.Oil),(Systems.Oil-50)/100},
        {TEXT("W-TEMP"),FString::Printf(TEXT("%.0f \u00B0C"),Systems.Coolant),(Systems.Coolant-50)/80},
        {TEXT("EXH-TEMP"),Live && Systems.Exhaust>=400 ? FString::Printf(TEXT("%.0f \u00B0C"),Systems.Exhaust)
            : FString(TEXT("--- \u00B0C")),(Systems.Exhaust-400)/600},
        {TEXT("INT-TEMP"),FString::Printf(TEXT("%.0f \u00B0C"),Systems.Intake),Systems.Intake/90}
    };
    for (int32 I=0;I<UE_ARRAY_COUNT(Rows);++I)
    {
        const float Y=12+I*54;
        Rect(12,Y,696,52,Frame);
        Rect(14,Y+2,692,48,Back);
        for (const float X : {190.f,266.f,548.f}) Rect(X,Y,2,52,Frame);
        Text(24,Y+11,Rows[I].Name,2.1f);
        Pictogram(I,FVector2D(208,Y+8));
        Rect(272,Y+10,270*FMath::Clamp(Rows[I].Fraction,0.f,1.f),32,Green);
        float TextWidth=0, TextHeight=0;
        Canvas->StrLen(Font,Rows[I].Value,TextWidth,TextHeight);
        Text(696-TextWidth*2.1f,Y+11,Rows[I].Value,2.1f);
    }
}
