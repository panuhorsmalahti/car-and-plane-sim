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
    Model = Name;
    if (!FFileHelper::LoadFileToArray(Bytes,*File) || Bytes.Num()<5) return false;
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

UProceduralMeshComponent* FVehicleArt::Mount(FName Layer,USceneComponent* Parent,FVector Position,FRotator Rotation,
    TArray<TPair<FName,UMaterialInstanceDynamic*>>* OutMaterials) const
{
    auto* Mesh = NewObject<UProceduralMeshComponent>(Parent->GetOwner(),MakeUniqueObjectName(
        Parent->GetOwner(),UProceduralMeshComponent::StaticClass(),Layer));
    Mesh->SetupAttachment(Parent);
    Mesh->SetRelativeLocationAndRotation(Position,Rotation);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->RegisterComponent();
    // What rain falls on. The rest is inside the cabin.
    static const TSet<FName> Aloft = {TEXT("Body"),TEXT("Windshield"),TEXT("Rudder"),TEXT("Fan"),TEXT("NoseGear"),TEXT("NoseDoorL"),TEXT("NoseDoorR"),
        TEXT("MainGearL"),TEXT("MainGearR"),TEXT("WheelsUp"),TEXT("WiperL"),TEXT("WiperR"),TEXT("DeckGlass")};
    static const TCHAR* const Wings[] = {TEXT("Flap"),TEXT("Slat"),TEXT("Spoiler"),TEXT("GroundSpoiler"),TEXT("Aileron"),TEXT("Elevator")};
    const FString Part = Layer.ToString();
    bool Outside = Model==TEXT("Airliner") ? Aloft.Contains(Layer) : Model==TEXT("Traffic") || Layer==TEXT("Coachwork");
    if (Model==TEXT("Airliner") && !Part.EndsWith(TEXT("Handle"))) for (const TCHAR* Wing : Wings) Outside |= Part.StartsWith(Wing);
    int Section = 0;
    for (const auto& S : Surfaces)
    {
        if (S.Layer!=Layer) continue;
        // Finish names carry their material family: scr: animated screens,
        // tex: printed or emissive decals, trim: grain-shaded polymer/leather.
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
            S.Density>0 ? TEXT("/Game/Vehicles/M_Window.M_Window") :
            S.Grain ? TEXT("/Game/Vehicles/M_Trim.M_Trim") :
            TEXT("/Game/Vehicles/M_Coachwork.M_Coachwork"));
        if (!Base) UE_LOG(LogTemp,Error,TEXT("Vehicle material missing for finish %s"),*S.FinishKey);
        static const TArray<FVector2D> NoUVs;
        // The cylindrical tread and planar sidewall/rotor UV charts have
        // analytic tangents. Use the exported smooth normals and these
        // tangents so the PBR normal maps rotate with the wheel.
        TArray<FProcMeshTangent> Tangents;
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
        Mesh->CreateMeshSection(Section,S.Positions,S.Indices,S.Normals,
            S.UVs.Num()==S.Positions.Num() ? S.UVs : NoUVs,{},Tangents,false);
        if (auto* Material = Mesh->CreateDynamicMaterialInstance(Section,Base))
        {
            if (OutMaterials) OutMaterials->Emplace(FName(*S.FinishKey),Material);
            if (Outside) Material->SetScalarParameterValue(TEXT("Outside"),1);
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
                        Material->SetTextureParameterValue(FName(*Map.Key),Texture);
                    else
                        UE_LOG(LogTemp,Error,TEXT("Wheel texture missing: %s"),*Path);
                }
                Material->SetScalarParameterValue(TEXT("Metal"),S.Metal);
            }
            else if (bMasonry) Material->SetVectorParameterValue(TEXT("Color"),S.Tint);
            else if (bScreen || bDecal)
            {
                const FString TextureName = S.FinishKey.StartsWith(TEXT("scr:ND_")) ? TEXT("ND") :
                    S.FinishKey.StartsWith(TEXT("scr:PFD_")) ? TEXT("PFD") : S.FinishKey.RightChop(4);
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
            else if (!bMirror)
            {
                Material->SetVectorParameterValue(TEXT("Tint"),S.Tint);
                if (!S.Grain) Material->SetScalarParameterValue(TEXT("Metal"),S.Metal);
                // R34 leather and dash plastics have a much finer grain than the flight deck.
                else if (S.FinishKey.StartsWith(TEXT("trim:r34")))
                {
                    const bool Carpet = S.FinishKey.EndsWith(TEXT("carpet"));
                    const bool Cloth = S.FinishKey.EndsWith(TEXT("suede")) || S.FinishKey.EndsWith(TEXT("headliner"));
                    Material->SetScalarParameterValue(TEXT("Grain"),Carpet ? .8f : .12f);
                    Material->SetScalarParameterValue(TEXT("Specular"),Carpet || Cloth ? .1f : .2f);
                    // Depth in cm of the moulded leather pebble.
                    Material->SetScalarParameterValue(TEXT("Bump"),Carpet ? .08f : Cloth ? .012f : .028f);
                }
                if (S.FinishKey==TEXT("trim:sidewall") || S.FinishKey==TEXT("trim:cockpit"))
                {
                    Material->SetScalarParameterValue(TEXT("Grain"),.18f);
                    Material->SetScalarParameterValue(TEXT("Bump"),.02f);
                    Material->SetScalarParameterValue(TEXT("Specular"),.3f);
                }
                if (S.FinishKey==TEXT("trim:sheepskin"))
                {
                    // Curly pile: a deep, matte grain.
                    Material->SetScalarParameterValue(TEXT("Bump"),.55f);
                    Material->SetScalarParameterValue(TEXT("Specular"),.08f);
                }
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
