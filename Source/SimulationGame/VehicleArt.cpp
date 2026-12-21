#include "VehicleArt.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/MemoryReader.h"

bool FVehicleArt::Read(const FString& Name)
{
    const FString File = FPaths::ProjectContentDir()/TEXT("Vehicles")/(Name+TEXT(".vmesh"));
    TArray<uint8> Bytes, Payload;
    if (!FFileHelper::LoadFileToArray(Bytes,*File) || Bytes.Num()<5) return false;
    int32 Size = 0;
    FMemory::Memcpy(&Size,Bytes.GetData(),4);
    if (Size<8 || Size>128*1024*1024) return false;
    Payload.SetNumUninitialized(Size);
    if (!FCompression::UncompressMemory(NAME_Zlib,Payload.GetData(),Size,Bytes.GetData()+4,Bytes.Num()-4)) return false;
    FMemoryReader Reader(Payload);
    int32 Version=0,Count=0;
    Reader << Version << Count;
    if (Version!=1 || Count<1 || Count>256) return false;
    for (int32 I=0; I<Count; ++I)
    {
        if (Reader.TotalSize()-Reader.Tell()<84) return false;
        ANSICHAR Part[25]{}, Finish[25]{};
        Reader.Serialize(Part,24);
        Reader.Serialize(Finish,24);
        FSurface& S = Surfaces.AddDefaulted_GetRef();
        S.Layer = FName(ANSI_TO_TCHAR(Part));
        const FName FinishName(ANSI_TO_TCHAR(Finish));
        S.Grain = FinishName==TEXT("leather") || FinishName==TEXT("suede") ||
            FinishName==TEXT("rubber") || FinishName==TEXT("panel") || FinishName==TEXT("grey");
        S.Tint.A = 1;
        int32 Points=0,Indices=0;
        Reader << S.Tint.R << S.Tint.G << S.Tint.B << S.Metal << S.Roughness << S.Glow << S.Density << Points << Indices;
        if (Points<3 || Indices<3 || Indices%3 || Points*24LL+Indices*4LL>Reader.TotalSize()-Reader.Tell()) return false;
        S.Positions.Reserve(Points);
        S.Normals.Reserve(Points);
        for (int32 J=0; J<Points; ++J)
        {
            float P[6];
            Reader.Serialize(P,sizeof(P));
            S.Positions.Emplace(P[0],P[1],P[2]);
            S.Normals.Emplace(P[3],P[4],P[5]);
        }
        S.Indices.SetNumUninitialized(Indices);
        Reader.Serialize(S.Indices.GetData(),Indices*4);
        for (int32 Index : S.Indices) if (Index<0 || Index>=Points) return false;
    }
    return !Reader.IsError() && Reader.AtEnd();
}

UProceduralMeshComponent* FVehicleArt::Mount(FName Layer,USceneComponent* Parent,FVector Position,FRotator Rotation) const
{
    auto* Mesh = NewObject<UProceduralMeshComponent>(Parent->GetOwner(),MakeUniqueObjectName(
        Parent->GetOwner(),UProceduralMeshComponent::StaticClass(),Layer));
    Mesh->SetupAttachment(Parent);
    Mesh->SetRelativeLocationAndRotation(Position,Rotation);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->RegisterComponent();
    int Section = 0;
    for (const auto& S : Surfaces)
    {
        if (S.Layer!=Layer) continue;
        auto* Base = LoadObject<UMaterialInterface>(nullptr,S.Density>0 ?
            TEXT("/Game/Vehicles/M_Window.M_Window") : S.Grain ? TEXT("/Game/Vehicles/M_Trim.M_Trim") :
            TEXT("/Game/Vehicles/M_Coachwork.M_Coachwork"));
        Mesh->CreateMeshSection(Section,S.Positions,S.Indices,S.Normals,{},{},{},false);
        if (auto* Material = Mesh->CreateDynamicMaterialInstance(Section,Base))
        {
            Material->SetVectorParameterValue(TEXT("Tint"),S.Tint);
            if (!S.Grain) Material->SetScalarParameterValue(TEXT("Metal"),S.Metal);
            Material->SetScalarParameterValue(TEXT("Rough"),S.Roughness);
            if (S.Density>0) Material->SetScalarParameterValue(TEXT("Density"),S.Density);
            else if (!S.Grain) Material->SetScalarParameterValue(TEXT("Glow"),S.Glow);
        }
        ++Section;
    }
    ensureMsgf(Section>0,TEXT("Missing vehicle layer %s"),*Layer.ToString());
    return Mesh;
}
