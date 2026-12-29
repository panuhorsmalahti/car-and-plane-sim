#include "Lawn.h"
#include "SimGameMode.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"

bool FLawn::Plant(ASimGameMode& Game,FIntPoint Cell,FTransform& Where) const
{
    FVector2D Middle = (FVector2D(Cell)+.5)*Square;
    const auto& Map = Game.Map;
    // Nothing on roads, water or under buildings, checked out to the corners.
    auto Free = [&](FVector2D Centre,double Half)
    {
        for (const FVector2D& Corner : {FVector2D(0,0),FVector2D(1,1),FVector2D(1,-1),FVector2D(-1,1),FVector2D(-1,-1)})
        {
            const FVector2D P = Centre+Corner*Half;
            if (Map.Paved(P) || Map.Covers(FWorldMap::Water,P) || Map.Covers(FWorldMap::Building,P)) return false;
        }
        return true;
    };
    // Along an edge a smaller patch fills what is left of the square.
    double Size = 1;
    if (!Free(Middle,48))
    {
        Size = 0;
        for (const FVector2D& Corner : {FVector2D(1,1),FVector2D(1,-1),FVector2D(-1,1),FVector2D(-1,-1)})
            if (Free(Middle+Corner*25,23)) { Middle += Corner*25; Size = .5; break; }
        if (Size==0) return false;
    }
    // The circuit's own ground is drawn as field on the map, but it is mown grass.
    const bool Circuit = Game.Track.Contains(FVector(Middle,0));
    if (!Circuit && (Map.Covers(FWorldMap::Field,Middle) || Map.Covers(FWorldMap::Meadow,Middle))) return false;
    // Little grass grows in the shade of a wood.
    if ((Circuit ? Map.Covers(FWorldMap::Field,Middle) : Map.Covers(FWorldMap::Forest,Middle)) && GetTypeHash(Cell*7)%100>22) return false;
    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(LawnGround),false);
    const double Ground = Game.Land.Height(Middle), Top = Circuit ? 6000 : Ground+400;
    if (!Game.GetWorld()->LineTraceSingleByChannel(Hit,FVector(Middle,Top),FVector(Middle,Ground-500),ECC_WorldStatic,Query)) return false;
    if (Hit.ImpactNormal.Z<.8) return false;
    // Not on top of the barriers. Outside the circuit anything higher than the land is a roof, a car or a wall.
    if (Circuit ? Hit.GetComponent() && Hit.GetComponent()->IsA<UStaticMeshComponent>() : Hit.ImpactPoint.Z>Ground+12) return false;
    const uint32 Seed = GetTypeHash(Cell);
    FQuat Turn(FVector::UpVector,(Seed%4)*UE_HALF_PI);
    Turn = FQuat::FindBetweenNormals(FVector::UpVector,Hit.ImpactNormal)*Turn;
    Where = FTransform(Turn,Hit.ImpactPoint-FVector(0,0,3.5),FVector(Size,Size,.8+.045*(Seed/7%9)));
    return true;
}

void FLawn::Follow(ASimGameMode& Game,FVector Eye)
{
    if (Failed) return;
    if (!Blades.IsValid())
    {
        // Settings > Graphics > Foliage at its lowest leaves the lawn out, from the next start.
        auto* Shape = LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Environment/SM_Grass.SM_Grass"));
        if (!Shape || UGameUserSettings::GetGameUserSettings()->GetFoliageQuality()<1) { Failed = true; return; }
        auto* Owner = Game.GetWorld()->SpawnActor<AActor>();
        auto* Group = NewObject<UInstancedStaticMeshComponent>(Owner);
        Owner->SetRootComponent(Group);
        Group->SetMobility(EComponentMobility::Movable);
        Group->SetStaticMesh(Shape);
        Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        // Too fine for the shadow map; contact shadows ground it.
        Group->SetCastShadow(false);
        Group->bAffectDistanceFieldLighting = false;
        if (auto* Look = Group->CreateDynamicMaterialInstance(0)) Game.Trod.Dress(*Look);
        Group->RegisterComponent();
        TArray<FTransform> Empty;
        Empty.Init(FTransform(FQuat::Identity,FVector(0,0,-100000),FVector(.001)),Side*Side);
        Group->AddInstances(Empty,false,true);
        At.Init(FIntPoint(MAX_int32,MAX_int32),Side*Side);
        Full.Init(false,Side*Side);
        Blades = Group;
    }
    auto* Group = Blades.Get();
    // Too small to see from the air.
    const bool Low = Eye.Z-Game.Land.Height(FVector2D(Eye))<7000 && Game.Weather.Snow<.4f;
    if (Group->GetVisibleFlag()!=Low) Group->SetVisibility(Low);
    if (!Low) return;
    const FIntPoint Middle(FMath::FloorToInt32(Eye.X/Square),FMath::FloorToInt32(Eye.Y/Square));
    bool Moved = false;
    int32 Work = 0;
    // A jump to another place plants everything at once, hidden by the cut.
    const bool Jump = FVector::DistSquared2D(Eye,Last)>FMath::Square(3000.);
    Last = Eye;
    const double From = FPlatformTime::Seconds();
    // Each place in the table always holds the one square within reach that maps to it.
    for (int32 Seen=0; Seen<Side*Side && (Jump || Work%16 || !Work || FPlatformTime::Seconds()<From+.001); ++Seen)
    {
        const int32 I = Next;
        Next = (Next+1)%(Side*Side);
        auto Nearest = [](int32 Slot,int32 Centre) { return Centre-Side/2+(((Slot-(Centre-Side/2))%Side)+Side)%Side; };
        const FIntPoint Cell(Nearest(I%Side,Middle.X),Nearest(I/Side,Middle.Y));
        if (At[I]==Cell) continue;
        At[I] = Cell;
        ++Work;
        FTransform Where;
        const bool Grows = Plant(Game,Cell,Where);
        if (!Grows && !Full[I]) continue;
        if (!Grows) Where = FTransform(FQuat::Identity,FVector(Eye.X,Eye.Y,-100000),FVector(.001));
        Grown += int32(Grows)-int32(Full[I]);
        Full[I] = Grows;
        Group->UpdateInstanceTransform(I,Where,true,false,true);
        Moved = true;
    }
    if (Moved) Group->MarkRenderInstancesDirty();
    if (Jump) UE_LOG(LogTemp,Verbose,TEXT("Lawn: %d of %d squares, %.1f ms"),Grown,Side*Side,(FPlatformTime::Seconds()-From)*1000);
}
