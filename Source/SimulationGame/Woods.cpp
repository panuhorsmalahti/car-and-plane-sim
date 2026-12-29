#include "Woods.h"
#include "GrovePatterns.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"

namespace
{
    const TCHAR* SingleTrees[] = {TEXT("SM_Pine"),TEXT("SM_Spruce"),TEXT("SM_Birch")};
}

void FWoods::Begin(AActor* InOwner)
{
    *this = FWoods();
    Owner = InOwner;
}

UInstancedStaticMeshComponent* FWoods::Batch(const TCHAR* Mesh) const
{
    auto* Group = NewObject<UInstancedStaticMeshComponent>(Owner.Get());
    Group->SetupAttachment(Owner->GetRootComponent());
    Group->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/Environment/%s.%s"),Mesh,Mesh)));
    Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Group->SetCanEverAffectNavigation(false);
    return Group;
}

void FWoods::Plant(FVector At,double Turn,float Size,int32 Main,int32 Variant)
{
    auto& Region = Land.FindOrAdd(FIntPoint(FMath::FloorToInt32(At.X/RegionSize),FMath::FloorToInt32(At.Y/RegionSize)));
    Region.Groves.Add({FTransform(FRotator(0,Turn,0),At,FVector(Size)),FMath::Clamp(Main,0,2)*GroveVariants+Variant%GroveVariants});
    // The crowns reach about forty metres from the middle, and twenty up.
    Region.Bounds += FBox(At-FVector(4000,4000,0),At+FVector(4000,4000,2000));
    ++Planted;
}

void FWoods::Finish()
{
    for (auto& Pair : Land)
    {
        auto& Region = Pair.Value;
        for (int32 Pattern=0; Pattern<3*GroveVariants; ++Pattern)
        {
            TArray<FTransform> Places;
            for (const auto& Grove : Region.Groves) if (Grove.Pattern==Pattern) Places.Add(Grove.Where);
            if (Places.IsEmpty()) continue;
            const int32 Main = Pattern/GroveVariants;
            auto Add = [&](const TCHAR* Part)
            {
                auto* Group = Batch(*FString::Printf(TEXT("SM_Grove%s%d"),Part,Pattern%GroveVariants));
                Group->bAffectDistanceFieldLighting = false;
                Group->AddInstances(Places,false);
                Group->RegisterComponent();
                Region.Far.Add(Group);
            };
            Add(SingleTrees[Main]+3);
            // The spruces among birches.
            if (Main==Birch) Add(TEXT("Under"));
        }
    }
}

void FWoods::Raise(FRegion& Region)
{
    TArray<FTransform> Places[3];
    for (const auto& Grove : Region.Groves)
        for (const FGroveTree& Tree : GrovePatterns[Grove.Pattern])
            Places[Tree.Kind].Add(FTransform(FRotator(0,Tree.Turn,0),FVector(Tree.X,Tree.Y,0),FVector(Tree.High/100))*Grove.Where);
    for (int32 Kind=0; Kind<3; ++Kind)
    {
        if (Places[Kind].IsEmpty()) continue;
        auto* Group = Batch(SingleTrees[Kind]);
        // They stand still where the swaying is too small to see.
        Group->SetWorldPositionOffsetDisableDistance(16000);
        Group->AddInstances(Places[Kind],false);
        Group->RegisterComponent();
        Region.Near.Add(Group);
    }
    for (auto& Group : Region.Far) if (Group.IsValid()) Group->SetVisibility(false);
}

void FWoods::Fell(FRegion& Region)
{
    for (auto& Group : Region.Near) if (Group.IsValid()) Group->DestroyComponent();
    Region.Near.Reset();
    for (auto& Group : Region.Far) if (Group.IsValid()) Group->SetVisibility(true);
}

void FWoods::Stream(FVector Eye,double Seconds)
{
    if (!Owner.IsValid()) return;
    const FVector Step = Eye-LastEye;
    // Faster than anything here flies: the player was put somewhere else.
    const bool Jumped = !Started || Step.Size()>FMath::Max(5000.,Seconds*60000);
    const FVector Ahead = Jumped ? Eye : Eye+(Step/FMath::Max(.001,Seconds)*3).GetClampedToMaxSize(90000);
    LastEye = Eye;
    Started = true;
    FRegion* Next = nullptr;
    double Nearest = FMath::Square(Load);
    for (auto& Pair : Land)
    {
        auto& Region = Pair.Value;
        const double Away = FMath::Min(Region.Bounds.ComputeSquaredDistanceToPoint(Eye),Region.Bounds.ComputeSquaredDistanceToPoint(Ahead));
        if (!Region.Near.IsEmpty())
        {
            if (Away>FMath::Square(Drop)) Fell(Region);
        }
        else if (Away<FMath::Square(Load))
        {
            if (Jumped) Raise(Region);
            else if (Away<Nearest) { Nearest = Away; Next = &Region; }
        }
    }
    if (Next) Raise(*Next);
}

int32 FWoods::Loaded() const
{
    int32 Count = 0;
    for (const auto& Pair : Land) Count += !Pair.Value.Near.IsEmpty();
    return Count;
}

int32 FWoods::Trees() const
{
    int32 Count = 0;
    for (const auto& Pair : Land) for (const auto& Group : Pair.Value.Near) if (Group.IsValid()) Count += Group->GetInstanceCount();
    return Count;
}

double FWoods::Clear(FVector From) const
{
    double Away = UE_BIG_NUMBER;
    for (const auto& Pair : Land)
        if (Pair.Value.Near.IsEmpty()) Away = FMath::Min(Away,FMath::Sqrt(Pair.Value.Bounds.ComputeSquaredDistanceToPoint(From)));
    return Away;
}
