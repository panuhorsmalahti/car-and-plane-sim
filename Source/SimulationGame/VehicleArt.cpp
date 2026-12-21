#include "VehicleArt.h"
#include "Engine/Texture2D.h"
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
    if ((Version!=1 && Version!=2) || Count<1 || Count>256) return false;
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

UProceduralMeshComponent* FVehicleArt::Mount(FName Layer,USceneComponent* Parent,FVector Position,FRotator Rotation,
    TArray<TPair<FName,UMaterialInstanceDynamic*>>* OutMaterials) const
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
        // Finish names carry their material family: scr: animated screens,
        // tex: printed or emissive decals, trim: grain-shaded polymer/leather.
        const bool bScreen = S.FinishKey.StartsWith(TEXT("scr:"));
        const bool bDecal = S.FinishKey.StartsWith(TEXT("tex:"));
        auto* Base = LoadObject<UMaterialInterface>(nullptr,
            bScreen ? TEXT("/Game/Vehicles/M_Screen.M_Screen") :
            bDecal ? TEXT("/Game/Vehicles/M_Decal.M_Decal") :
            S.Density>0 ? TEXT("/Game/Vehicles/M_Window.M_Window") :
            S.Grain ? TEXT("/Game/Vehicles/M_Trim.M_Trim") :
            TEXT("/Game/Vehicles/M_Coachwork.M_Coachwork"));
        if (!Base) UE_LOG(LogTemp,Error,TEXT("Vehicle material missing for finish %s"),*S.FinishKey);
        static const TArray<FVector2D> NoUVs;
        Mesh->CreateMeshSection(Section,S.Positions,S.Indices,S.Normals,
            S.UVs.Num()==S.Positions.Num() ? S.UVs : NoUVs,{},{},false);
        if (auto* Material = Mesh->CreateDynamicMaterialInstance(Section,Base))
        {
            if (OutMaterials) OutMaterials->Emplace(FName(*S.FinishKey),Material);
            if (bScreen || bDecal)
            {
                const FString TextureName = S.FinishKey.RightChop(4);
                const FString TexturePath = FString::Printf(TEXT("/Game/Vehicles/Textures/T_%s.T_%s"),*TextureName,*TextureName);
                if (auto* Texture = LoadObject<UTexture2D>(nullptr,*TexturePath))
                    Material->SetTextureParameterValue(TEXT("Surface"),Texture);
                else
                    UE_LOG(LogTemp,Error,TEXT("Flight deck texture missing: %s"),*TexturePath);
                Material->SetVectorParameterValue(TEXT("Tint"),S.Tint);
                Material->SetScalarParameterValue(TEXT("Rough"),S.Roughness);
                Material->SetScalarParameterValue(TEXT("Metal"),S.Metal);
                Material->SetScalarParameterValue(TEXT("Glow"),S.Glow);
                if (bScreen)
                {
                    Material->SetScalarParameterValue(TEXT("Gain"),S.Glow>0 ? S.Glow : 1.6f);
                    Material->SetScalarParameterValue(TEXT("Power"),1.f);
                }
            }
            else
            {
                Material->SetVectorParameterValue(TEXT("Tint"),S.Tint);
                if (!S.Grain) Material->SetScalarParameterValue(TEXT("Metal"),S.Metal);
                Material->SetScalarParameterValue(TEXT("Rough"),S.Roughness);
                if (S.Density>0) Material->SetScalarParameterValue(TEXT("Density"),S.Density);
                else if (!S.Grain) Material->SetScalarParameterValue(TEXT("Glow"),S.Glow);
            }
        }
        ++Section;
    }
    ensureMsgf(Section>0,TEXT("Missing vehicle layer %s"),*Layer.ToString());
    return Mesh;
}
