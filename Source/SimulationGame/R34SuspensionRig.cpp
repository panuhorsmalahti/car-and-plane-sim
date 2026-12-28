#include "R34SuspensionRig.h"
#include "VehicleArt.h"
#include "Components/MeshComponent.h"

namespace
{
struct FLink { const TCHAR* Name; int32 Axle; FVector Inner, Outer; };
const FLink Links[] = {
#define LINK(Name,Axle,AX,AI,AZ,BX,BI,BZ) {TEXT(#Name),Axle,{AX,AI,AZ},{BX,BI,BZ}},
#include "R34Hardpoints.h"
#undef LINK
};
// Damper eyes, anti-roll bar and half shaft, in the same frame.
struct FAxle { FVector Bottom, Top, BarPivot, BarEnd, DropFoot, Diff, Shaft; };
const FAxle Axles[] = {
    {{2,16,-11},{-1,28,35},{24,30,-6},{7,21,-3},{3,20,-12.5},{0,60,0},{0,8,0}},
    {{-5,16,-12},{-7,23,34},{-27,30,-5},{-9,22,-3},{-5,21,-12.5},{0,60,0},{0,8,0}}};

// Table points have inboard distance in Y. Side is +1 for the right-hand wheels.
FVector Local(FVector P,float Side) { return {P.X,-Side*P.Y,P.Z}; }

void Aim(USceneComponent* Mesh,FVector From,FVector To,float Length,float Spin=0)
{
    if (!Mesh) return;
    const FVector Delta = To-From;
    const FQuat Turn = FRotationMatrix::MakeFromXZ(Delta,FVector::UpVector).ToQuat()
        * FQuat(FVector::ForwardVector,Spin);
    Mesh->SetRelativeTransform(FTransform(Turn,From,FVector(Length>0 ? Delta.Size()/Length : 1.f,1,1)));
}
}

void FR34SuspensionRig::Build(const FVehicleArt& Art,USceneComponent* Chassis,const FVector (&Hubs)[4])
{
    for (int32 I=0; I<4; ++I)
    {
        FCorner& C = Corners[I];
        C.Hub = Hubs[I];
        const int32 Axle = I/2;
        const float Side = I%2 ? 1.f : -1.f;
        const FAxle& A = Axles[Axle];
        auto Part = [&](const TCHAR* Layer,float Length)
        {
            return FPart{Art.Mount(Layer,Chassis),Length};
        };
        for (const FLink& L : Links)
            if (L.Axle==Axle) C.Links.Add(Part(L.Name,FVector::Dist(L.Inner,L.Outer)));
        const float Strut = FVector::Dist(A.Bottom,A.Top);
        C.Damper = Part(Axle ? TEXT("RearDamper") : TEXT("FrontDamper"),0);
        C.Rod = Part(Axle ? TEXT("RearRod") : TEXT("FrontRod"),0);
        C.Coil = Part(Axle ? TEXT("RearCoil") : TEXT("FrontCoil"),Strut*.58f-2.f);
        C.Arb = Part(Axle ? TEXT("RearBarArm") : TEXT("FrontBarArm"),FVector::Dist(A.BarPivot,A.BarEnd));
        C.Drop = Part(TEXT("DropLink"),FVector::Dist(A.BarEnd,A.DropFoot));
        C.Shaft = Part(TEXT("HalfShaft"),FVector::Dist(A.Diff,A.Shaft));
        // The strut's top mount is bolted to the body.
        const FVector Top = Hubs[I]+Local(A.Top,Side);
        Aim(Art.Mount(TEXT("TopMount"),Chassis),Top,Top+Local(A.Top-A.Bottom,Side),0);
        Pose(I,FTransform(Hubs[I]),0,0);
    }
}

void FR34SuspensionRig::Pose(int32 Wheel,const FTransform& Upright,float Travel,float Spin)
{
    FCorner& C = Corners[Wheel];
    const int32 Axle = Wheel/2;
    const float Side = Wheel%2 ? 1.f : -1.f;
    const FAxle& A = Axles[Axle];
    auto Body = [&](FVector P) { return C.Hub+Local(P,Side); };
    auto Knuckle = [&](FVector P) { return Upright.TransformPosition(Local(P,Side)); };
    // A point partway along a lower arm moves in proportion to its distance from the pivot.
    auto OnArm = [&](FVector P) { return Body(P)+FVector(0,0,Travel*FMath::Clamp((38.f-P.Y)/29.f,0.f,1.f)); };

    int32 Index = 0;
    for (const FLink& L : Links)
        if (L.Axle==Axle && C.Links.IsValidIndex(Index))
        {
            const FPart& Part = C.Links[Index++];
            Aim(Part.Mesh.Get(),Body(L.Inner),Knuckle(L.Outer),Part.Length);
        }
    const FVector Bottom = OnArm(A.Bottom), Top = Body(A.Top);
    const FVector Axis = (Top-Bottom).GetSafeNormal();
    Aim(C.Damper.Mesh.Get(),Bottom,Top,0);
    Aim(C.Rod.Mesh.Get(),Top,Bottom,0);
    const float Seat = FVector::Dist(A.Bottom,A.Top)*.42f;
    Aim(C.Coil.Mesh.Get(),Bottom+Axis*Seat,Top-Axis*2.f,C.Coil.Length);
    const FVector End = Body(A.BarEnd)+FVector(0,0,Travel*.6f);
    Aim(C.Arb.Mesh.Get(),Body(A.BarPivot),End,C.Arb.Length);
    Aim(C.Drop.Mesh.Get(),End,OnArm(A.DropFoot),C.Drop.Length);
    Aim(C.Shaft.Mesh.Get(),Body(A.Diff),Knuckle(A.Shaft),C.Shaft.Length,Spin);
}
