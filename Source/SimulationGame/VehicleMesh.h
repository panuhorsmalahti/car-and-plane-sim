#pragma once
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace VehicleMesh
{
enum EPaint { Blue, Glass, Rubber, Alloy, Red, White, Amber, DarkBlue, Asphalt, Concrete, Water, Yellow, Meadow, Grass, Field };
const FLinearColor Palette[] = {
    {0.008f,0.055f,0.53f}, {0.011f,0.024f,0.04f}, {0.007f,0.008f,0.01f},
    {0.27f,0.29f,0.32f}, {0.85f,0.003f,0.003f}, {0.75f,0.81f,0.88f},
    {0.94f,0.18f,0.006f}, {0.004f,0.015f,0.11f},
    {0.046f,0.053f,0.065f}, {0.21f,0.23f,0.25f}, {0.016f,0.132f,0.225f},
    {0.98f,0.63f,0.04f}, {0.32f,0.36f,0.085f},
    {0.082f,0.185f,0.046f}, {0.043f,0.108f,0.037f}
};

// One section per finish. All coordinates are centimetres relative to the parent.
struct FPanelMesh
{
    struct FSection
    {
        TArray<FVector> Points, Normals;
        TArray<int32> Indices;
    };
    FSection Sections[UE_ARRAY_COUNT(Palette)];

    void Quad(EPaint Paint, FVector A, FVector B, FVector C, FVector D, FVector Out)
    {
        auto& S = Sections[Paint];
        FVector Normal = ((B-A) ^ (C-A)).GetSafeNormal();
        if ((Normal | Out) < 0)
        {
            Normal *= -1;
            Swap(B,D);
        }
        int Base = S.Points.Num();
        S.Points.Append({A,B,C,D});
        S.Normals.Append({Normal,Normal,Normal,Normal});
        S.Indices.Append({Base,Base+2,Base+1,Base,Base+3,Base+2});
    }

    void Box(EPaint Paint, FVector Center, FVector Size, FRotator Rotation = FRotator::ZeroRotator)
    {
        FVector Half[] = {Rotation.RotateVector({Size.X/2,0,0}),
                          Rotation.RotateVector({0,Size.Y/2,0}),
                          Rotation.RotateVector({0,0,Size.Z/2})};
        for (int I=0; I<3; ++I)
        {
            FVector U = Half[(I+1)%3], V = Half[(I+2)%3];
            for (double Sign : {-1.,1.})
            {
                FVector N = Half[I]*Sign;
                FVector P = Center+N;
                Quad(Paint,P-U-V,P+U-V,P+U+V,P-U+V,N);
            }
        }
    }

    void Disc(EPaint Paint, FVector Center, FVector Axis, double Radius, double Width)
    {
        const FVector H = Axis * (Width/2);
        const FVector U = FVector::UpVector * Radius;
        const FVector V = U ^ Axis;
        FVector A = U;
        for (int I=1; I<=36; ++I)
        {
            const double T = I * UE_DOUBLE_PI / 18;
            FVector B = U*FMath::Cos(T) + V*FMath::Sin(T);
            Quad(Paint,Center+A-H,Center+B-H,Center+B+H,Center+A+H,A+B);
            for (double Sign : {-1.,1.})
            {
                FVector P = Center+Sign*H;
                Quad(Paint,P,P+A,P+B,P,Sign*H);
            }
            A = B;
        }
    }

    UProceduralMeshComponent* Attach(USceneComponent* Parent, FVector Offset, UMaterialInterface* Base)
    {
        auto* Mesh = NewObject<UProceduralMeshComponent>(Parent->GetOwner());
        Mesh->SetupAttachment(Parent);
        Mesh->SetRelativeLocation(Offset);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->RegisterComponent();
        for (int I=0; I<UE_ARRAY_COUNT(Palette); ++I)
        {
            auto& S = Sections[I];
            if (S.Points.IsEmpty()) continue;
            Mesh->CreateMeshSection(I,S.Points,S.Indices,S.Normals,{}, {}, {},false);
            auto* Finish = Mesh->CreateDynamicMaterialInstance(I,Base);
            Finish->SetVectorParameterValue(TEXT("Color"),Palette[I]);
        }
        return Mesh;
    }
};
}
