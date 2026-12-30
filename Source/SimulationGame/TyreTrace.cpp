#include "TyreTrace.h"
#include "SimGameMode.h"
#include "Skyline.h"
#include "EngineUtils.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"

UTyreTrace::UTyreTrace()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UTyreTrace::Prepare()
{
    if (Scene || !FApp::CanEverRender()) return;
    Scene = GetWorld()->SpawnActor<AActor>();
    if (!Scene) return;
    auto* Root = NewObject<USceneComponent>(Scene);
    Scene->SetRootComponent(Root);
    Root->RegisterComponent();
    auto Make = [&](const TCHAR* Shape,const TCHAR* Finish,int32 Extra)
    {
        auto* Group = NewObject<UInstancedStaticMeshComponent>(Scene);
        Group->SetupAttachment(Root);
        Group->SetMobility(EComponentMobility::Movable);
        Group->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,Shape));
        Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Group->SetCastShadow(false);
        Group->SetNumCustomDataFloats(Extra);
        Group->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,Finish));
        Group->RegisterComponent();
        return Group;
    };
    Cloud = Make(TEXT("/Engine/BasicShapes/Plane.Plane"),TEXT("/Game/Vehicles/M_Smoke.M_Smoke"),4);
    Haze = Cloud->CreateDynamicMaterialInstance(0);
    Soil = Make(TEXT("/Engine/BasicShapes/Plane.Plane"),TEXT("/Game/Environment/M_Mud.M_Mud"),1);
    Marks = Make(TEXT("/Engine/BasicShapes/Cube.Cube"),TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"),0);
    if (auto* Finish = Marks->CreateDynamicMaterialInstance(0)) Finish->SetVectorParameterValue(TEXT("Color"),FLinearColor(.010f,.010f,.012f));
}

void UTyreTrace::EndPlay(const EEndPlayReason::Type Reason)
{
    if (Scene) Scene->Destroy();
    Super::EndPlay(Reason);
}

int32 UTyreTrace::RubberCount() const { return Marks ? Marks->GetInstanceCount() : 0; }

void UTyreTrace::Smoke(FVector At,FVector Speed,float Size,float Life,float Thick,float Tone,float Lift)
{
    if (Tone<1.5f) ++Made;
    if (Puffs.Num()>=640) Puffs.RemoveAt(0,1,EAllowShrinking::No);
    // Smoke rolls along the ground it meets instead of sinking through it.
    double Floor = -1e9;
    if (FHitResult Hit; FApp::CanEverRender() && GetWorld()->LineTraceSingleByObjectType(Hit,At+FVector(0,0,30),At-FVector(0,0,900),
        FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams(SCENE_QUERY_STAT(Puff),false,GetOwner()))) Floor = Hit.ImpactPoint.Z;
    Puffs.Add({At,Speed,Size,0,Life,Thick,Tone>1.5f ? Tone+FMath::FRandRange(0.f,.4f) : FMath::Clamp(Tone+FMath::FRandRange(-.03f,.03f),0.f,1.f),
        FMath::FRandRange(0.f,UE_TWO_PI),Lift,FMath::FRand(),Floor});
}

void UTyreTrace::Burn(FVector At,FVector Going,float Scale,float Fierce,float& Due,float Dt)
{
    GlowAt = At;
    GlowWanted = FMath::Max(GlowWanted,Fierce*Scale);
    Due -= Dt;
    for (int32 I=0; I<4 && Due<=0; ++I)
    {
        Due += .034f;
        const FVector Spot = At-Going*(FMath::FRand()*Dt)+FMath::VRand()*22*Scale;
        const FVector Rise = Going*FMath::FRandRange(.55f,.8f)+FVector(0,0,120*Scale)+FMath::VRand()*60*Scale;
        Smoke(Spot,Rise,150*Scale*FMath::FRandRange(.5f,1.4f),FMath::FRandRange(.3f,.75f),.55f+.45f*Fierce,3.f,190);
        // Soot that hangs in the air long after the flame has passed.
        if (FMath::FRand()<.34f) Smoke(Spot+FVector(0,0,45*Scale),Rise*.8,430*Scale*FMath::FRandRange(.7f,1.3f),FMath::FRandRange(2.6f,4.6f),.45f+.4f*Fierce,.93f,120);
    }
    Due = FMath::Max(Due,-.05f);
}

void UTyreTrace::Fling(FVector At,FVector Going,float Speed,float Water,float Dust,float Scale,float& Due,float Dt)
{
    // Little below 25 km/h, a dense mist behind the wheels at motorway speed.
    const float Pace = Speed/100;
    const float Mist = Water*FMath::Pow(FMath::Clamp((Pace-5)/24,0.f,1.f),1.2f), Dirt = Dust*FMath::Clamp((Pace-3)/16,0.f,1.f);
    const float Most = FMath::Max(Mist,Dirt);
    if (Most<.03f) { Due = 0; return; }
    Due -= Dt;
    for (int32 I=0; I<4 && Due<=0; ++I)
    {
        Due += FMath::Lerp(.085f,.032f,Most);
        const bool Wet = Mist>=Dirt;
        const FVector Spot = At-Going*(FMath::FRand()*Dt)-Going.GetSafeNormal()*28*Scale+FMath::VRand()*12*Scale+FVector(0,0,(Wet ? 24 : 16)*Scale);
        const FVector Throw = Going*(Wet ? FMath::FRandRange(.45f,.62f) : FMath::FRandRange(.15f,.3f))+FMath::VRand()*(60+Pace*4)+FVector(0,0,(Wet ? 90 : 55)+Pace*3);
        const float Size = Scale*(Wet ? FMath::Lerp(150.f,430.f,Mist) : FMath::Lerp(160.f,420.f,Dirt))*FMath::FRandRange(.7f,1.25f);
        const int32 Before = Made;
        Smoke(Spot,Throw,Size,Wet ? FMath::FRandRange(.8f,1.4f)+1.1f*Mist : FMath::FRandRange(1.6f,3.2f),
            Wet ? .28f+.62f*Mist : .14f+.42f*Dirt,Wet ? .06f : 2.f,Wet ? -70.f : 18.f);
        Made = Before;     // spray is not smoke
    }
    Due = FMath::Max(Due,-.05f);
}

void UTyreTrace::Rubber(FVector From,FVector To,float Width)
{
    Prepare();
    if (!Marks) return;
    const FVector Way = To-From;
    const FTransform Place(FRotator(0,Way.Rotation().Yaw,0),(From+To)/2,FVector((Way.Size2D()+3)/100,Width/100,.004));
    constexpr int32 Limit = 1500;
    if (Marks->GetInstanceCount()<Limit) Marks->AddInstance(Place,true);
    else
    {
        Marks->UpdateInstanceTransform(NextRubber,Place,true,true,true);
        NextRubber = (NextRubber+1)%Limit;
    }
}

void UTyreTrace::Furrow(FVector From,FVector To,float Width,float Dug,EGround Into)
{
    ++Furrows;
    if (auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>(); Game && Into!=RoadSnow && Into!=Foot) Game->Trod.Track(FVector2D(From),FVector2D(To),Width,1,.6f+.4f*Dug);
    Prepare();
    if (!Soil) return;
    const FVector Way = To-From;
    const FTransform Place(FRotator(0,Way.Rotation().Yaw,0),(From+To)/2,FVector((Way.Size2D()+(Into==Foot ? 0 : 6))/100,Width*1.7/100,1));
    constexpr int32 Limit = 4000;
    int32 Index = NextFurrow;
    if (Soil->GetInstanceCount()<Limit) Index = Soil->AddInstance(Place,true);
    else
    {
        Soil->UpdateInstanceTransform(Index,Place,true,true,true);
        NextFurrow = (NextFurrow+1)%Limit;
    }
    Soil->SetCustomDataValue(Index,0,Into+FMath::Clamp(Dug,0.f,.99f),true);
}

namespace
{
    // The lower body and the cabin of the R34, from the road up. M_Smoke holds the same two boxes.
    const FVector Hull(-8,0,54), HullHalf(226,85,38), Cabin(-32,0,100), CabinHalf(108,66,34);
    double Box(const FVector& P,const FVector& Centre,const FVector& Half)
    {
        const FVector Q = (P-Centre).GetAbs()-Half;
        return FVector(FMath::Max(Q.X,0.),FMath::Max(Q.Y,0.),FMath::Max(Q.Z,0.)).Size()+FMath::Min(FMath::Max3(Q.X,Q.Y,Q.Z),0.);
    }
    constexpr double RoadBelow = 54;      // from the car's origin down to the road
}

double UTyreTrace::Outside(const FVector& P) { return FMath::Min(Box(P,Hull,HullHalf),Box(P,Cabin,CabinHalf)); }

void UTyreTrace::GoRound(float Dt,const FVector& Eye)
{
    // The car whose smoke this is, and the one that is being driven through it.
    const ASkyline* Near[2] = {Cast<ASkyline>(GetOwner()),nullptr};
    const auto* PC = GetWorld()->GetFirstPlayerController();
    const auto* Mine = PC ? Cast<ASkyline>(PC->GetPawn()) : nullptr;
    if (Mine && Mine!=Near[0]) Near[Near[0] ? 1 : 0] = Mine;
    for (int32 C=0; C<2; ++C)
    {
        if (Haze)
        {
            const FString N = FString::FromInt(C);
            const FTransform Body = Near[C] ? Near[C]->GetActorTransform() : FTransform::Identity;
            const FVector At = Body.TransformPosition(FVector(0,0,-RoadBelow))-Eye, X = Body.GetUnitAxis(EAxis::X), Y = Body.GetUnitAxis(EAxis::Y);
            Haze->SetVectorParameterValue(*(TEXT("CarAt")+N),FLinearColor(At.X,At.Y,At.Z,Near[C] ? 1 : 0));
            Haze->SetVectorParameterValue(*(TEXT("CarX")+N),FLinearColor(X.X,X.Y,X.Z,0));
            Haze->SetVectorParameterValue(*(TEXT("CarY")+N),FLinearColor(Y.X,Y.Y,Y.Z,0));
        }
        if (!Near[C]) continue;
        const FTransform Body = Near[C]->GetActorTransform();
        for (FPuff& P : Puffs)
        {
            if (P.Tone>=3 || FVector::DistSquared(P.At,Body.GetLocation())>FMath::Square(600.)) continue;
            FVector L = Body.InverseTransformPosition(P.At)+FVector(0,0,RoadBelow);
            const double Room = P.Size*(.16+.84*FMath::Pow(P.Age/P.Life,.55f))*.5*.5;
            const bool Under = L.X>Cabin.X-CabinHalf.X && L.X<Cabin.X+CabinHalf.X && FMath::Abs(L.Y)<CabinHalf.Y;
            // The shortest way out: to a side, over the top, or behind.
            const double Side = HullHalf.Y+Room-FMath::Abs(L.Y), Back = L.X-(Hull.X-HullHalf.X)+Room, Fore = Hull.X+HullHalf.X+Room-L.X,
                Top = (Under ? Cabin.Z+CabinHalf.Z : Hull.Z+HullHalf.Z)+Room-L.Z;
            if (FMath::Min(FMath::Min(Side,Back),FMath::Min(Fore,Top))<=0) continue;
            const double Least = FMath::Min3(Side,Back,Top), Step = FMath::Min(Least,(90+5*Least)*Dt);
            if (Least==Side) L.Y += L.Y<0 ? -Step : Step;
            else if (Least==Back) L.X -= Step;
            else L.Z += Step;
            P.At = Body.TransformPosition(L-FVector(0,0,RoadBelow));
        }
    }
}

void UTyreTrace::Roll(FLandingGear& Gear,const FTransform& Body,double Speed,bool Touching,double Ground,float Dt)
{
    // Left main, right main, nose; contact point below the design height of the aircraft.
    static const FVector Bogies[] = {{-240,-287,-265},{-240,287,-265},{1340,0,-265}};
    if (!Gear.Known)
    {
        Gear.Known = true;
        for (double& Spin : Gear.Spin) Spin = Touching ? Speed : 0;
    }
    const FVector Way = Body.GetUnitAxis(EAxis::X).GetSafeNormal2D(), Across(-Way.Y,Way.X,0);
    for (int32 I=0; I<3; ++I)
    {
        FVector At = Body.TransformPosition(Bogies[I]);
        const bool Down = Touching && At.Z-Ground<22;
        if (!Down)
        {
            Gear.Down[I] = false;
            Gear.Slip[I] = 0;
            Gear.Spin[I] = FMath::Max(0.,Gear.Spin[I]-2*Dt);
            continue;
        }
        At.Z = Ground+2.2;
        const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
        // Off the tarmac the wheels sink in: furrows and flying earth, no rubber, smoke or squeal.
        if (Game && !Game->Map.Firm(FVector2D(At)))
        {
            if (!Gear.Down[I]) { ++Gear.Touches; Gear.Hard = I==2 ? .45f : .8f; }
            if (!Gear.Down[I] || !Gear.Soft[I]) Gear.Furrow[I] = At;
            Gear.Slip[I] = 0;
            Gear.Spin[I] = Speed;
            const double Gone = FVector::Dist2D(Gear.Furrow[I],At);
            if (Gone>4000) Gear.Furrow[I] = At;
            else if (Gone>70)
            {
                for (int32 S : {-1,1}) Furrow(Gear.Furrow[I]+Across*S*(I==2 ? 20 : 43),At+Across*S*(I==2 ? 20 : 43),I==2 ? 26 : 46,.85f,Game->Weather.Snow>.4f ? FieldSnow : Earth);
                Gear.Furrow[I] = At;
            }
            Fling(At,Way*Speed*100,Speed*100,FMath::Max(Game->Weather.Wetness*.4f,.8f*Game->Weather.Snow),FMath::Max(0.f,1-2.5f*FMath::Max(Game->Weather.Wetness,Game->Weather.Snow)),I==2 ? 1.5f : 2.4f,Gear.SprayDue[I],Dt);
            Gear.Last[I] = At;
            Gear.Down[I] = Gear.Soft[I] = true;
            continue;
        }
        // A snowed-over runway keeps the tracks of the wheels.
        if (Game && Game->Weather.Road>.7f)
        {
            const double Gone = FVector::Dist2D(Gear.Furrow[I],At);
            if (!Gear.Down[I] || Gear.Soft[I] || Gone>4000) Gear.Furrow[I] = At;
            else if (Gone>250)
            {
                for (int32 S : {-1,1}) Furrow(Gear.Furrow[I]+Across*S*(I==2 ? 20 : 43),At+Across*S*(I==2 ? 20 : 43),I==2 ? 20 : 40,.6f,RoadSnow);
                Gear.Furrow[I] = At;
            }
        }
        Gear.Soft[I] = false;
        const float Loose = Game ? FMath::Max(Game->Weather.Wetness,.7f*Game->Weather.Road) : 0;
        if (Loose>.02f)
            Fling(At,Way*Speed*100,Speed*100,Loose,0,I==2 ? 1.7f : 2.9f,Gear.SprayDue[I],Dt);
        const double Slip = Speed-Gear.Spin[I];
        Gear.Slip[I] = float(FMath::Clamp((Slip-2)/55,0.,1.));
        if (!Gear.Down[I] && Slip>4)
        {
            ++Gear.Touches;
            Gear.Hard = I==2 ? .45f : .8f;
        }
        Gear.Spin[I] += FMath::Clamp(Slip,-40*Dt,(I==2 ? 420 : 260)*Dt);
        if (Slip>4 && Speed>18)
        {
            const double Track = I==2 ? 20 : 22, Hard = FMath::Clamp(Slip/50,0.,1.);
            // The first touch reaches back to where the tyre met the runway during this frame.
            const FVector Last = Gear.Down[I] ? Gear.Last[I] : At-Way*FMath::Min(Speed*Dt*100,150.);
            for (int32 S : {-1,1})
            {
                Rubber(Last+Across*S*Track,At+Across*S*Track,I==2 ? 14 : 24);
                const int32 Count = I==2 ? 1 : 2;
                for (int32 K=0; K<Count; ++K)
                    Smoke(FMath::Lerp(Last,At,FMath::FRand())+Across*S*Track+FVector(0,0,25),
                        Way*Speed*100*FMath::FRandRange(.05,.22)+FMath::VRand()*130+FVector(0,0,90),
                        (I==2 ? 240 : 480)*FMath::FRandRange(.7f,1.2f),FMath::FRandRange(2.2f,4.4f),float(.35+.6*Hard),.06f);
            }
        }
        Gear.Last[I] = At;
        Gear.Down[I] = true;
    }
}

void UTyreTrace::TickComponent(float Dt,ELevelTick Type,FActorComponentTickFunction* Self)
{
    Super::TickComponent(Dt,Type,Self);
    if (GlowWanted>0 || (Glow && Glow->IsVisible()))
    {
        Prepare();
        if (!Glow && Scene)
        {
            Glow = NewObject<UPointLightComponent>(Scene);
            Glow->SetupAttachment(Scene->GetRootComponent());
            Glow->SetMobility(EComponentMobility::Movable);
            Glow->SetIntensityUnits(ELightUnits::Unitless);
            Glow->SetLightColor(FLinearColor(1.f,.42f,.12f));
            Glow->SetAttenuationRadius(1400);
            Glow->SetSourceRadius(35);
            Glow->SetCastShadows(false);
            Glow->RegisterComponent();
        }
        if (Glow)
        {
            const float Now = float(GetWorld()->GetTimeSeconds());
            Glow->SetWorldLocation(GlowAt+FVector(0,0,60));
            Glow->SetIntensity(5200*GlowWanted*(.75f+.35f*FMath::PerlinNoise1D(Now*11)+.2f*FMath::PerlinNoise1D(Now*27)));
            Glow->SetVisibility(GlowWanted>0);
        }
        GlowWanted = 0;
    }
    if (Puffs.IsEmpty() && (!Cloud || !Cloud->GetInstanceCount())) return;
    Prepare();
    const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
    const FVector Wind = Game ? Game->Weather.Wind(2)*70 : FVector::ZeroVector;
    const auto* PC = GetWorld()->GetFirstPlayerController();
    const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
    for (int32 I=Puffs.Num()-1; I>=0; --I)
    {
        FPuff& P = Puffs[I];
        if ((P.Age += Dt)>P.Life) { Puffs.RemoveAt(I,1,EAllowShrinking::No); continue; }
        P.Speed = Wind+(P.Speed-Wind)*FMath::Exp(-1.9*Dt);
        P.Speed.Z += P.Lift*Dt;
        P.At += P.Speed*Dt;
        const double Radius = P.Size*(.16+.84*FMath::Pow(P.Age/P.Life,.55f))*.5;
        if (const double Least = P.Floor+Radius*.42; P.At.Z<Least)
        {
            // It spreads to the sides instead.
            P.At.Z = Least;
            P.Speed.Z = FMath::Max(P.Speed.Z,0.);
        }
    }
    GoRound(Dt,Eye);
    if (!Cloud) return;
    // Blend from the back to the front.
    TArray<int32> Order;
    for (int32 I=0; I<Puffs.Num(); ++I) Order.Add(I);
    Order.Sort([&](int32 A,int32 B) { return FVector::DistSquared(Puffs[A].At,Eye)>FVector::DistSquared(Puffs[B].At,Eye); });
    Cloud->ClearInstances();
    if (Order.IsEmpty()) return;
    TArray<FTransform> Quads;
    for (int32 I : Order)
    {
        const FPuff& P = Puffs[I];
        const float T = P.Age/P.Life;
        Quads.Emplace(FRotationMatrix::MakeFromZX(Eye-P.At,FVector::UpVector).ToQuat()*FQuat(FVector::UpVector,P.Turn+T*.7f),
            P.At,FVector(P.Size*(.16f+.84f*FMath::Pow(T,.55f))/100));
    }
    Cloud->AddInstances(Quads,false,true);
    for (int32 K=0; K<Order.Num(); ++K)
    {
        const FPuff& P = Puffs[Order[K]];
        const float T = P.Age/P.Life;
        const float Near = FMath::Clamp(float((FVector::Dist(Eye,P.At)-50)/200),0.f,1.f);
        Cloud->SetCustomDataValue(K,0,P.Thick*FMath::Min(1.f,T*14)*FMath::Pow(1-T,1.5f)*Near,false);
        Cloud->SetCustomDataValue(K,1,P.Tone,false);
        Cloud->SetCustomDataValue(K,2,T,false);
        Cloud->SetCustomDataValue(K,3,P.Seed,K==Order.Num()-1);
    }
}
