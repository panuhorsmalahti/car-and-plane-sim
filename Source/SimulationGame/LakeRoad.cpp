#include "LakeRoad.h"
#include "Helsinki.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"

void FLakeRoad::Layout()
{
    using namespace Helsinki;
    const FVector Knots[] = {
        {HomeX-1600,HomeY+34350,0},{-135000,625000,0},{-171000,630000,0},
        {-214000,598000,0},{-274000,591000,0},{-310000,556000,0},
        {-346000,563000,0},{-398000,525000,0},{-429000,Y,0},{JunctionX,Y,0}
    };
    // Match segment tangents at each knot. Keep samples around ten metres apart.
    for (int I=0; I<UE_ARRAY_COUNT(Knots)-1; ++I)
    {
        const FVector A = Knots[I], B = Knots[I+1];
        const FVector U = I==0 ? B-A : (B-Knots[I-1])*.5;
        const FVector V = I+2==UE_ARRAY_COUNT(Knots) ? B-A : (Knots[I+2]-A)*.5;
        const int N = FMath::CeilToInt((B-A).Size()/1000);
        for (int J=0; J<N; ++J)
            Path.Add(FMath::CubicInterp(A,U,B,V,double(J)/N));
    }
    Junction = Path.Num();
    for (int I=0; I<=448; ++I)
    {
        const double Angle = I*UE_DOUBLE_PI/224;
        Path.Add({X+59000*FMath::Cos(Angle),Y+81500*FMath::Sin(Angle),0});
    }
    for (int I=1; I<Path.Num(); ++I) LengthKm += FVector::Distance(Path[I],Path[I-1])/100000.;
    for (int I=0; I<Path.Num()-1; I+=ChunkSize)
    {
        auto& Chunk = Chunks.AddDefaulted_GetRef();
        Chunk.Centre = Path[FMath::Min(I+ChunkSize/2,Path.Num()-1)];
    }
}

bool FLakeRoad::NearRoad(FVector Location,double Radius) const
{
    for (int I=0; I<Chunks.Num(); ++I)
    {
        if (FVector::DistSquared2D(Chunks[I].Centre,Location)>FMath::Square(Radius+18000)) continue;
        for (int J=I*ChunkSize; J<FMath::Min(Path.Num()-1,(I+1)*ChunkSize); ++J)
            if (FMath::PointDistToSegmentSquared(Location,Path[J],Path[J+1])<Radius*Radius) return true;
    }
    return false;
}

// Only decorative detail streams. The road surface, collision, skyline and parked vehicles stay loaded.
void FLakeRoad::Stream(AActor* Owner,UStaticMesh* Cube,UStaticMesh* Tree,UMaterialInterface* Material,
    FVector Eye,double Seconds)
{
    const FVector Velocity = (Eye-LastEye)/FMath::Max(.001,Seconds);
    LastEye = Eye;
    const FVector Ahead = Predict(Eye,Velocity);
    TArray<int32> Wanted;
    Active = 0;
    for (int I=0; I<Chunks.Num(); ++I)
    {
        auto& Chunk = Chunks[I];
        const double Range = FMath::PointDistToSegmentSquared(Chunk.Centre,Eye,Ahead);
        if (Chunk.Trees.IsValid() && Range>FMath::Square(78000.))
        {
            Chunk.Trees->DestroyComponent();
            Chunk.Posts->DestroyComponent();
            Chunk.Trees.Reset();
            Chunk.Posts.Reset();
        }
        if (Chunk.Trees.IsValid()) ++Active;
        else if (Range<FMath::Square(57000.)) Wanted.Add(I);
    }
    Wanted.Sort([&](int A,int B)
    {
        return FVector::DistSquared(Chunks[A].Centre,Eye)<FVector::DistSquared(Chunks[B].Centre,Eye);
    });
    for (int K=0; K<FMath::Min(Wanted.Num(),2); ++K)
    {
        const int I = Wanted[K];
        auto& Chunk = Chunks[I];
        FRandomStream Random(1047+I);
        auto Batch = [&](UStaticMesh* Shape,FLinearColor Tint)
        {
            auto* Group = NewObject<UInstancedStaticMeshComponent>(Owner);
            Group->SetupAttachment(Owner->GetRootComponent());
            Group->SetStaticMesh(Shape);
            Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Group->CreateDynamicMaterialInstance(0,Material)->SetVectorParameterValue(TEXT("Color"),Tint);
            return Group;
        };
        auto* Trees = NewObject<UInstancedStaticMeshComponent>(Owner);
        Trees->SetupAttachment(Owner->GetRootComponent());
        Trees->SetStaticMesh(Tree);
        Trees->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        auto* Posts = Batch(Cube,{.83f,.83f,.74f});
        for (int J=I*ChunkSize; J<FMath::Min(Path.Num()-1,(I+1)*ChunkSize); ++J)
        {
            const FVector T = (Path[J+1]-Path[J]).GetSafeNormal();
            const FVector N = T^FVector::UpVector;
            if (J<9 || FVector::Dist2D(Path[J],Path[Junction])<8000) continue;
            for (double S : {-1.,1.})
            {
                if (J%3==0)
                    Posts->AddInstance(FTransform(FQuat::Identity,Path[J]+N*S*597+FVector(0,0,45),{.13,.13,.9}));
                for (int L=0; L<7; ++L)
                {
                    const FVector P = Path[J]+S*N*Random.FRandRange(1320,6100)+T*Random.FRandRange(-430,430);
                    const double H = Random.FRandRange(4,17);
                    Trees->AddInstance(FTransform(FRotator(0,H*97,0),P,{H,H,H}));
                }
            }
        }
        Trees->RegisterComponent();
        Posts->RegisterComponent();
        Chunk.Trees = Trees;
        Chunk.Posts = Posts;
        ++Active;
    }
}
