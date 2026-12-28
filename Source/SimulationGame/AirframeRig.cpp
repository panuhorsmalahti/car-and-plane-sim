#include "AirframeRig.h"
#include "AirframeHinges.h"
#include "Components/MeshComponent.h"
#include "VehicleArt.h"

void FAirframeRig::Build(const FVehicleArt& Art,USceneComponent* Parent)
{
    using namespace AirframeHinge;
    Surfaces.Reset();
    Wing = Art.Mount(TEXT("Wing"),Parent);
    auto Add = [&](const TCHAR* Name,EKind Kind,double Side,const FVector& Hinge,const FVector& Axis)
    {
        Surfaces.Add({Art.Mount(Name,Parent,Hinge),Kind,Side,Hinge,Axis});
    };
    Add(TEXT("FlapInL"),FlapIn,-1,FlapInL,FlapInLAxis);
    Add(TEXT("FlapInR"),FlapIn,1,FlapInR,FlapInRAxis);
    Add(TEXT("FlapOutL"),FlapOut,-1,FlapOutL,FlapOutLAxis);
    Add(TEXT("FlapOutR"),FlapOut,1,FlapOutR,FlapOutRAxis);
    Add(TEXT("SlatL"),Slat,-1,SlatL,SlatLAxis);
    Add(TEXT("SlatR"),Slat,1,SlatR,SlatRAxis);
    Add(TEXT("SpoilerL"),Spoiler,-1,SpoilerL,SpoilerLAxis);
    Add(TEXT("SpoilerR"),Spoiler,1,SpoilerR,SpoilerRAxis);
    Add(TEXT("GroundSpoilerL"),GroundSpoiler,-1,GroundSpoilerL,GroundSpoilerLAxis);
    Add(TEXT("GroundSpoilerR"),GroundSpoiler,1,GroundSpoilerR,GroundSpoilerRAxis);
    Add(TEXT("AileronL"),Aileron,-1,AileronL,AileronLAxis);
    Add(TEXT("AileronR"),Aileron,1,AileronR,AileronRAxis);
    Add(TEXT("ElevatorL"),Elevator,-1,ElevatorL,ElevatorLAxis);
    Add(TEXT("ElevatorR"),Elevator,1,ElevatorR,ElevatorRAxis);
    Add(TEXT("Rudder"),Rudder,0,AirframeHinge::Rudder,RudderAxis);
}

void FAirframeRig::Parts(TArray<USceneComponent*>& Out) const
{
    if (Wing.IsValid()) Out.Add(Wing.Get());
    for (const FSurface& Part : Surfaces) if (Part.Mesh.IsValid()) Out.Add(Part.Mesh.Get());
}

void FAirframeRig::Flex(const FWingFlex::FLoad& Load,double Seconds)
{
    if (Seconds<=0) Bent.Rest();
    else Bent.Step(Load,Seconds);
    if (FMath::Abs(Bent.Bend[0]-Shown.Bend[0])>.03 || FMath::Abs(Bent.Bend[1]-Shown.Bend[1])>.03) Show();
}

void FAirframeRig::Show()
{
    Shown = Bent;
    // Each part has to know where on the wing it sits and, as it turns on its hinge, which way is up.
    auto Tell = [&](UMeshComponent& Mesh,double Hinge,const FVector& Up)
    {
        const FVector4 Where(Bent.Bend[0],Bent.Bend[1],Hinge,Up.X), Rest(Up.Y,Up.Z,0,0);
        auto Set = [&](UMeshComponent& Part) { Part.SetCustomPrimitiveDataVector4(8,Where); Part.SetCustomPrimitiveDataVector4(12,Rest); };
        Set(Mesh);
        for (USceneComponent* Child : Mesh.GetAttachChildren()) if (auto* Part = Cast<UMeshComponent>(Child)) Set(*Part);
    };
    if (Wing.IsValid()) Tell(*Wing,0,FVector::UpVector);
    for (const FSurface& Part : Surfaces)
        if (Part.Mesh.IsValid() && Part.Kind!=Elevator && Part.Kind!=Rudder)
            Tell(*Part.Mesh,Part.Hinge.Y,Part.Mesh->GetRelativeRotation().UnrotateVector(FVector::UpVector));
}

void FAirframeRig::Pose(const FPose& Wanted,double Seconds)
{
    const FPose Old = Now;
    auto Ease = [&](double From,double To,double Rate)
    {
        return Seconds<=0 ? To : FMath::FInterpConstantTo(From,To,Seconds,Rate);
    };
    Now.Flaps = Wanted.Flaps;
    Now.Spoilers = Ease(Now.Spoilers,Wanted.Spoilers,1.6);
    Now.Pitch = Ease(Now.Pitch,Wanted.Pitch,2.6);
    Now.Roll = Ease(Now.Roll,Wanted.Roll,2.6);
    Now.Yaw = Ease(Now.Yaw,Wanted.Yaw,1.8);
    Now.OnGround = Wanted.OnGround;
    const bool Same = Old.Flaps==Now.Flaps && Old.Spoilers==Now.Spoilers && Old.Pitch==Now.Pitch && Old.Roll==Now.Roll
        && Old.Yaw==Now.Yaw && Old.OnGround==Now.OnGround;
    if (Same && Seconds>0) return;

    // Fowler flaps first run aft along their tracks, then turn down.
    const double Run = FMath::Sin(FMath::Min(1.,Now.Flaps*1.9)*HALF_PI), Drop = 38*FMath::Pow(Now.Flaps,1.15);
    const double Lead = FMath::Min(1.,Now.Flaps*5);
    for (const FSurface& Part : Surfaces)
    {
        if (!Part.Mesh.IsValid()) continue;
        // Degrees that the trailing edge moves down, or to the left for the rudder.
        double Down = 0;
        FVector Slide = FVector::ZeroVector;
        switch (Part.Kind)
        {
        case FlapIn: Down = Drop; Slide = FVector(-72*Run,0,-9*Run-10*Now.Flaps); break;
        case FlapOut: Down = Drop; Slide = FVector(-48*Run,0,-6*Run-7*Now.Flaps); break;
        case Slat: Down = -20*Lead; Slide = FVector(20*Lead,0,-9*Lead); break;
        // Spoilers help the aileron on the falling wing and all stand up as speed brakes.
        case Spoiler: Down = -FMath::Clamp(38*Now.Spoilers+24*FMath::Max(0.,Part.Side*Now.Roll-.12),0.,42.); break;
        case GroundSpoiler: Down = Now.OnGround ? -52*Now.Spoilers : 0; break;
        case Aileron: Down = -Part.Side*Now.Roll*18; break;
        case Elevator: Down = -Now.Pitch*20; break;
        case Rudder: Down = -Now.Yaw*22; break;
        }
        // A positive turn about an axis pointing right lifts the trailing edge.
        const double Sign = Part.Kind==Rudder ? 1 : Part.Axis.Y>0 ? -1 : 1;
        Part.Mesh->SetRelativeLocationAndRotation(Part.Hinge+Slide,FQuat(Part.Axis,FMath::DegreesToRadians(Sign*Down)));
    }
    Show();
}
