#include "VehicleArt.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "MaterialShared.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/MemoryReader.h"
#if WITH_EDITOR
#include "Async/ParallelFor.h"
#include "MeshAdapter.h"
#include "Misc/PackageName.h"
#include "Spatial/MeshAABBTree3.h"
#include "StaticMeshAttributes.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#endif

namespace
{
    constexpr const TCHAR* BakeFolder = TEXT("/Game/Vehicles/Meshes/");
    // Fabrics, whose fibres catch the light where they are seen edge on.
    bool Woven(const FString& Finish)
    {
        static const TSet<FString> Fabrics = {TEXT("trim:r34suede"),TEXT("trim:r34headliner"),TEXT("trim:r34carpet"),TEXT("trim:r34mat"),
            TEXT("trim:carpet"),TEXT("trim:seat"),TEXT("trim:sheepskin"),TEXT("trim:glareshield")};
        return Fabrics.Contains(Finish);
    }
    FString StampFile(const FString& Model) { return FPaths::ProjectContentDir()/TEXT("Vehicles/Meshes")/(Model+TEXT(".stamp")); }
}

bool FVehicleArt::Read(const FString& Name)
{
    const FString File = FPaths::ProjectContentDir()/TEXT("Vehicles")/(Name+TEXT(".vmesh"));
    TArray<uint8> Bytes, Payload;
    Model = Name;
    if (!FFileHelper::LoadFileToArray(Bytes,*File) || Bytes.Num()<5) return false;
    Stamp = FCrc::MemCrc32(Bytes.GetData(),Bytes.Num());
    FString Known;
    Baked = FFileHelper::LoadFileToString(Known,*StampFile(Name)) && Known.TrimStartAndEnd()==FString::Printf(TEXT("%08x"),Stamp);
    if (!Baked && !IsRunningCommandlet()) UE_LOG(LogTemp,Warning,TEXT("The static meshes of %s are out of date. Run the VehicleMeshes commandlet."),*Name);
    int32 Size = 0;
    FMemory::Memcpy(&Size,Bytes.GetData(),4);
    if (Size<8 || Size>128*1024*1024) return false;
    Payload.SetNumUninitialized(Size);
    if (!FCompression::UncompressMemory(NAME_Zlib,Payload.GetData(),Size,Bytes.GetData()+4,Bytes.Num()-4)) return false;
    FMemoryReader Reader(Payload);
    int32 Version=0,Count=0;
    Reader << Version << Count;
    if ((Version!=1 && Version!=2) || Count<1 || Count>512) return false;
    const int32 Stride = Version==2 ? 8 : 6;
    for (int32 I=0; I<Count; ++I)
    {
        if (Reader.TotalSize()-Reader.Tell()<84) return false;
        ANSICHAR Part[25]{}, Finish[25]{};
        Reader.Serialize(Part,24);
        Reader.Serialize(Finish,24);
        FSurface& S = Surfaces.AddDefaulted_GetRef();
        S.Layer = FName(ANSI_TO_TCHAR(Part));
        const FString FinishName(ANSI_TO_TCHAR(Finish));
        S.FinishKey = FinishName;
        S.Grain = FinishName.StartsWith(TEXT("trim:")) ||
            FinishName==TEXT("leather") || FinishName==TEXT("suede") ||
            FinishName==TEXT("rubber") || FinishName==TEXT("panel") || FinishName==TEXT("grey");
        S.Tint.A = 1;
        int32 Points=0,Indices=0;
        Reader << S.Tint.R << S.Tint.G << S.Tint.B << S.Metal << S.Roughness << S.Glow << S.Density << Points << Indices;
        if (Points<3 || Indices<3 || Indices%3 || Points*Stride*4LL+Indices*4LL>Reader.TotalSize()-Reader.Tell()) return false;
        S.Positions.Reserve(Points);
        S.Normals.Reserve(Points);
        S.UVs.Reserve(Points);
        for (int32 J=0; J<Points; ++J)
        {
            float P[8]{};
            Reader.Serialize(P,Stride*4);
            S.Positions.Emplace(P[0],P[1],P[2]);
            S.Normals.Emplace(P[3],P[4],P[5]);
            if (Version==2) S.UVs.Emplace(P[6],P[7]);
        }
        S.Indices.SetNumUninitialized(Indices);
        Reader.Serialize(S.Indices.GetData(),Indices*4);
        for (int32 Index : S.Indices) if (Index<0 || Index>=Points) return false;
    }
    return !Reader.IsError() && Reader.AtEnd();
}

bool FVehicleArt::Bends(FName Layer)
{
    static const TSet<FName> Parts = {TEXT("Wing"),TEXT("FlapInL"),TEXT("FlapInR"),TEXT("FlapOutL"),TEXT("FlapOutR"),TEXT("SlatL"),TEXT("SlatR"),
        TEXT("SpoilerL"),TEXT("SpoilerR"),TEXT("GroundSpoilerL"),TEXT("GroundSpoilerR"),TEXT("AileronL"),TEXT("AileronR")};
    return Parts.Contains(Layer);
}

UMaterialInterface* FVehicleArt::Family(const FSurface& S)
{
    const bool bPaint = S.FinishKey==TEXT("r34:paint");
    const bool bMirror = S.FinishKey==TEXT("mirror:glass");
    const bool bScreen = S.FinishKey.StartsWith(TEXT("scr:"));
    const bool bDecal = S.FinishKey.StartsWith(TEXT("tex:"));
    const bool bMasonry = S.FinishKey.StartsWith(TEXT("plaster")) || S.FinishKey==TEXT("granite");
    const bool bWheelPbr = S.FinishKey.StartsWith(TEXT("pbr:"));
    auto* Base = LoadObject<UMaterialInterface>(nullptr,
        bPaint ? TEXT("/Game/Vehicles/M_R34Paint.M_R34Paint") :
        bMirror ? TEXT("/Game/Vehicles/M_RearView.M_RearView") :
        bWheelPbr ? TEXT("/Game/Vehicles/M_WheelPBR.M_WheelPBR") :
        bScreen ? TEXT("/Game/Vehicles/M_Screen.M_Screen") :
        bDecal ? TEXT("/Game/Vehicles/M_Decal.M_Decal") :
        bMasonry ? TEXT("/Game/Environment/M_Surface.M_Surface") :
        Woven(S.FinishKey) ? TEXT("/Game/Vehicles/M_Cloth.M_Cloth") :
        S.Density>0 ? TEXT("/Game/Vehicles/M_Window.M_Window") :
        S.Grain ? TEXT("/Game/Vehicles/M_Trim.M_Trim") :
        Bends(S.Layer) ? TEXT("/Game/Vehicles/M_Airframe.M_Airframe") :
        TEXT("/Game/Vehicles/M_Coachwork.M_Coachwork"));
    if (!Base) UE_LOG(LogTemp,Error,TEXT("Vehicle material missing for finish %s"),*S.FinishKey);
    return Base;
}

bool FVehicleArt::Clear(const FSurface& S)
{
    const auto* Base = Family(S);
    return Base && IsTranslucentBlendMode(*Base);
}

FVehicleArt::EKind FVehicleArt::Kind(const FSurface& S)
{
    static const TSet<FString> Lined = {TEXT("pbr:WHEEL_ROTOR"),TEXT("wheel_lip"),TEXT("r34satin"),TEXT("air_lip")};
    return Clear(S) ? Glass : Lined.Contains(S.FinishKey) ? Brushed : Solid;
}

bool FVehicleArt::Rained(FName Layer) const
{
    // What rain falls on. The rest is inside the cabin.
    static const TSet<FName> Aloft = {TEXT("Body"),TEXT("Wing"),TEXT("Windshield"),TEXT("Rudder"),TEXT("Fan"),TEXT("NoseGear"),TEXT("NoseDoorL"),TEXT("NoseDoorR"),
        TEXT("MainGearL"),TEXT("MainGearR"),TEXT("WheelsUp"),TEXT("WiperL"),TEXT("WiperR"),TEXT("DeckGlass")};
    static const TCHAR* const Wings[] = {TEXT("Flap"),TEXT("Slat"),TEXT("Spoiler"),TEXT("GroundSpoiler"),TEXT("Aileron"),TEXT("Elevator")};
    const FString Part = Layer.ToString();
    bool Outside = Model==TEXT("Airliner") ? Aloft.Contains(Layer) : Model==TEXT("Traffic") || Layer==TEXT("Coachwork");
    if (Model==TEXT("Airliner") && !Part.EndsWith(TEXT("Handle"))) for (const TCHAR* Wing : Wings) Outside |= Part.StartsWith(Wing);
    return Outside;
}

TArray<FProcMeshTangent> FVehicleArt::Tangents(const FSurface& S)
{
    TArray<FProcMeshTangent> Tangents;
    const bool bWheelPbr = S.FinishKey.StartsWith(TEXT("pbr:"));
    // The cylindrical tread and planar sidewall/rotor UV charts have
    // analytic tangents. Use the exported smooth normals and these
    // tangents so the PBR normal maps rotate with the wheel.
    const bool bMetal = S.FinishKey.StartsWith(TEXT("pbr:WHEEL_SUSP"));
    if (bWheelPbr)
    {
        Tangents.Reserve(S.Positions.Num());
        for (int32 I=0;I<S.Positions.Num();++I)
        {
            const FVector P = S.Positions[I], N = S.Normals[I].GetSafeNormal();
            const bool Tread = S.FinishKey==TEXT("pbr:WHEEL_TREAD");
            const bool Sidewall = S.FinishKey==TEXT("pbr:WHEEL_SIDE");
            const FVector U = bMetal ? FVector::ForwardVector : Tread ? FVector(-P.Z,0,P.X) : FVector(Sidewall && P.Y<0 ? -1 : 1,0,0);
            const FVector V = bMetal ? FVector::UpVector : Tread ? FVector(0,1,0) : FVector(0,0,-1);
            const FVector T = (U-N*FVector::DotProduct(N,U)).GetSafeNormal();
            Tangents.Emplace(T,FVector::DotProduct(FVector::CrossProduct(N,T),V)<0);
        }
    }
    return Tangents;
}

void FVehicleArt::Dress(const FSurface& S,UMaterialInstanceDynamic& Material,bool Outside) const
{
    if (Outside) Material.SetScalarParameterValue(TEXT("Outside"),1);
    if (Kind(S)==Brushed)
    {
        // Lines run round an axis on turned parts, and along it on the plate of the console.
        const bool Lip = S.FinishKey==TEXT("air_lip"), Plate = S.FinishKey==TEXT("r34satin");
        Material.SetVectorParameterValue(TEXT("BrushAxis"),Lip || Plate ? FLinearColor(1,0,0,Lip ? .55f : .7f) : FLinearColor(0,1,0,S.FinishKey==TEXT("wheel_lip") ? .5f : .45f));
        // Ground smooth, unlike the castings and the rubber.
        Material.SetScalarParameterValue(TEXT("Pores"),0);
        // The two engines mirror each other.
        Material.SetVectorParameterValue(TEXT("BrushAt"),Lip ? FLinearColor(0,575,-112,2) : FLinearColor(0,0,0,Plate ? 0 : 1));
    }
    const bool bPaint = S.FinishKey==TEXT("r34:paint");
    const bool bMirror = S.FinishKey==TEXT("mirror:glass");
    const bool bScreen = S.FinishKey.StartsWith(TEXT("scr:"));
    const bool bDecal = S.FinishKey.StartsWith(TEXT("tex:"));
    const bool bMasonry = S.FinishKey.StartsWith(TEXT("plaster")) || S.FinishKey==TEXT("granite");
    const bool bWheelPbr = S.FinishKey.StartsWith(TEXT("pbr:"));
    if (bWheelPbr)
    {
        const FString TextureName = S.FinishKey.RightChop(4);
        for (const TPair<FString,FString>& Map : {
            TPair<FString,FString>(TEXT("Surface"),TEXT("")),
            TPair<FString,FString>(TEXT("NormalMap"),TEXT("_N")),
            TPair<FString,FString>(TEXT("RoughMap"),TEXT("_R"))})
        {
            const FString Name = TEXT("T_")+TextureName+Map.Value;
            const FString Path = FString::Printf(TEXT("/Game/Vehicles/Textures/%s.%s"),*Name,*Name);
            if (auto* Texture = LoadObject<UTexture2D>(nullptr,*Path))
                Material.SetTextureParameterValue(FName(*Map.Key),Texture);
            else
                UE_LOG(LogTemp,Error,TEXT("Wheel texture missing: %s"),*Path);
        }
        Material.SetScalarParameterValue(TEXT("Metal"),S.Metal);
    }
    else if (bMasonry) Material.SetVectorParameterValue(TEXT("Color"),S.Tint);
    else if (bScreen || bDecal)
    {
        const FString TextureName = S.FinishKey.StartsWith(TEXT("scr:ND_")) ? TEXT("ND") :
            S.FinishKey.StartsWith(TEXT("scr:PFD_")) ? TEXT("PFD") : S.FinishKey.RightChop(4);
        const FString TexturePath = FString::Printf(TEXT("/Game/Vehicles/Textures/T_%s.T_%s"),*TextureName,*TextureName);
        if (auto* Texture = LoadObject<UTexture2D>(nullptr,*TexturePath))
            Material.SetTextureParameterValue(TEXT("Surface"),Texture);
        else
            UE_LOG(LogTemp,Error,TEXT("Flight deck texture missing: %s"),*TexturePath);
        Material.SetVectorParameterValue(TEXT("Tint"),S.Tint);
        Material.SetScalarParameterValue(TEXT("Rough"),S.Roughness);
        Material.SetScalarParameterValue(TEXT("Metal"),S.Metal);
        Material.SetScalarParameterValue(TEXT("Glow"),S.Glow);
        if (bScreen)
        {
            Material.SetScalarParameterValue(TEXT("Gain"),S.Glow>0 ? S.Glow : 1.6f);
            Material.SetScalarParameterValue(TEXT("Power"),1.f);
        }
    }
    else if (!bMirror)
    {
        Material.SetVectorParameterValue(TEXT("Tint"),S.Tint);
        if (!S.Grain) Material.SetScalarParameterValue(TEXT("Metal"),S.Metal);
        // R34 leather and dash plastics have a much finer grain than the flight deck.
        else if (S.FinishKey.StartsWith(TEXT("trim:r34")))
        {
            const bool Carpet = S.FinishKey.EndsWith(TEXT("carpet"));
            const bool Cloth = S.FinishKey.EndsWith(TEXT("suede")) || S.FinishKey.EndsWith(TEXT("headliner"));
            Material.SetScalarParameterValue(TEXT("Grain"),Carpet ? .8f : .12f);
            Material.SetScalarParameterValue(TEXT("Specular"),Carpet || Cloth ? .1f : .2f);
            // Depth in cm of the moulded leather pebble.
            Material.SetScalarParameterValue(TEXT("Bump"),Carpet ? .08f : Cloth ? .012f : .028f);
        }
        if (S.FinishKey==TEXT("trim:sidewall") || S.FinishKey==TEXT("trim:cockpit"))
        {
            Material.SetScalarParameterValue(TEXT("Grain"),.18f);
            Material.SetScalarParameterValue(TEXT("Bump"),.02f);
            Material.SetScalarParameterValue(TEXT("Specular"),.3f);
        }
        if (Woven(S.FinishKey))
        {
            // Light held in the fibres at the edge of sight: how strong it is, and how coarse the cloth. Its colour is a paler shade of the cloth.
            struct FCloth { const TCHAR* Finish; float Sheen, Fuzz, Weave; };
            static const FCloth Cloths[] = {{TEXT("trim:r34suede"),.35f,1.7f,.11f},{TEXT("trim:r34headliner"),.3f,1.2f,.09f},{TEXT("trim:r34carpet"),.35f,1.6f,.28f},
                {TEXT("trim:r34mat"),.3f,1.6f,.24f},{TEXT("trim:carpet"),.35f,1.5f,.28f},{TEXT("trim:seat"),.4f,1.6f,.13f},{TEXT("trim:sheepskin"),.6f,1.1f,.5f},{TEXT("trim:glareshield"),.1f,1.f,.09f}};
            for (const FCloth& Cloth : Cloths)
                if (S.FinishKey==Cloth.Finish)
                {
                    Material.SetScalarParameterValue(TEXT("Sheen"),Cloth.Sheen);
                    Material.SetScalarParameterValue(TEXT("Weave"),Cloth.Weave);
                    Material.SetVectorParameterValue(TEXT("Fuzz"),FLinearColor(S.Tint.R*Cloth.Fuzz,S.Tint.G*Cloth.Fuzz,S.Tint.B*Cloth.Fuzz)+FLinearColor(.004f,.004f,.004f,0));
                }
        }
        if (S.FinishKey==TEXT("trim:sheepskin"))
        {
            // Curly pile: a deep, matte grain.
            Material.SetScalarParameterValue(TEXT("Bump"),.55f);
            Material.SetScalarParameterValue(TEXT("Specular"),.08f);
        }
        Material.SetScalarParameterValue(TEXT("Rough"),S.Roughness);
        if (S.Density>0) Material.SetScalarParameterValue(TEXT("Density"),S.Density);
        else if (!S.Grain) Material.SetScalarParameterValue(TEXT("Glow"),S.Glow);
    }
}

FString FVehicleArt::MeshPath(FName Layer,int32 Sort) const
{
    const FString Name = TEXT("SM_")+Model+TEXT("_")+Layer.ToString()+(Sort==Glass ? TEXT("_Glass") : Sort==Brushed ? TEXT("_Brushed") : TEXT(""));
    return BakeFolder+Name+TEXT(".")+Name;
}

bool FVehicleArt::Glassy(const UMeshComponent& Mesh) { return Mesh.GetNumMaterials()>0 && Mesh.GetMaterial(0) && IsTranslucentBlendMode(*Mesh.GetMaterial(0)); }

TArray<UMeshComponent*> FVehicleArt::MountRigid(FName Layer,USceneComponent* Parent,FVector Position,FRotator Rotation,
    FFinishes* OutMaterials,const UMeshComponent* Like) const
{
    TArray<UMeshComponent*> Made;
    if (!Baked) return Made;
    TArray<const FSurface*> Sorted[Kinds];
    for (const auto& S : Surfaces) if (S.Layer==Layer) Sorted[Kind(S)].Add(&S);
    UStaticMesh* Shapes[Kinds] = {};
    for (int32 K=0; K<Kinds; ++K)
        if (Sorted[K].Num())
        {
            Shapes[K] = LoadObject<UStaticMesh>(nullptr,*MeshPath(Layer,K));
            if (!Shapes[K] || Shapes[K]->GetStaticMaterials().Num()!=Sorted[K].Num()) return Made;
        }
    UStaticMeshComponent* Parts[Kinds] = {};
    for (int32 K=0; K<Kinds; ++K)
    {
        if (!Shapes[K]) continue;
        auto* Part = NewObject<UStaticMeshComponent>(Parent->GetOwner(),MakeUniqueObjectName(Parent->GetOwner(),UStaticMeshComponent::StaticClass(),Layer));
        // The others ride on the first part of the layer.
        if (Made.Num()) Part->SetupAttachment(Made[0]);
        else
        {
            Part->SetupAttachment(Parent);
            Part->SetRelativeLocationAndRotation(Position,Rotation);
        }
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetStaticMesh(Shapes[K]);
        Part->bAffectDistanceFieldLighting = K==Solid;
        Parts[K] = Part;
        Made.Add(Part);
    }
    const bool Outside = Rained(Layer);
    int32 Next[Kinds] = {}, Section = 0;
    for (const auto& S : Surfaces)
    {
        if (S.Layer!=Layer) continue;
        const int32 K = Kind(S), Slot = Next[K]++;
        if (Like) Parts[K]->SetMaterial(Slot,Like->GetMaterial(Section));
        else if (auto* Material = UMaterialInstanceDynamic::Create(Family(S),Parts[K]))
        {
            Parts[K]->SetMaterial(Slot,Material);
            Dress(S,*Material,Outside);
            if (OutMaterials) OutMaterials->Emplace(FName(*S.FinishKey),Material);
        }
        ++Section;
    }
    for (auto* Part : Parts) if (Part) Part->RegisterComponent();
    return Made;
}

UMeshComponent* FVehicleArt::Mount(FName Layer,USceneComponent* Parent,FVector Position,FRotator Rotation,FFinishes* OutMaterials) const
{
    const auto Made = MountRigid(Layer,Parent,Position,Rotation,OutMaterials,nullptr);
    return Made.Num() ? Made[0] : MountSoft(Layer,Parent,Position,Rotation,OutMaterials);
}

UProceduralMeshComponent* FVehicleArt::MountSoft(FName Layer,USceneComponent* Parent,FVector Position,FRotator Rotation,
    FFinishes* OutMaterials,TArray<UMeshComponent*>* Rigid) const
{
    auto* Mesh = NewObject<UProceduralMeshComponent>(Parent->GetOwner(),MakeUniqueObjectName(
        Parent->GetOwner(),UProceduralMeshComponent::StaticClass(),Layer));
    Mesh->SetupAttachment(Parent);
    Mesh->SetRelativeLocationAndRotation(Position,Rotation);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->RegisterComponent();
    const bool Outside = Rained(Layer);
    int Section = 0;
    for (const auto& S : Surfaces)
    {
        if (S.Layer!=Layer) continue;
        static const TArray<FVector2D> NoUVs;
        Mesh->CreateMeshSection(Section,S.Positions,S.Indices,S.Normals,
            S.UVs.Num()==S.Positions.Num() ? S.UVs : NoUVs,{},Tangents(S),false);
        if (auto* Material = Mesh->CreateDynamicMaterialInstance(Section,Family(S)))
        {
            if (OutMaterials) OutMaterials->Emplace(FName(*S.FinishKey),Material);
            Dress(S,*Material,Outside);
        }
        ++Section;
    }
    ensureMsgf(Section>0,TEXT("Missing vehicle layer %s"),*Layer.ToString());
    if (Rigid)
    {
        *Rigid = MountRigid(Layer,Parent,Position,Rotation,nullptr,Mesh);
        if (Rigid->Num()) Mesh->SetVisibility(false);
    }
    return Mesh;
}

#if WITH_EDITOR
TMap<const FVehicleArt::FSurface*,TArray<FColor>> FVehicleArt::Occlusion() const
{
    using namespace UE::Geometry;
    TMap<const FSurface*,TArray<FColor>> Shade;
    if (Model==TEXT("Cathedral")) return Shade;
    // Layers that stand still together shade each other. The rest move, and only shade themselves.
    static const TArray<TSet<FName>> Still = {{TEXT("Body"),TEXT("Coachwork")},{TEXT("Body"),TEXT("Wing"),TEXT("Windshield"),TEXT("WheelsUp")}};
    const int32 Which = Model==TEXT("Airliner");
    TSet<FName> Layers;
    for (const auto& S : Surfaces) Layers.Add(S.Layer);
    TArray<TSet<FName>> Groups;
    for (const FName Layer : Layers) if (!Still[Which].Contains(Layer)) Groups.Add({Layer});
    Groups.Add(Still[Which]);
    // Directions spread evenly over the half sphere, thicker towards the middle as light counts there.
    constexpr int32 Rays = 40;
    FVector Fan[Rays];
    for (int32 I=0; I<Rays; ++I)
    {
        const double R = FMath::Sqrt((I+.5)/Rays), A = I*2.399963;
        Fan[I] = FVector(R*FMath::Cos(A),R*FMath::Sin(A),FMath::Sqrt(FMath::Max(0.,1-R*R)));
    }
    for (const auto& Group : Groups)
    {
        const bool Within = Which==0 || !Group.Contains(TEXT("Body"));
        const double Reach = Within ? 24 : 70;
        TArray<FVector3d> Points;
        TArray<FIndex3i> Faces;
        TArray<const FSurface*> Mine;
        for (const auto& S : Surfaces)
        {
            if (!Group.Contains(S.Layer) || Clear(S)) continue;
            Mine.Add(&S);
            const int32 Base = Points.Num();
            Points.Append(S.Positions);
            for (int32 I=0; I<S.Indices.Num(); I+=3)
            {
                const FIndex3i T(Base+S.Indices[I],Base+S.Indices[I+1],Base+S.Indices[I+2]);
                if (FVector::CrossProduct(Points[T.B]-Points[T.A],Points[T.C]-Points[T.A]).SizeSquared()>1e-10) Faces.Add(T);
            }
        }
        if (Faces.IsEmpty()) continue;
        TTriangleMeshAdapter<double> Shape;
        Shape.IsTriangle = [&](int32 I) { return Faces.IsValidIndex(I); };
        Shape.IsVertex = [&](int32 I) { return Points.IsValidIndex(I); };
        Shape.MaxTriangleID = Shape.TriangleCount = [&] { return Faces.Num(); };
        Shape.MaxVertexID = Shape.VertexCount = [&] { return Points.Num(); };
        Shape.GetChangeStamp = [] { return uint64(1); };
        Shape.GetTriangle = [&](int32 I) { return Faces[I]; };
        Shape.GetVertex = [&](int32 I) { return Points[I]; };
        const TMeshAABBTree3<TTriangleMeshAdapter<double>> Tree(&Shape,true);
        for (const FSurface* S : Mine)
        {
            auto& Colours = Shade.Add(S);
            Colours.SetNumUninitialized(S->Positions.Num());
            ParallelFor(S->Positions.Num(),[&](int32 I)
            {
                const FVector N = S->Normals[I].GetSafeNormal(UE_SMALL_NUMBER,FVector::UpVector);
                FVector U, V;
                N.FindBestAxisVectors(U,V);
                // Each point turns the fan its own way, so that no pattern repeats.
                const double Turn = FMath::Frac(FMath::Sin(S->Positions[I].Dot(FVector(12.9898,78.233,37.719)))*43758.5453)*UE_TWO_PI;
                const FVector X = U*FMath::Cos(Turn)+V*FMath::Sin(Turn), Y = N.Cross(X);
                double Open = 0;
                FVector Way = N*.001;
                for (const FVector& F : Fan)
                {
                    const FVector D = X*F.X+Y*F.Y+N*F.Z;
                    IMeshSpatial::FQueryOptions Near;
                    Near.MaxDistance = Reach;
                    double T = Reach;
                    int32 Hit = INDEX_NONE;
                    const bool Shut = Tree.FindNearestHitTriangle(FRay3d(S->Positions[I]+N*.12+D*.02,D),T,Hit,Near) && T<Reach;
                    const double Lit = Shut ? FMath::Pow(T/Reach,.7) : 1;
                    Open += Lit/Rays;
                    Way += D*Lit;
                }
                Way.Normalize();
                // The way the light comes in, folded into a square. (1,1) is kept for meshes without any of this.
                FVector2D Oct = FVector2D(Way.X,Way.Y)/(FMath::Abs(Way.X)+FMath::Abs(Way.Y)+FMath::Abs(Way.Z));
                if (Way.Z<0) Oct = FVector2D((1-FMath::Abs(Oct.Y))*(Oct.X<0 ? -1 : 1),(1-FMath::Abs(Oct.X))*(Oct.Y<0 ? -1 : 1));
                auto Byte = [](double A,int32 Most) { return uint8(FMath::Clamp(FMath::RoundToInt32(A*255),0,Most)); };
                // Skins that lie on one another see nothing; leave them some light.
                Colours[I] = FColor(255,Byte(FMath::Max(Open,.12),255),Byte(Oct.X*.5+.5,254),Byte(Oct.Y*.5+.5,254));
            });
        }
    }
    return Shade;
}

bool FVehicleArt::Bake() const
{
    const auto Shade = Occlusion();
    TSet<FName> Layers;
    for (const auto& S : Surfaces) Layers.Add(S.Layer);
    for (const FName Layer : Layers)
        for (int32 Sort=0; Sort<Kinds; ++Sort)
        {
            TArray<const FSurface*> Parts;
            for (const auto& S : Surfaces) if (S.Layer==Layer && Kind(S)==Sort) Parts.Add(&S);
            if (Parts.IsEmpty()) continue;
            const FString Path = MeshPath(Layer,Sort), Package = FPackageName::ObjectPathToPackageName(Path);
            auto* Holder = CreatePackage(*Package);
            Holder->FullyLoad();
            auto* Mesh = FindObject<UStaticMesh>(Holder,*FPackageName::GetShortName(Package));
            if (!Mesh) Mesh = NewObject<UStaticMesh>(Holder,*FPackageName::GetShortName(Package),RF_Public|RF_Standalone);
            Mesh->SetNumSourceModels(1);
            FMeshDescription Shape;
            FStaticMeshAttributes Kit(Shape);
            Kit.Register();
            Kit.GetVertexInstanceUVs().SetNumChannels(1);
            TArray<FStaticMaterial> Slots;
            for (int32 K=0; K<Parts.Num(); ++K)
            {
                const FSurface& S = *Parts[K];
                const FName Slot(*FString::Printf(TEXT("S%02d"),K));
                Slots.Emplace(Family(S),Slot,Slot);
                const FPolygonGroupID Group = Shape.CreatePolygonGroup();
                Kit.GetPolygonGroupMaterialSlotNames()[Group] = Slot;
                const auto Bent = Tangents(S);
                const auto* Shades = Shade.Find(&S);
                TArray<FVertexInstanceID> Corners;
                TMap<FVector3f,FVertexID> Points;
                Corners.Reserve(S.Positions.Num());
                for (int32 I=0; I<S.Positions.Num(); ++I)
                {
                    const FVector3f P(S.Positions[I]);
                    FVertexID* Known = Points.Find(P);
                    if (!Known)
                    {
                        Known = &Points.Add(P,Shape.CreateVertex());
                        Kit.GetVertexPositions()[*Known] = P;
                    }
                    const FVertexInstanceID Corner = Shape.CreateVertexInstance(*Known);
                    const FVector3f N = FVector3f(S.Normals[I]).GetSafeNormal(UE_SMALL_NUMBER,FVector3f::UpVector);
                    FVector3f T(Bent.Num() ? Bent[I].TangentX : FVector::ForwardVector);
                    T = (T-N*(N|T)).GetSafeNormal(1e-4f,FVector3f::ZeroVector);
                    if (T.IsZero()) T = (FVector3f::RightVector-N*N.Y).GetSafeNormal();
                    Kit.GetVertexInstanceNormals()[Corner] = N;
                    Kit.GetVertexInstanceTangents()[Corner] = T;
                    Kit.GetVertexInstanceBinormalSigns()[Corner] = Bent.Num() && Bent[I].bFlipTangentY ? -1.f : 1.f;
                    Kit.GetVertexInstanceColors()[Corner] = Shades ? FVector4f(FLinearColor((*Shades)[I])) : FVector4f(1,1,1,1);
                    Kit.GetVertexInstanceUVs().Set(Corner,0,S.UVs.Num()==S.Positions.Num() ? FVector2f(S.UVs[I]) : FVector2f::ZeroVector);
                    Corners.Add(Corner);
                }
                for (int32 I=0; I<S.Indices.Num(); I+=3)
                {
                    const FVertexInstanceID Triangle[] = {Corners[S.Indices[I]],Corners[S.Indices[I+1]],Corners[S.Indices[I+2]]};
                    const FVertexID A = Shape.GetVertexInstanceVertex(Triangle[0]), B = Shape.GetVertexInstanceVertex(Triangle[1]), C = Shape.GetVertexInstanceVertex(Triangle[2]);
                    if (A!=B && B!=C && C!=A) Shape.CreateTriangle(Group,Triangle);
                }
            }
            Mesh->SetStaticMaterials(Slots);
            auto& Build = Mesh->GetSourceModel(0).BuildSettings;
            Build.bRecomputeNormals = Build.bRecomputeTangents = false;
            Build.bRemoveDegenerates = true;
            Build.bUseFullPrecisionUVs = Build.bUseHighPrecisionTangentBasis = true;
            Build.bGenerateLightmapUVs = false;
            FMeshNaniteSettings Fine = Mesh->GetNaniteSettings();
            // Small parts with fine print on them: Nanite would thin the letters out a metre away.
            static const FName Printed[] = {TEXT("YokeClip"),TEXT("FlapHandle"),TEXT("SpoilerHandle"),TEXT("ThrustLevers"),TEXT("FuelHandleL"),TEXT("FuelHandleR")};
            Fine.bEnabled = Sort==Solid && !MakeArrayView(Printed).Contains(FName(Layer));
            // Gauge lettering and paint reflections need more than the usual detail.
            Fine.PositionPrecision = 6;
            Fine.NormalPrecision = 12;
            Mesh->SetNaniteSettings(Fine);
            *Mesh->CreateMeshDescription(0) = MoveTemp(Shape);
            Mesh->CommitMeshDescription(0);
            Mesh->SetLightMapCoordinateIndex(0);
            Mesh->Build(true);
            Mesh->PostEditChange();
            Holder->MarkPackageDirty();
            FSavePackageArgs Save;
            Save.TopLevelFlags = RF_Public|RF_Standalone;
            if (!UPackage::SavePackage(Holder,Mesh,*FPackageName::LongPackageNameToFilename(Package,FPackageName::GetAssetPackageExtension()),Save)) return false;
            UE_LOG(LogTemp,Display,TEXT("Vehicle mesh %s: %d finishes"),*Package,Slots.Num());
        }
    return FFileHelper::SaveStringToFile(FString::Printf(TEXT("%08x"),Stamp),*StampFile(Model));
}
#endif
