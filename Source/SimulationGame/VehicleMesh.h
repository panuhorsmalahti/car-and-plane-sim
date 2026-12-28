#pragma once
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace VehicleMesh
{
enum EPaint { Blue, Glass, Rubber, Alloy, Red, White, Amber, DarkBlue, Asphalt, Concrete, Water, Yellow, Meadow, Grass, Field, Verge, Wood };
// What a stretch of ground has been through, for the materials of Tools/Art/road_materials.py.
enum EWear { Unworn, Road, LandingStrip, Taxiway, Street, RaceCircuit };
const FLinearColor Palette[] = {
    {0.008f,0.055f,0.53f}, {0.011f,0.024f,0.04f}, {0.007f,0.008f,0.01f},
    {0.27f,0.29f,0.32f}, {0.85f,0.003f,0.003f}, {0.75f,0.81f,0.88f},
    {0.94f,0.18f,0.006f}, {0.004f,0.015f,0.11f},
    {0.046f,0.053f,0.065f}, {0.21f,0.23f,0.25f}, {0.016f,0.132f,0.225f},
    {0.98f,0.63f,0.04f}, {0.32f,0.36f,0.085f},
    {0.082f,0.185f,0.046f}, {0.043f,0.108f,0.037f},
    {0.165f,0.145f,0.118f}, {0.03f,0.06f,0.02f}
};

// One section per finish. All coordinates are centimetres relative to the parent.
struct FPanelMesh
{
    struct FSection
    {
        TArray<FVector> Points, Normals;
        TArray<int32> Indices;
        // Place on the surface, half its size, and its wear; only filled by Lay.
        TArray<FVector2D> At, Half, Wear;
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

    // For markings: where their middle lies on the road, how wide that is in cm, and half its length in metres if it ends.
    struct FOn { double Side = 0, Width = 0, Half = 0; };
    // A level rectangle from A to B that knows its own measures. Along counts on from Start for a road in pieces;
    // whole surfaces give Start < 0 and have ends too.
    void Lay(EPaint Paint,FVector A,FVector B,double Width,EWear Kind,double Start=-1,double Extra=0,FOn On={})
    {
        auto& S = Sections[Paint];
        const FVector Way = B-A, N = (Way^FVector::UpVector).GetSafeNormal()*(Width*.5);
        const double Long = Way.Size()/100, Across = Width/200, Off = On.Side/100;
        const bool Whole = Start<0 && On.Half==0;
        const double From = Whole ? -Long/2 : Start;
        if (S.At.Num()<S.Points.Num())
            for (auto* List : {&S.At,&S.Half,&S.Wear}) List->SetNumZeroed(S.Points.Num());
        const int32 Base = S.Points.Num();
        S.Points.Append({A-N,B-N,B+N,A+N});
        S.Normals.Append({FVector::UpVector,FVector::UpVector,FVector::UpVector,FVector::UpVector});
        S.Indices.Append({Base,Base+2,Base+1,Base,Base+3,Base+2});
        if (((B-A)^(N))[2]<0) for (int32 I=0; I<6; I+=3) Swap(S.Indices.Last(I),S.Indices.Last(I+1));
        S.At.Append({FVector2D(Off-Across,From),FVector2D(Off-Across,From+Long),FVector2D(Off+Across,From+Long),FVector2D(Off+Across,From)});
        for (int32 I=0; I<4; ++I)
        {
            S.Half.Add(FVector2D(On.Width>0 ? On.Width/200 : Across,On.Half>0 ? On.Half : Whole ? Long/2 : 0));
            S.Wear.Add(FVector2D(Kind,Extra));
        }
    }

    // Water in rings from its middle to its shore. Reach gives the metres to the nearest shore, below zero on land.
    void Pool(EPaint Paint,FVector Centre,TFunctionRef<FVector2D(double)> Shore,TFunctionRef<double(FVector2D)> Reach,int32 Sides,int32 Rings)
    {
        auto& S = Sections[Paint];
        const int32 Base = S.Points.Num();
        for (int32 R=0; R<=Rings; ++R)
            for (int32 I=0; I<=Sides; ++I)
            {
                // Rings lie closer together towards the shore, where the depth changes.
                const double Out = 1-FMath::Square(1-double(R)/Rings);
                const FVector2D P = FVector2D(Centre)+(Shore(2*UE_DOUBLE_PI*(I%Sides)/Sides)-FVector2D(Centre))*Out;
                S.Points.Emplace(P.X,P.Y,Centre.Z);
                S.Normals.Add(FVector::UpVector);
                S.At.Add(FVector2D(0,0));
                S.Half.Add(FVector2D(Reach(P),0));
                S.Wear.Add(FVector2D(1,0));
                if (!R || !I) continue;
                const int32 V = Base+R*(Sides+1)+I, U = V-Sides-1;
                S.Indices.Append({U-1,V,V-1,U-1,U,V});
            }
    }

    // An oval of ground; the measure across runs from its middle to its rim.
    void Oval(EPaint Paint,FVector Centre,FVector2D Radius,double Extra)
    {
        auto& S = Sections[Paint];
        constexpr int32 Sides = 40;
        const int32 Base = S.Points.Num();
        const double Rim = Radius.GetMin()/100;
        auto Put = [&](FVector P,double Out)
        {
            S.Points.Add(P);
            S.Normals.Add(FVector::UpVector);
            S.At.Add(FVector2D(Out,0));
            S.Half.Add(FVector2D(Rim,0));
            S.Wear.Add(FVector2D(1,Extra));
        };
        Put(Centre,0);
        for (int32 I=0; I<Sides; ++I)
        {
            const double A = 2*UE_DOUBLE_PI*I/Sides;
            Put(Centre+FVector(Radius.X*FMath::Cos(A),Radius.Y*FMath::Sin(A),0),Rim);
            S.Indices.Append({Base,Base+1+(I+1)%Sides,Base+1+I});
        }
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
            if (S.At.Num())
                for (auto* List : {&S.At,&S.Half,&S.Wear}) List->SetNumZeroed(S.Points.Num());
            Mesh->CreateMeshSection(I,S.Points,S.Indices,S.Normals,S.At,S.Half,S.Wear,{},{},{},false);
            auto* Finish = Mesh->CreateDynamicMaterialInstance(I,Base);
            Finish->SetVectorParameterValue(TEXT("Color"),Palette[I]);
        }
        return Mesh;
    }
};
}
