#include "Rainfall.h"
#include "Airliner.h"
#include "HelsinkiTraffic.h"
#include "SimGameMode.h"
#include "Skyline.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "RenderingThread.h"
#include "TextureResource.h"

namespace
{
    constexpr float Nothing = -100000;
    const FVector DropSpan(2600,2600,1500), SplashSpan(2000,2000,1500);
    FLinearColor Plain(const FVector& V,float W=0) { return FLinearColor(V.X,V.Y,V.Z,W); }
    FVector Within(const FVector& P,const FVector& Span)
    {
        auto One = [](double V,double S) { return V-S*FMath::FloorToDouble(V/S); };
        return {One(P.X,Span.X),One(P.Y,Span.Y),One(P.Z,Span.Z)};
    }
}

void FRainfall::Prepare(ASimGameMode& Game)
{
    Height.Init(Nothing,Side*Side);
    At.Init(FIntPoint(MAX_int32,0),Side*Side);
    Roofs = LoadObject<UTextureRenderTarget2D>(nullptr,TEXT("/Game/Environment/T_Roofs.T_Roofs"));
    auto* Plane = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane"));
    auto* Root = Game.GetWorld()->SpawnActor<AActor>();
    auto* Base_ = NewObject<USceneComponent>(Root);
    Root->SetRootComponent(Base_);
    Base_->RegisterComponent();
    auto Make = [&](const TCHAR* Finish,int32 Count,int32 Seed,TObjectPtr<UMaterialInstanceDynamic>& Look) -> UInstancedStaticMeshComponent*
    {
        auto* Material = LoadObject<UMaterialInterface>(nullptr,Finish);
        if (!Material || !Plane) return nullptr;
        auto* Group = NewObject<UInstancedStaticMeshComponent>(Root);
        Group->SetupAttachment(Base_);
        Group->SetMobility(EComponentMobility::Movable);
        Group->SetStaticMesh(Plane);
        Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Group->SetCastShadow(false);
        Group->bAffectDistanceFieldLighting = false;
        Group->bAffectDynamicIndirectLighting = false;
        Group->SetNumCustomDataFloats(4);
        Look = Group->CreateDynamicMaterialInstance(0,Material);
        // The cards are placed by their material. Here they stay on the camera, or they would be culled one by one.
        FRandomStream Dice(Seed);
        TArray<FTransform> Places;
        for (int32 I=0; I<Count; ++I) Places.Emplace(FVector::ZeroVector);
        Group->AddInstances(Places,false);
        for (int32 I=0; I<Count; ++I)
        {
            // The last one spreads evenly, so that light rain has fewer drops.
            const float Data[] = {Dice.FRand(),Dice.FRand(),Dice.FRand(),(I+.5f)/Count};
            Group->SetCustomData(I,Data,false);
        }
        Group->SetBoundsScale(20);
        Group->SetVisibility(false);
        Group->RegisterComponent();
        return Group;
    };
    Drops = Make(TEXT("/Game/Environment/M_Rain.M_Rain"),9000,41,DropLook);
    Splashes = Make(TEXT("/Game/Environment/M_Splash.M_Splash"),2600,43,SplashLook);
    Failed = !Drops || !Splashes || !Roofs;
}

void FRainfall::MapRoofs(ASimGameMode& Game,FVector Eye)
{
    const FIntPoint Wanted(FMath::FloorToInt32(Eye.X/Cell)-Side/2,FMath::FloorToInt32(Eye.Y/Cell)-Side/2);
    const bool Far = FMath::Abs(Eye.Z-Base)>6000;
    if (Far)
    {
        Base = FMath::GridSnap(Eye.Z,1000.);
        for (FIntPoint& P : At) P.X = MAX_int32;
    }
    // The map follows in steps, so its squares stay put in between.
    if (Corner.X==MAX_int32 || FMath::Abs(Wanted.X-Corner.X)>6 || FMath::Abs(Wanted.Y-Corner.Y)>6) { Corner = Wanted; Changed = true; }
    FCollisionQueryParams Query(SCENE_QUERY_STAT(Roofs),false);
    for (TActorIterator<ASkyline> It(Game.GetWorld()); It; ++It) Query.AddIgnoredActor(*It);
    for (TActorIterator<AAirliner> It(Game.GetWorld()); It; ++It) Query.AddIgnoredActor(*It);
    if (Game.Traffic) Query.AddIgnoredActor(Game.Traffic);
    int32 Budget = 900;
    // From the middle outwards.
    static const TArray<FIntPoint> Order = []
    {
        TArray<FIntPoint> Made;
        for (int32 J=0; J<Side; ++J) for (int32 I=0; I<Side; ++I) Made.Emplace(I,J);
        Made.Sort([](FIntPoint A,FIntPoint B) { return (A-FIntPoint(Side/2,Side/2)).SizeSquared()<(B-FIntPoint(Side/2,Side/2)).SizeSquared(); });
        return Made;
    }();
    auto Wrap = [](int32 V) { return ((V%Side)+Side)%Side; };
    for (const FIntPoint& O : Order)
    {
        const FIntPoint Square = Corner+O;
        const int32 Slot = Wrap(Square.Y)*Side+Wrap(Square.X);
        if (At[Slot]==Square) continue;
        if (--Budget<0) break;
        const FVector2D Mid((Square.X+.5)*Cell,(Square.Y+.5)*Cell);
        FHitResult Hit;
        const bool Struck = Game.GetWorld()->LineTraceSingleByChannel(Hit,FVector(Mid,Base+9000),FVector(Mid,Base-9000),ECC_Visibility,Query);
        Height[Slot] = Struck ? float(Hit.ImpactPoint.Z-Base) : Nothing;
        At[Slot] = Square;
        Changed = true;
    }
    if (!Changed) return;
    Changed = false;
    TArray<float> Shown_;
    Shown_.SetNumUninitialized(Side*Side);
    for (int32 J=0; J<Side; ++J) for (int32 I=0; I<Side; ++I)
    {
        const FIntPoint Square = Corner+FIntPoint(I,J);
        const int32 Slot = Wrap(Square.Y)*Side+Wrap(Square.X);
        Shown_[J*Side+I] = At[Slot]==Square ? Height[Slot] : Nothing;
    }
    if (auto* Target = Roofs->GameThread_GetRenderTargetResource())
    {
        ENQUEUE_RENDER_COMMAND(RoofMap)([Target,Data=MoveTemp(Shown_)](FRHICommandListImmediate& List)
        {
            if (FRHITexture* Texture = Target->GetRenderTargetTexture())
                List.UpdateTexture2D(Texture,0,FUpdateTextureRegion2D(0,0,0,0,Side,Side),Side*sizeof(float),reinterpret_cast<const uint8*>(Data.GetData()));
        });
    }
}

bool FRainfall::Covered(FVector Where) const
{
    if (At.IsEmpty()) return false;
    const FIntPoint Square(FMath::FloorToInt32(Where.X/Cell),FMath::FloorToInt32(Where.Y/Cell));
    const int32 Slot = (((Square.Y%Side)+Side)%Side)*Side+(((Square.X%Side)+Side)%Side);
    return At[Slot]==Square && Height[Slot]+Base>Where.Z+40;
}

void FRainfall::Shelter(ASimGameMode& Game)
{
    auto* State = Game.GetWorld()->GetParameterCollectionInstance(Game.WorldState);
    if (!State) return;
    State->SetVectorParameterValue(TEXT("Grid"),FLinearColor(Corner.X*Cell,Corner.Y*Cell,Side*Cell,Base));
    // Nothing falls through the cabin the player is near: a box around the car, or the flight deck.
    const APawn* Pawn = Game.GetWorld()->GetFirstPlayerController() ? Game.GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr;
    FVector Mid(0,0,-1e6), Half(1,1,1);
    FTransform Body = FTransform::Identity;
    if (const auto* Car = Cast<ASkyline>(Pawn)) { Body = Car->GetActorTransform(); Mid = {-32,0,43}; Half = {112,74,40}; }
    else if (const auto* Jet = Cast<AAirliner>(Pawn)) { Body = Jet->GetActorTransform(); Mid = {-150,0,60}; Half = {1700,190,210}; }
    State->SetVectorParameterValue(TEXT("BoxAt"),Plain(Body.TransformPosition(Mid)));
    State->SetVectorParameterValue(TEXT("BoxX"),Plain(Body.GetUnitAxis(EAxis::X),Half.X));
    State->SetVectorParameterValue(TEXT("BoxY"),Plain(Body.GetUnitAxis(EAxis::Y),Half.Y));
    State->SetVectorParameterValue(TEXT("BoxZ"),Plain(Body.GetUnitAxis(EAxis::Z),Half.Z));
}

void FRainfall::Update(ASimGameMode& Game,float Dt)
{
    if (Failed || !FApp::CanEverRender() || !Game.WorldState) return;
    const auto* PC = Game.GetWorld()->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager) return;
    if (Height.IsEmpty()) Prepare(Game);
    if (Failed) return;
    const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
    const float Rain = Game.Weather.Rain;
    // High above everything there is nothing to shelter under.
    if (Eye.Z<30000) MapRoofs(Game,Eye);
    Shelter(Game);
    const bool Wet = Rain>.01f && Eye.Z<160000;
    Drops->SetVisibility(Wet);
    const bool Snow = Game.Weather.Frozen();
    Splashes->SetVisibility(Wet && !Snow && Eye.Z<4000);
    Shown = Wet ? FMath::RoundToInt32(Rain*Drops->GetInstanceCount()) : 0;
    const FVector Moved = Eye-LastEye;
    LastEye = Eye;
    if (Moved.Size()<4000 && Dt>1e-4f) Pace = FMath::VInterpTo(Pace,Moved/Dt,Dt,14.f);
    else if (Moved.Size()>=4000) Pace = FVector::ZeroVector;
    if (!Wet) return;
    const FVector Fall = FVector(0,0,Snow ? -115 : -860)+Game.Weather.Wind(FMath::Max(2.,Eye.Z/100))*(Snow ? FVector(45,45,0) : FVector(75,75,0));
    DropLook->SetScalarParameterValue(TEXT("Much"),Rain);
    DropLook->SetScalarParameterValue(TEXT("Open"),Snow ? .008f : .021f);
    DropLook->SetScalarParameterValue(TEXT("Flake"),Snow ? 1.f : 0.f);
    Shift = Within(Shift+Fall*Dt,DropSpan);
    const float Fov = FMath::DegreesToRadians(PC->PlayerCameraManager->GetFOVAngle());
    int32 Wide = 1920, Tall = 1080;
    PC->GetViewportSize(Wide,Tall);
    DropLook->SetVectorParameterValue(TEXT("Span"),Plain(DropSpan));
    DropLook->SetVectorParameterValue(TEXT("Eye"),Plain(Eye));
    DropLook->SetVectorParameterValue(TEXT("Wrap"),Plain(Within(Eye,DropSpan)));
    DropLook->SetVectorParameterValue(TEXT("Shift"),Plain(Shift));
    // Fast flight stretches the drops into lines ahead, but not without end.
    DropLook->SetVectorParameterValue(TEXT("Fall"),Plain((Fall-Pace).GetClampedToMaxSize(6500)));
    DropLook->SetScalarParameterValue(TEXT("Pixel"),2*FMath::Tan(Fov/2)/FMath::Max(1,Wide));
    SplashLook->SetVectorParameterValue(TEXT("Span"),Plain(SplashSpan));
    SplashLook->SetVectorParameterValue(TEXT("Eye"),Plain(Eye));
    SplashLook->SetVectorParameterValue(TEXT("Wrap"),Plain(Within(Eye,SplashSpan)));
    const FVector Middle = Eye;
    Drops->SetWorldLocation(Middle);
    Splashes->SetWorldLocation(Middle);
}
