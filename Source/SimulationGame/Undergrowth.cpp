#include "Undergrowth.h"
#include "Helsinki.h"
#include "SimGameMode.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"

namespace
{
    struct FKind { const TCHAR* Mesh; int32 Most; bool Shade; double Low, High; };
    // Most in one square, whether it throws a shadow, and the range of sizes.
    const FKind Table[] = {
        {TEXT("SM_TallGrass"),14,false,.75,1.35},{TEXT("SM_Lupin"),10,true,.8,1.2},{TEXT("SM_Flowers"),9,false,.8,1.2},
        {TEXT("SM_Fern"),9,true,.7,1.35},{TEXT("SM_Bilberry"),44,true,.8,1.5},{TEXT("SM_Bush"),2,true,.5,1.35},
        {TEXT("SM_Reed"),12,true,.75,1.15},{TEXT("SM_Deadwood"),1,true,.8,1.3},{TEXT("SM_Stone"),3,true,.25,1.5},{TEXT("SM_Spruce"),2,true,.9,3.2}};
    static_assert(UE_ARRAY_COUNT(Table)==FUndergrowth::Kinds);
    // Share of the places taken, by ground and kind.
    const float Share[][FUndergrowth::Kinds] = {
        {0,0,0,0,0,0,0,0,0,0},
        {.90f,.62f,.75f,0,0,.10f,0,0,.05f,0},           // verge
        {.06f,0,0,.60f,.95f,.09f,0,.18f,.24f,.34f},     // forest
        {.25f,0,.05f,0,0,.10f,.80f,0,.45f,0},           // shore
        {1.f,.05f,.85f,0,0,.01f,0,0,0,0},              // meadow
        {.42f,.04f,.34f,0,0,.06f,0,0,.03f,.02f},       // open ground
        {0,0,0,0,0,.05f,0,0,0,0}};                      // yards in town, mown
}

FUndergrowth::EGround FUndergrowth::Ground(ASimGameMode& Game,FVector2D P)
{
    using namespace Helsinki;
    const auto& Map = Game.Map;
    auto Any = [&](FWorldMap::ELayer Layer,double Away)
    {
        for (const FVector2D& Way : {FVector2D(1,0),FVector2D(-1,0),FVector2D(0,1),FVector2D(0,-1)}) if (Map.Covers(Layer,P+Way*Away)) return true;
        return false;
    };
    auto Hard = [&](FVector2D Q) { return Map.Paved(Q) || Map.Covers(FWorldMap::Building,Q); };
    if (Hard(P) || Hard(P+FVector2D(70,70)) || Hard(P+FVector2D(-70,70)) || Hard(P+FVector2D(70,-70)) || Hard(P+FVector2D(-70,-70))) return Bare;
    if (Map.Covers(FWorldMap::Water,P)) return Bare;
    // The home, its test course and the airfield are mown.
    if (FMath::Abs(P.X-HomeX)<41000 && P.Y>HomeY-3100 && P.Y<HomeY+32500) return Bare;
    if (P.X>-32000 && P.X<350000 && FMath::Abs(P.Y-Runway)<9500) return Bare;
    if (P.X>-32000 && P.X<160000 && P.Y>Runway-40000 && P.Y<Runway) return Bare;
    if (Game.Track.Contains(FVector(P,0)))
        // The circuit's woods are drawn as field.
        return Map.Covers(FWorldMap::Field,P) ? Forest : Any(FWorldMap::Water,350) ? Shore : Bare;
    if (P.Y<-5000 && !Game.Land.Beyond(P)) return Any(FWorldMap::Water,500) ? Shore : P.Y>-72000 && FMath::Abs(P.X)<52000 ? Yard : Open;
    if (Any(FWorldMap::Water,450)) return Shore;
    if (Map.Covers(FWorldMap::Forest,P)) return Forest;
    if (Map.Covers(FWorldMap::Field,P)) return Bare;
    if (Map.Covers(FWorldMap::Meadow,P)) return Meadow;
    for (const FVector2D& Way : {FVector2D(1,0),FVector2D(-1,0),FVector2D(0,1),FVector2D(0,-1)}) if (Map.Paved(P+Way*520)) return Verge;
    return Open;
}

void FUndergrowth::Build(ASimGameMode& Game)
{
    auto* Owner = Game.GetWorld()->SpawnActor<AActor>();
    auto* Root = NewObject<USceneComponent>(Owner);
    Owner->SetRootComponent(Root);
    Root->RegisterComponent();
    for (int32 K=0; K<Kinds; ++K)
    {
        auto* Shape = LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/Environment/%s.%s"),Table[K].Mesh,Table[K].Mesh));
        if (!Shape) { Failed = true; return; }
        auto* Group = NewObject<UInstancedStaticMeshComponent>(Owner);
        Group->SetupAttachment(Root);
        Group->SetMobility(EComponentMobility::Movable);
        Group->SetStaticMesh(Shape);
        Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Group->SetCastShadow(Table[K].Shade);
        Group->bAffectDistanceFieldLighting = false;
        Group->SetWorldPositionOffsetDisableDistance(9000);
        if (K!=Stone && K!=Deadwood && K!=Sapling)
            for (int32 I=0; I<Group->GetNumMaterials(); ++I) if (auto* Look = Group->CreateDynamicMaterialInstance(I)) Game.Trod.Dress(*Look);
        Group->RegisterComponent();
        TArray<FTransform> Empty;
        Empty.Init(FTransform(FQuat::Identity,FVector(0,0,-100000),FVector(.001)),Side*Side*Table[K].Most);
        Group->AddInstances(Empty,false,true);
        Full[K].Init(false,Empty.Num());
        Groups[K] = Group;
    }
    At.Init(FIntPoint(MAX_int32,MAX_int32),Side*Side);
    Ready = true;
}

void FUndergrowth::Follow(ASimGameMode& Game,FVector Eye)
{
    if (Failed) return;
    if (!Ready)
    {
        if (UGameUserSettings::GetGameUserSettings()->GetFoliageQuality()<1) { Failed = true; return; }
        Build(Game);
        if (Failed) return;
    }
    const bool Low = Eye.Z-Game.Land.Height(FVector2D(Eye))<16000;
    if (Groups[0]->GetVisibleFlag()!=Low) for (auto& Group : Groups) Group->SetVisibility(Low);
    if (!Low) return;
    const FIntPoint Middle(FMath::FloorToInt32(Eye.X/Square),FMath::FloorToInt32(Eye.Y/Square));
    const bool Jump = FVector::DistSquared2D(Eye,Last)>FMath::Square(6000.);
    Last = Eye;
    bool Moved[Kinds] = {};
    const double From = FPlatformTime::Seconds();
    for (int32 Seen=0; Seen<Side*Side && (Jump || FPlatformTime::Seconds()<From+.0012); ++Seen)
    {
        const int32 I = Next;
        Next = (Next+1)%(Side*Side);
        auto Nearest = [](int32 Slot,int32 Centre) { return Centre-Side/2+(((Slot-(Centre-Side/2))%Side)+Side)%Side; };
        const FIntPoint Cell(Nearest(I%Side,Middle.X),Nearest(I/Side,Middle.Y));
        if (At[I]==Cell) continue;
        At[I] = Cell;
        FRandomStream Dice(int32(HashCombineFast(GetTypeHash(Cell.X*7919),GetTypeHash(Cell.Y*104729))));
        const bool Circuit = Game.Track.Contains(FVector((FVector2D(Cell)+.5)*Square,0));
        for (int32 K=0; K<Kinds; ++K)
        {
            // Plants stand in company: each kind has its own patches some tens of metres across.
            const double Patch = .62+.9*FMath::PerlinNoise2D(FVector2D(Cell)*.23+FVector2D(K*17.3,K*5.1));
            for (int32 N=0; N<Table[K].Most; ++N)
            {
                const FVector2D P = (FVector2D(Cell)+FVector2D(Dice.FRand(),Dice.FRand()))*Square;
                const float Luck = Dice.FRand(), Large = Dice.FRand(), Turn = Dice.FRand()*360, Lean = Dice.FRandRange(-6,6);
                const int32 Slot = I*Table[K].Most+N;
                bool Grows = Luck<.95f*FMath::Clamp(float(Patch*1.8),.1f,1.8f);
                if (Grows) Grows = Luck<Share[Ground(Game,P)][K]*FMath::Clamp(float(Patch*1.8),.1f,1.8f);
                FTransform Where(FQuat::Identity,FVector(0,0,-100000),FVector(.001));
                FHitResult Hit;
                const double Land = Grows ? Game.Land.Height(P) : 0;
                if (Grows)
                {
                    FCollisionQueryParams Query(SCENE_QUERY_STAT(PlantGround),false);
                    Grows = Game.GetWorld()->LineTraceSingleByChannel(Hit,FVector(P,Circuit ? 6000 : Land+400),FVector(P,Land-500),ECC_WorldStatic,Query) && Hit.ImpactNormal.Z>.6 &&
                        (Circuit ? !(Hit.GetComponent() && Hit.GetComponent()->IsA<UStaticMeshComponent>()) : Hit.ImpactPoint.Z<Land+12);
                }
                if (Grows)
                {
                    const double Size = FMath::Lerp(Table[K].Low,Table[K].High,K==Stone ? Large*Large*Large : Large);
                    FQuat Pose = FRotator(K==Stone ? Lean*3 : Lean*.5,Turn,0).Quaternion();
                    // Low plants and stones follow the slope; stems stand up.
                    if (K==Bilberry || K==Deadwood || K==Stone || K==TallGrass || K==Flowers) Pose = FQuat::FindBetweenNormals(FVector::UpVector,Hit.ImpactNormal)*Pose;
                    Where = FTransform(Pose,Hit.ImpactPoint-FVector(0,0,K==Stone ? 6*Size : 2),FVector(Size,Size,Size*FMath::Lerp(.85,1.15,Turn/360)));
                }
                if (!Grows && !Full[K][Slot]) continue;
                Grown[K] += int32(Grows)-int32(Full[K][Slot]);
                Full[K][Slot] = Grows;
                Groups[K]->UpdateInstanceTransform(Slot,Where,true,false,true);
                Moved[K] = true;
            }
        }
    }
    for (int32 K=0; K<Kinds; ++K) if (Moved[K]) Groups[K]->MarkRenderInstancesDirty();
    if (Jump) UE_LOG(LogTemp,Verbose,TEXT("Undergrowth: grass %d, fern %d, bush %d, %.1f ms"),Grown[TallGrass],Grown[Fern],Grown[Bush],(FPlatformTime::Seconds()-From)*1000);
}
