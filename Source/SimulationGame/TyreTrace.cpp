#include "TyreTrace.h"
#include "SimGameMode.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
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
    Cloud = Make(TEXT("/Engine/BasicShapes/Plane.Plane"),TEXT("/Game/Vehicles/M_Smoke.M_Smoke"),2);
    Marks = Make(TEXT("/Engine/BasicShapes/Cube.Cube"),TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"),0);
    if (auto* Finish = Marks->CreateDynamicMaterialInstance(0)) Finish->SetVectorParameterValue(TEXT("Color"),FLinearColor(.010f,.010f,.012f));
}

void UTyreTrace::EndPlay(const EEndPlayReason::Type Reason)
{
    if (Scene) Scene->Destroy();
    Super::EndPlay(Reason);
}

int32 UTyreTrace::RubberCount() const { return Marks ? Marks->GetInstanceCount() : 0; }

void UTyreTrace::Smoke(FVector At,FVector Speed,float Size,float Life,float Thick,float Tone)
{
    ++Made;
    if (Puffs.Num()>=320) Puffs.RemoveAt(0,1,EAllowShrinking::No);
    Puffs.Add({At,Speed,Size,0,Life,Thick,FMath::Clamp(Tone+FMath::FRandRange(-.03f,.03f),0.f,1.f),FMath::FRandRange(0.f,UE_TWO_PI)});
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
        P.Speed.Z += 45*Dt;
        P.At += P.Speed*Dt;
        P.At.Z = FMath::Max(P.At.Z,3.);
    }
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
        Cloud->SetCustomDataValue(K,1,P.Tone,K==Order.Num()-1);
    }
}
