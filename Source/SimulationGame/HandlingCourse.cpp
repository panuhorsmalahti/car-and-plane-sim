#include "SimGameMode.h"
#include "Helsinki.h"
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
        // The whole oval, lane and braking-board layout follows the relocated home.
        Position += FVector(Helsinki::HomeX, Helsinki::HomeY, 0);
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
    for (int I=0; I<26; ++I)
        Part(White,{-30800.+(I%2)*49,13375.+I*50,1},{50,50,1});
}
