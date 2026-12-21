#include "SimGameMode.h"
#include "VehicleMesh.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

void ASimGameMode::MarkCourse()
{
    // Keep markings out of wheel queries. The asphalt below is a single continuous surface.
    auto* Course = GetWorld()->SpawnActor<AActor>();
    auto Batch = [&](FLinearColor Shade)
    {
        auto* Parts = NewObject<UInstancedStaticMeshComponent>(Course);
        if (!Course->GetRootComponent()) Course->SetRootComponent(Parts);
        else Parts->SetupAttachment(Course->GetRootComponent());
        Parts->SetStaticMesh(Cube);
        Parts->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Parts->RegisterComponent();
        Parts->CreateDynamicMaterialInstance(0,Surface)->SetVectorParameterValue(TEXT("Color"),Shade);
        return Parts;
    };
    auto* White = Batch({0.77f,0.78f,0.75f});
    auto* Red = Batch({0.68f,0.021f,0.008f});
    auto* Green = Batch({0.06f,0.17f,0.046f});
    auto* Charcoal = Batch({0.008f,0.012f,0.022f});
    auto* Orange = Batch({1,0.27f,0.012f});
    auto Part = [](UInstancedStaticMeshComponent* Group, FVector Position, FVector Size, double Yaw=0.)
    {
        Group->AddInstance(FTransform(FRotator(0,Yaw,0), Position, Size/100.));
    };
    Part(Green,{0,20000,0},{58400,7400,1});
    for (double Sign : {-1.,1.})
    {
        const double Lane = 20000-6000*Sign;
        for (double Edge : {-1.,1.})
        {
            Part(White,{0,Lane+Edge*640,1},{64000,16,1});
            for (int I=0; I<64; ++I)
            {
                double A = (I+0.5)*UE_DOUBLE_PI/64;
                FVector Radial(FMath::Sin(A)*Sign,-FMath::Cos(A)*Sign,0);
                FVector Center(32000*Sign,20000,1);
                const double R = 6000 + Edge*640;
                Part(White,Center+R*Radial,{R*UE_DOUBLE_PI/64+2,18,1},FMath::RadiansToDegrees(A));
                Part(I%2 ? Red : White,Center+(R+Edge*48)*Radial,{R*UE_DOUBLE_PI/64,75,1},FMath::RadiansToDegrees(A));
            }
        }
        // Braking boards count down in 50 m increments before each bend.
        for (int N=1; N<=3; ++N)
        {
            double X = (32000-N*5000)*Sign;
            Part(Charcoal,{X,Lane-820*Sign,80},{14,185,160});
            for (int J=0; J<N; ++J)
                Part(White,{X-9*Sign,Lane-820*Sign+(J-(N-1)*0.5)*50,90},{5,26,98});
        }
        for (int I=-31; I<=31; ++I)
        {
            Part(White,{I*1000.,Lane-340,1},{275,12,1});
            Part(Orange,{I*1000.,Lane+790,32},{18,18,64});
            Part(White,{I*1000.,Lane+790,47},{20,20,11});
        }
        if (Sign>0)
        {
            for (double Side : {-1.,1.}) Part(Green,{Side*20875,29900,0},{37750,4000,1});
        }
        else
        {
            Part(Green,{-20335,9900,0},{38830,3800,1});
            Part(Green,{19915,9900,0},{39670,3800,1});
        }
        for (int I=-39; I<=39; ++I)
        {
            if (Sign>0 ? FMath::Abs(I)<=2 : (I==-1 || I==0)) continue;
            for (double Height : {35.,74.})
                Part(I%2 ? White : Red,{I*1000.,20000+Sign*11965,Height},{998,25,25});
        }
    }
    // Use real-sized quads to avoid culling extremely thin, scaled runway instances.
    VehicleMesh::FPanelMesh Paint;
    auto Stripe = [&](UInstancedStaticMeshComponent* Group,FVector P,FVector Size)
    {
        const FVector X(Size.X/2,0,0), Y(0,Size.Y/2,0);
        P.Z = 3;
        Paint.Quad(Group==White ? VehicleMesh::White : VehicleMesh::Amber,
            P-X-Y,P+X-Y,P+X+Y,P-X+Y,FVector::UpVector);
    };
    // Runway and access lane share the same ground datum as the JSBSim contact plane.
    for (double Side : {-1.,1.})
    {
        Stripe(White,{150000,52000+Side*2820,1},{340000,40,1});
        Stripe(Orange,{Side*1870,40500,1},{25,17000,1});
        for (double End : {-1.,1.})
        {
            for (int I=0; I<8; ++I)
                Stripe(White,{150000+End*167500,52000+Side*(300+I*300),1},{3400,145,1});
            Stripe(White,{150000+End*140000,52000+Side*1300,1},{5000,600,1});
        }
    }
    for (int I=-2; I<=52; ++I) Stripe(White,{I*6000.,52000,1},{3000,70,1});
    Stripe(Orange,{1300,40900,1},{22,18500,1});
    Paint.Attach(Course->GetRootComponent(),FVector::ZeroVector,Surface);
    auto* Forest = Batch({0.024f,0.095f,0.032f});
    FRandomStream Random(738);
    for (int I=0; I<2400; ++I)
    {
        double X = Random.FRandRange(-900000,900000), Y = Random.FRandRange(-900000,900000);
        if (FMath::Abs(Y-52000)<100000 && X>-100000 && X<400000) continue;
        Part(I%3 ? Forest : Green,{X,Y,-60},{Random.FRandRange(5000,40000),Random.FRandRange(5000,18000),100});
    }
    auto* Pine = Batch({0.024f,0.091f,0.038f});
    auto* Spruce = Batch({0.046f,0.14f,0.069f});
    auto* Cone = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cone.Cone"));
    Pine->SetStaticMesh(Cone);
    Spruce->SetStaticMesh(Cone);
    auto* Wood = Batch({0.13f,0.066f,0.023f});
    for (int I=0; I<2400; ++I)
    {
        double X = Random.FRandRange(-50000,380000);
        double Y = 52000+(I%2 ? 1 : -1)*Random.FRandRange(10000,29000);
        if (Y<52000 && X<50000) continue;
        const double H = Random.FRandRange(700,1850), W = H*0.43;
        Part(Wood,{X,Y,H*0.1},{42,42,H*0.3});
        auto* Needles = I%3 ? Pine : Spruce;
        Part(Needles,{X,Y,H*0.48},{W,W,H*0.7});
        Part(Needles,{X,Y,H*0.68},{W*0.72,W*0.72,H*0.64});
    }
    for (int I=0; I<26; ++I)
        Part(White,{-30800.+(I%2)*49,13375.+I*50,1},{50,50,1});
}
