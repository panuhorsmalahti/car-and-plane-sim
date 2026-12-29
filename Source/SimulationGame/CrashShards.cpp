#include "CrashShards.h"
#include "SimGameMode.h"
#include "TyreTrace.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"

ACrashShards::ACrashShards()
{
    PrimaryActorTick.bCanEverTick = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
    for (auto& B : Bits) B = nullptr;
}

// One broken piece, about a centimetre across: a jagged outline with some thickness, bowed like the panel it came from.
UStaticMesh* ACrashShards::Break(int32 Salt,int32 Corners,float Thick,float Rough,float Bow)
{
    FRandomStream Dice(Salt);
    FMeshDescription Shape;
    FStaticMeshAttributes Kit(Shape);
    Kit.Register();
    const FPolygonGroupID Group = Shape.CreatePolygonGroup();
    Kit.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("S");
    TArray<FVector3f> Rim[2];
    const float Long = Dice.FRandRange(1.f,1.f+Rough*1.3f), Turn = Dice.FRandRange(0.f,6.28f);
    for (int32 I=0; I<Corners; ++I)
    {
        const float A = Turn+UE_TWO_PI*(I+Dice.FRandRange(-Rough,Rough)*.42f)/Corners, R = .5f*Dice.FRandRange(1-Rough,1.f);
        const FVector2f P(FMath::Cos(A)*R*Long,FMath::Sin(A)*R/Long);
        for (int32 Side=0; Side<2; ++Side)
        {
            const FVector2f Q = P*(1+Dice.FRandRange(-.12f,.12f)*Rough);
            Rim[Side].Add(FVector3f(Q.X,Q.Y,(Side ? -.5f : .5f)*Thick*Dice.FRandRange(1-.4f*Rough,1.f)+Bow*Q.X*Q.X));
        }
    }
    auto Face = [&](FVector3f A,FVector3f B,FVector3f C,FVector3f Out)
    {
        FVector3f N = FVector3f::CrossProduct(B-A,C-A).GetSafeNormal();
        // Front faces are wound the other way round here.
        if ((N|Out)>0) Swap(B,C); else N = -N;
        FVertexInstanceID Made[3];
        const FVector3f Points[3] = {A,B,C};
        const FVector3f T = (A-B).GetSafeNormal();
        for (int32 I=0; I<3; ++I)
        {
            const FVertexID V = Shape.CreateVertex();
            Kit.GetVertexPositions()[V] = Points[I];
            Made[I] = Shape.CreateVertexInstance(V);
            Kit.GetVertexInstanceNormals()[Made[I]] = N;
            Kit.GetVertexInstanceTangents()[Made[I]] = T;
            Kit.GetVertexInstanceBinormalSigns()[Made[I]] = 1;
            Kit.GetVertexInstanceUVs().Set(Made[I],0,FVector2f(Points[I].X,Points[I].Y));
        }
        Shape.CreateTriangle(Group,Made);
    };
    const FVector3f Top(0,0,.5f*Thick), Low(0,0,-.5f*Thick);
    for (int32 I=0; I<Corners; ++I)
    {
        const int32 J = (I+1)%Corners;
        Face(Top,Rim[0][I],Rim[0][J],FVector3f::UpVector);
        Face(Low,Rim[1][I],Rim[1][J],FVector3f::DownVector);
        const FVector3f Out((Rim[0][I]+Rim[0][J])*.5f);
        Face(Rim[0][I],Rim[0][J],Rim[1][I],FVector3f(Out.X,Out.Y,0));
        Face(Rim[1][I],Rim[1][J],Rim[0][J],FVector3f(Out.X,Out.Y,0));
    }
    auto* Mesh = NewObject<UStaticMesh>(this);
    Mesh->GetStaticMaterials().Emplace(nullptr,TEXT("S"),TEXT("S"));
    UStaticMesh::FBuildMeshDescriptionsParams How;
    How.bFastBuild = true;
    How.bBuildSimpleCollision = false;
    How.bMarkPackageDirty = false;
    Mesh->BuildFromMeshDescriptions({&Shape},How);
    return Mesh;
}

void ACrashShards::Scatter(const FVector& At,const FVector& Away,const FVector& Drift,int32 Count,EKind Kind,float Spread)
{
    if (!FApp::CanEverRender()) return;
    if (!Bits[0])
    {
        for (int32 K=0; K<Groups; ++K)
        {
            auto* Group = NewObject<UInstancedStaticMeshComponent>(this);
            Group->SetupAttachment(GetRootComponent());
            const bool Clear = K==Crumbs || K==Crumbs+1 || K>=Splinters;
            Group->SetStaticMesh(K==Sparks ? LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"))
                : K<Chips ? Break(11+K,5+K%2,.72f,.35f,0) : K<Splinters ? Break(31+K*7,6+K%3,.07f,.62f,.22f) : Break(71+K*5,4+K%2,.09f,.7f,.1f));
            Group->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,K==Sparks ? TEXT("/Game/Vehicles/M_Spark.M_Spark")
                : Clear ? TEXT("/Game/Vehicles/M_ShardClear.M_ShardClear") : TEXT("/Game/Vehicles/M_Shard.M_Shard")));
            Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Group->SetCastShadow(K>=Chips && K<Splinters);
            Group->SetNumCustomDataFloats(K==Sparks ? 0 : 4);
            Group->SetCullDistances(4000,K>=Chips && K<Splinters ? 14000 : 7000);
            Group->RegisterComponent();
            Bits[K] = Group;
        }
    }
    // The oldest make room.
    if (const int32 Over = Shards.Num()+Count-Most; Over>0) Shards.RemoveAt(0,FMath::Min(Over,Shards.Num()));
    for (int32 I=0; I<Count; ++I)
    {
        FShard S;
        const bool Hot = Kind==Spark;
        S.At = At+FMath::VRand()*FMath::FRandRange(0.f,Spread);
        // Small pieces fly furthest; most of them fall close by.
        const float Kick = Hot ? FMath::FRandRange(80.f,620.f) : Kind==Glass ? 30+260*FMath::Pow(FMath::FRand(),2.f) : 70+430*FMath::Pow(FMath::FRand(),2.2f);
        // Squeezed out sideways between the car and what it hit, and a little back.
        const FVector Way = Hot ? Away+FMath::VRand()*.9+FVector(0,0,.45)
            : FVector::VectorPlaneProject(FMath::VRand(),Away)*FMath::FRandRange(.4f,1.f)+Away*FMath::FRandRange(-.35f,.4f)+FVector(0,0,.3);
        S.Speed = Drift*FMath::FRandRange(Hot ? .3f : .25f,Hot ? .4f : .85f)+Way*Kick;
        S.Turn = FQuat(FMath::VRand(),FMath::FRandRange(0.f,UE_TWO_PI));
        S.Spin = FMath::VRand()*FMath::FRandRange(3.f,22.f);
        // Sizes in cm: many small ones for every large one.
        const float Few = FMath::Pow(FMath::FRand(),3.f);
        float Size = 1;
        switch (Kind)
        {
        case Spark: S.Group = Sparks; Size = 1; break;
        case Glass: S.Group = Crumbs+FMath::RandRange(0,1); Size = .45f+.75f*Few; break;
        case Plastic: S.Group = Chips+FMath::RandRange(0,2); Size = 1.4f+11*Few; break;
        case Painted: S.Group = Chips+FMath::RandRange(0,2); Size = 1.2f+15*Few; break;
        case Steel: S.Group = Chips+FMath::RandRange(0,2); Size = 1+3*Few; break;
        default: S.Group = Splinters+FMath::RandRange(0,1); Size = 1+6*Few;
        }
        const float Tone = FMath::FRandRange(.75f,1.2f);
        S.Ink = Kind==Painted ? Paint : Kind==Glass ? FLinearColor(.62f,.80f,.74f) : Kind==ClearLens ? FLinearColor(.80f,.84f,.86f)
            : Kind==RedLens ? FLinearColor(.52f,.012f,.014f) : Kind==AmberLens ? FLinearColor(.80f,.27f,.02f)
            : Kind==Steel ? FLinearColor(.30f,.30f,.31f)*Tone : FLinearColor(.017f,.018f,.020f)*Tone;
        // Which side is painted, and what metal shines through.
        S.Ink.A = Kind==Painted ? 1.f : Kind==Steel ? .5f : 0.f;
        // Larger pieces are not thicker.
        const float Flat = S.Group>=Chips ? FMath::Clamp(2.4f/Size,.25f,1.4f) : 1.f;
        S.Size = FVector3f(Size,Size*FMath::FRandRange(.75f,1.f),Size*Flat);
        S.Age = 0;
        S.Life = Hot ? FMath::FRandRange(.2f,.55f) : FMath::FRandRange(100.f,150.f);
        S.Lies = false;
        Shards.Add(S);
    }
    Stale = true;
}

int32 ACrashShards::Lying() const
{
    int32 N = 0;
    for (const FShard& S : Shards) N += S.Lies;
    return N;
}

void ACrashShards::Dust(UTyreTrace* Trace,const FVector& At,const FVector& Away,const FVector& Drift,float Speed)
{
    if (!Trace || !FApp::CanEverRender()) return;
    const float Hard = FMath::Clamp((Speed-1.5f)/16,0.f,1.f);
    if (Hard<=0) return;
    // A quick burst along the wall, and a slower cloud that hangs where it happened.
    const int32 Quick = 3+int32(11*Hard), Slow = 1+int32(6*Hard);
    for (int32 I=0; I<Quick+Slow; ++I)
    {
        const bool Fast = I<Quick;
        const FVector Aside = FVector::VectorPlaneProject(FMath::VRand(),Away).GetSafeNormal();
        const FVector Go = Fast ? Aside*FMath::FRandRange(90.f,170+330*Hard)+Away*FMath::FRandRange(30.f,160.f)+Drift*.12 : Aside*50+Away*50+Drift*.05+FVector(0,0,25);
        Trace->Smoke(At+Aside*FMath::FRandRange(0.f,45.f)+FVector(0,0,FMath::FRandRange(-20.f,25.f)),Go,
            (Fast ? FMath::FRandRange(70.f,130.f) : FMath::FRandRange(150.f,260.f))*(.6f+.6f*Hard),
            Fast ? FMath::FRandRange(.6f,1.3f) : FMath::FRandRange(1.8f,3.4f),(Fast ? .5f : .3f)*(.45f+.55f*Hard),2.f,Fast ? 0.f : 12.f);
    }
}

void ACrashShards::Tick(float Dt)
{
    Super::Tick(Dt);
    if (!Bits[0] || Shards.IsEmpty() && !Stale) return;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(Shard),false,Car.Get());
    const FCollisionObjectQueryParams Solid(ECC_TO_BITFIELD(ECC_WorldStatic)|ECC_TO_BITFIELD(ECC_WorldDynamic));
    const auto* Ground = GetWorld()->GetAuthGameMode<ASimGameMode>();
    const int32 Had = Shards.Num();
    Shards.RemoveAll([Dt](FShard& S) { return (S.Age += Dt)>S.Life; });
    Stale |= Had!=Shards.Num();
    for (FShard& S : Shards)
    {
        if (S.Lies) continue;
        Stale = true;
        S.Speed.Z -= 981*Dt;
        // Air slows light pieces.
        if (S.Group!=Sparks) S.Speed *= FMath::Exp(-Dt*(S.Group<Chips ? .25f : .7f));
        const FVector Next = S.At+S.Speed*Dt;
        FHitResult Hit;
        if (GetWorld()->LineTraceSingleByObjectType(Hit,S.At,Next,Solid,Query))
        {
            const FVector N = Hit.ImpactNormal;
            S.At = Hit.ImpactPoint+N*(.05+S.Size.Z*(S.Group<Chips ? .34 : .06));
            // The streets and the airfield are drawn a little above the flat ground that carries things.
            if (FMath::Abs(Hit.ImpactPoint.Z)<.3 && Ground && Ground->Map.Firm(FVector2D(Hit.ImpactPoint))) S.At.Z += 1.3;
            const double Down = S.Speed|N;
            const FVector Along = S.Speed-N*Down;
            // It bounces a little and slides to a stop.
            S.Speed = Along*FMath::FRandRange(.45f,.72f)-N*(Down*FMath::FRandRange(.16f,.36f));
            S.Spin = FMath::VRand()*FMath::Min(S.Spin.Size(),Along.Size()*.05);
            if (N.Z>.6 && S.Speed.SizeSquared()<FMath::Square(38.) && S.Group!=Sparks)
            {
                S.Lies = true;
                // Flat on the ground, either way up.
                const FVector Up = (N+FMath::VRand()*.10).GetSafeNormal()*(FMath::RandBool() ? 1 : -1);
                S.Turn = S.Group<Chips ? S.Turn : FRotationMatrix::MakeFromZX(Up,FMath::VRand()).ToQuat();
            }
        }
        else S.At = Next;
        if (!S.Lies) S.Turn = FQuat(S.Spin.GetSafeNormal(),S.Spin.Size()*Dt)*S.Turn;
    }
    if (!Stale) return;
    Stale = false;
    TArray<FTransform> Where[Groups];
    TArray<float> Ink[Groups];
    for (const FShard& S : Shards)
    {
        if (S.Group==Sparks) Where[Sparks].Emplace(S.Speed.Rotation(),S.At,FVector(1.5+S.Speed.Size()*.012,.35,.35)/100);
        else
        {
            Where[S.Group].Emplace(S.Turn,S.At,FVector(S.Size));
            const float Data[] = {S.Ink.R,S.Ink.G,S.Ink.B,S.Ink.A};
            Ink[S.Group].Append(Data,4);
        }
    }
    for (int32 K=0; K<Groups; ++K)
        if (Bits[K]->GetInstanceCount() || Where[K].Num())
        {
            Bits[K]->ClearInstances();
            if (Where[K].IsEmpty()) continue;
            Bits[K]->AddInstances(Where[K],false,true);
            if (K!=Sparks) for (int32 I=0; I<Where[K].Num(); ++I) Bits[K]->SetCustomData(I,MakeArrayView(&Ink[K][I*4],4),I==Where[K].Num()-1);
        }
}
