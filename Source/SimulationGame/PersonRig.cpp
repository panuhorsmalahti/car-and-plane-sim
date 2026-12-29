#include "PersonRig.h"
#include "SimGameMode.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
    constexpr float Stance = .62f;      // share of a stride a foot is on the ground
    float Ease(float T) { T = FMath::Clamp(T,0.f,1.f); return T*T*(3-2*T); }
    float Ramp(float From,float To,float X) { return Ease((X-From)/(To-From)); }

    // The turn that takes one limb and the axis its joint bends about to another.
    FQuat Carry(const FVector& Limb,const FVector& Hinge,const FVector& NewLimb,const FVector& NewHinge)
    {
        return (FRotationMatrix::MakeFromXY(NewLimb,NewHinge).ToQuat()*FRotationMatrix::MakeFromXY(Limb,Hinge).ToQuat().Inverse()).GetNormalized();
    }
}

UPersonRig::UPersonRig(const FObjectInitializer& Init) : Super(Init)
{
    PrimaryComponentTick.bCanEverTick = true;
    for (int32& I : Index) I = INDEX_NONE;
}

const TArray<FString>& UPersonRig::Names()
{
    static const TArray<FString> All = {TEXT("Aino"),TEXT("Eero"),TEXT("Leena"),TEXT("Jukka"),TEXT("Samuel"),TEXT("Mei"),TEXT("Veikko")};
    return All;
}

bool UPersonRig::Dress(const FString& Name,float InSeed)
{
    auto* Shape = LoadObject<USkeletalMesh>(nullptr,*FString::Printf(TEXT("/Game/People/SK_%s.SK_%s"),*Name,*Name));
    if (!Shape) return false;
    Seed = InSeed;
    SetSkinnedAssetAndUpdate(Shape);
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetUsingAbsoluteLocation(true);
    SetUsingAbsoluteRotation(true);
    const FReferenceSkeleton& Bones = Shape->GetRefSkeleton();
    const int32 Count = Bones.GetNum();
    Rest.SetNum(Count);
    Parent.SetNum(Count);
    Curl.Init(0,Count);
    CurlAxis.Init(FVector::ZeroVector,Count);
    Turn.Init(FQuat::Identity,Count);
    At.SetNum(Count);
    for (int32 B=0; B<Count; ++B)
    {
        Parent[B] = Bones.GetParentIndex(B);
        Rest[B] = Parent[B]>=0 ? Bones.GetRefBonePose()[B]*Rest[Parent[B]] : Bones.GetRefBonePose()[B];
    }
    const TCHAR* Wanted[Known] = {TEXT("Root"),TEXT("pelvis"),TEXT("spine_01"),TEXT("spine_02"),TEXT("spine_03"),TEXT("neck_01"),TEXT("head"),
        TEXT("thigh_l"),TEXT("calf_l"),TEXT("foot_l"),TEXT("ball_l"),TEXT("thigh_r"),TEXT("calf_r"),TEXT("foot_r"),TEXT("ball_r"),
        TEXT("upperarm_l"),TEXT("lowerarm_l"),TEXT("hand_l"),TEXT("upperarm_r"),TEXT("lowerarm_r"),TEXT("hand_r")};
    for (int32 K=0; K<Known; ++K)
        if ((Index[K] = Bones.FindBoneIndex(Wanted[K]))==INDEX_NONE) return false;
    // Fingers close about the axis across the knuckles, towards the palm. The palms face down at rest.
    for (int32 Side=0; Side<2; ++Side)
    {
        const FString S = Side ? TEXT("_r") : TEXT("_l");
        auto Spot = [&](const TCHAR* Which) { const int32 I = Bones.FindBoneIndex(*(FString(Which)+S)); return I>=0 ? Rest[I].GetLocation() : FVector::ZeroVector; };
        const FVector Wrist = Spot(TEXT("hand")), Along = (Spot(TEXT("middle_01"))-Wrist).GetSafeNormal();
        FVector Palm = (Spot(TEXT("index_01"))-Wrist).Cross(Spot(TEXT("pinky_01"))-Wrist).GetSafeNormal();
        if (Palm.Z>0) Palm = -Palm;
        for (const TCHAR* Finger : {TEXT("index"),TEXT("middle"),TEXT("ring"),TEXT("pinky"),TEXT("thumb")})
            for (int32 J=1; J<=3; ++J)
                if (const int32 I = Bones.FindBoneIndex(*FString::Printf(TEXT("%s_0%d%s"),Finger,J,*S)); I>=0)
                {
                    Curl[I] = Finger==FString(TEXT("thumb")) ? 4 : J;
                    CurlAxis[I] = Along.Cross(Palm).GetSafeNormal();
                }
    }
    const FBoxSphereBounds Size = Shape->GetBounds();
    Sole = Size.Origin.Z-Size.BoxExtent.Z;
    Height = Size.BoxExtent.Z*2;
    if (auto* Shade = LoadObject<UStaticMesh>(nullptr,TEXT("/Game/People/SM_Umbrella.SM_Umbrella")))
    {
        Umbrella = NewObject<UStaticMeshComponent>(GetOwner());
        Umbrella->SetupAttachment(this);
        Umbrella->SetStaticMesh(Shade);
        Umbrella->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Umbrella->SetVisibility(false);
        Umbrella->RegisterComponent();
        const FLinearColor Cloths[] = {{.012f,.013f,.016f},{.16f,.012f,.016f},{.014f,.035f,.10f},{.045f,.05f,.055f}};
        if (auto* Look = Umbrella->CreateDynamicMaterialInstance(0)) Look->SetVectorParameterValue(TEXT("Tint"),Cloths[int32(Seed*7)%4]);
        if (auto* Look = Umbrella->CreateDynamicMaterialInstance(1)) Look->SetVectorParameterValue(TEXT("Tint"),FLinearColor(.03f,.03f,.032f));
    }
    Placed = false;
    return true;
}

// The visible ground under a foot.
float UPersonRig::Feel(const FVector& Where) const
{
    FHitResult Hit;
    FCollisionQueryParams Skip(SCENE_QUERY_STAT(Footing),true,GetOwner());
    if (!GetWorld()->LineTraceSingleByObjectType(Hit,FVector(Where.X,Where.Y,Ground+55),FVector(Where.X,Where.Y,Ground-60),FCollisionObjectQueryParams(ECC_WorldStatic),Skip))
        return Ground;
    const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
    // Streets and paths are drawn a little above the flat ground that carries things.
    return Hit.ImpactPoint.Z+(FMath::Abs(Hit.ImpactPoint.Z)<.3 && Game && Game->Map.Firm(FVector2D(Hit.ImpactPoint)) ? 1.2f : 0.f);
}

void UPersonRig::Stride(float Dt,const FVector& Place,const FVector& Ahead,float Speed)
{
    // Faster means longer steps as well as quicker ones.
    const float Long = 137*Height/175*FMath::Pow(FMath::Max(Speed,55.f)/135,.45f);
    if (Walking<=0)
    {
        // Off on the foot that is further back.
        const bool Left = ((Feet[0].Plant-Feet[1].Plant)|Ahead)<0;
        Cycle = Left ? Stance : Stance-.5f;
        for (FFoot& F : Feet) F.Swinging = false;
    }
    Cycle = FMath::Frac(Cycle+Speed*Dt/Long);
    const FVector Right(-Ahead.Y,Ahead.X,0);
    for (int32 I=0; I<2; ++I)
    {
        FFoot& F = Feet[I];
        const float U = FMath::Frac(Cycle+I*.5f);
        float Pitch = 0;
        if (U<Stance)
        {
            if (F.Swinging) { F.Swinging = false; F.Plant = F.Now; F.Plant.Z = Feel(F.Plant); ++Steps; }
            F.Now = F.Plant;
            // Heel first, then flat, then over the ball of the foot.
            Pitch = U<.08f ? 17*(1-U/.08f) : -54*FMath::Pow(FMath::Clamp((U-.27f)/(Stance-.27f),0.f,1.f),1.7f);
        }
        else
        {
            if (!F.Swinging) { F.Swinging = true; F.From = F.Plant; F.Step = 0; }
            const float T = (U-Stance)/(1-Stance);
            FVector To = Place+Ahead*(Long*(.268f+(1-Stance)*(1-T))+1.5f)+Right*(I ? 1 : -1)*Height*.036f;
            To.Z = Feel(To);
            F.Now = FMath::Lerp(F.From,To,Ease(T));
            // Clear of a kerb on the way.
            F.Now.Z = FMath::Lerp(F.From.Z,To.Z,Ramp(0,.55f,T))+(3.2f+FMath::Abs(To.Z-F.From.Z)*.5f)*FMath::Sin(PI*T);
            Pitch = T<.18f ? FMath::Lerp(-54.f,-60.f,Ease(T/.18f)) : FMath::Lerp(-60.f,17.f,Ramp(.18f,.88f,T));
        }
        if (F.Swinging) F.Yaw += FRotator::NormalizeAxis(Ahead.Rotation().Yaw-F.Yaw)*(1-FMath::Exp(-14*Dt));
        F.Pitch = FMath::Lerp(F.Pitch,Pitch,1-FMath::Exp(-40*Dt));
    }
}

void UPersonRig::Stand(float Dt,const FVector& Place,const FVector& Ahead)
{
    const FVector Right(-Ahead.Y,Ahead.X,0);
    const float Yaw = Ahead.Rotation().Yaw;
    auto Home = [&](int32 I) { return Place+Right*(I ? 1 : -1)*Height*.052f+Ahead*(I ? -3.f : 3.f); };
    int32 Off = INDEX_NONE;
    for (int32 I=0; I<2; ++I) if (Feet[I].Swinging) Off = I;
    if (Off==INDEX_NONE)
    {
        // One foot at a time, the one that is further from where it should be.
        float Worst = 1;
        for (int32 I=0; I<2; ++I)
            if (const float Bad = FMath::Max(FVector::Dist2D(Feet[I].Plant,Home(I))/9,FMath::Abs(FRotator::NormalizeAxis(Feet[I].Yaw-Yaw))/24); Bad>Worst) { Worst = Bad; Off = I; }
        if (Off!=INDEX_NONE) { FFoot& F = Feet[Off]; F.Swinging = true; F.From = F.Plant; F.Step = 0; }
    }
    for (int32 I=0; I<2; ++I)
    {
        FFoot& F = Feet[I];
        float Pitch = 0;
        if (I==Off && F.Swinging)
        {
            if (F.Step<=0) F.From = F.Now;
            F.Step = FMath::Min(1.f,F.Step+Dt/.42f);
            FVector To = Home(I);
            To.Z = Feel(To);
            F.Now = FMath::Lerp(F.From,To,Ease(F.Step));
            F.Now.Z += 5*FMath::Sin(PI*F.Step);
            F.Yaw += FRotator::NormalizeAxis(Yaw-F.Yaw)*FMath::Min(1.f,Dt*9);
            Pitch = -16*FMath::Sin(PI*F.Step);
            if (F.Step>=1) { F.Swinging = false; F.Plant = To; F.Yaw = Yaw; F.Step = 0; ++Steps; }
        }
        else
        {
            if (F.Swinging) { F.Swinging = false; F.Plant = F.Now; F.Plant.Z = Feel(F.Plant); }
            F.Now = F.Plant;
        }
        F.Pitch = FMath::Lerp(F.Pitch,Pitch,1-FMath::Exp(-14*Dt));
    }
}

void UPersonRig::Advance(float Dt,const FVector& Place,const FVector& Way,float Speed,bool Rain)
{
    if (Rest.IsEmpty() || Dt<=0) return;
    const float Wanted = Way.Rotation().Yaw;
    if (!Placed)
    {
        Placed = true;
        Turned = Wanted;
        Ground = Place.Z;
        Ground = Feel(Place);
        const FVector Right = FRotator(0,Turned+90,0).Vector();
        for (int32 I=0; I<2; ++I)
        {
            Feet[I].Plant = FVector(Place.X,Place.Y,Ground)+Right*(I ? 1 : -1)*Height*.05f;
            Feet[I].Now = Feet[I].Plant;
            Feet[I].Yaw = Turned;
        }
    }
    Clock += Dt;
    const float Off = FRotator::NormalizeAxis(Wanted-Turned);
    // Round towards the same side every time, at an even pace that eases out.
    Turned += FMath::Clamp((FMath::Abs(Off)>179 ? 180 : Off)*4.f,-165.f,165.f)*Dt;
    const FVector Ahead = FRotator(0,Turned,0).Vector();
    const bool Going = Speed>14;
    if (Going) Stride(Dt,Place,Ahead,Speed); else Stand(Dt,Place,Ahead);
    Walking = Going ? FMath::Min(1.f,Walking+Dt*3.2f) : FMath::Max(0.f,Walking-Dt*3.6f);
    // The body rides on the mean of the two feet.
    Ground = FMath::FInterpTo(Ground,(Feet[0].Plant.Z+Feet[1].Plant.Z)/2,Dt,7);
    Raised = FMath::FInterpTo(Raised,Rain ? 1.f : 0.f,Dt,3.5f);
    Pose(Dt,Place);
}

void UPersonRig::Pose(float Dt,const FVector& Place)
{
    const FTransform Body(FRotator(0,Turned,0),FVector(Place.X,Place.Y,Ground-Sole));
    SetWorldTransform(Body);
    const float W = Ease(Walking), Two = UE_TWO_PI;
    const float UL = Cycle, Mid = FMath::Cos(Two*(UL-.31f));                    // 1 when the left foot carries, -1 the right
    const float Rise = FMath::Cos(2*Two*(UL-.31f));                              // up over either foot
    const float Idle = FMath::Sin(Clock*.55f+Seed*9), Breath = FMath::Sin(Clock*1.5f+Seed*5);
    const float Reach = FMath::Cos(Two*UL);                                      // 1 when the left foot lands in front
    auto Q = [](double Pitch,double Yaw,double Roll) { return FRotator(Pitch,Yaw,Roll).Quaternion(); };

    // Hips: turned with the leading leg, dropped over the swinging one, carried over the standing one.
    const FQuat Hips = Q(-2.f*W,4.5f*Reach*W,-3.2f*Mid*W+Idle*1.2f*(1-W));
    const FQuat Chest = Q(-1.5f-1.5f*W+Breath*.5f*(1-W),-5.5f*Reach*W+Idle*2*(1-W),1.6f*Mid*W-Idle*.7f*(1-W));
    FVector Middle = Rest[Index[Pelvis]].GetLocation()+FVector(0,-2.1f*Mid*W+Idle*1.1f*(1-W),1.1f*(Rise-1)*W+2.4f);

    // Feet in the body's own space.
    FVector Ankle[2];
    FQuat FootTurn[2];
    const int32 First[2] = {ThighL,ThighR};
    for (int32 I=0; I<2; ++I)
    {
        const FFoot& F = Feet[I];
        const FVector A = Rest[Index[First[I]+2]].GetLocation(), B = Rest[Index[First[I]+3]].GetLocation();
        const FQuat Yaw = Q(0,FRotator::NormalizeAxis(F.Yaw-Turned)+(I ? 3 : -3),0);
        // It tips over the heel or over the ball.
        const FVector Pivot = F.Pitch>0 ? FVector(-5.5,0,Sole-A.Z) : FVector((B-A).X,(B-A).Y,Sole+1.5-A.Z);
        const FQuat Tip = Yaw*Q(F.Pitch,0,0);
        FVector Flat = Body.InverseTransformPosition(FVector(F.Now.X,F.Now.Y,F.Now.Z-Sole));
        Flat.Z += A.Z;
        Ankle[I] = Flat+Yaw.RotateVector(Pivot)-Tip.RotateVector(Pivot);
        FootTurn[I] = Tip;
    }
    // No higher than the legs reach to the feet that are down.
    float Low = 0;
    for (int32 I=0; I<2; ++I)
    {
        if (Feet[I].Swinging) continue;
        const FVector Hip = Middle+Hips.RotateVector(Rest[Index[First[I]]].GetLocation()-Rest[Index[Pelvis]].GetLocation());
        const double Leg = (FVector::Dist(Rest[Index[First[I]]].GetLocation(),Rest[Index[First[I]+1]].GetLocation())
            +FVector::Dist(Rest[Index[First[I]+1]].GetLocation(),Rest[Index[First[I]+2]].GetLocation()))*.9955;
        const double Side = FVector::DistSquared2D(Hip,Ankle[I]);
        Low = FMath::Max(Low,float(Hip.Z-Ankle[I].Z-FMath::Sqrt(FMath::Max(0.,Leg*Leg-Side))));
    }
    Drop = Low>Drop ? FMath::Lerp(Drop,Low,1-FMath::Exp(-30*Dt)) : FMath::Lerp(Drop,Low,1-FMath::Exp(-24*Dt));
    Middle.Z -= FMath::Min(Drop,14.f);

    TArray<bool,TInlineAllocator<96>> Set;
    Set.Init(false,Rest.Num());
    auto Give = [&](EBone B,const FQuat& Way) { Turn[Index[B]] = Way; Set[Index[B]] = true; };
    Give(Root,FQuat::Identity);
    Give(Pelvis,Hips);
    Give(Spine1,FQuat::Slerp(Hips,Chest,.35f));
    Give(Spine2,FQuat::Slerp(Hips,Chest,.7f));
    Give(Spine3,Chest);
    // The eyes stay on the way ahead, with a look around now and then.
    const float Glance = 13*FMath::Sin(Clock*.31f+Seed*11)*FMath::SmoothStep(.35f,.8f,FMath::Sin(Clock*.17f+Seed*7));
    const FQuat Gaze = Q(-2+1.2f*Rise*W,Glance+Idle*3*(1-W),0);
    Give(Neck,FQuat::Slerp(Chest,Gaze,.45f));
    Give(Head,Gaze);

    for (int32 I=0; I<2; ++I)
    {
        const FVector H0 = Rest[Index[First[I]]].GetLocation(), K0 = Rest[Index[First[I]+1]].GetLocation(), A0 = Rest[Index[First[I]+2]].GetLocation();
        const FVector Hip = Middle+Hips.RotateVector(H0-Rest[Index[Pelvis]].GetLocation());
        const double Upper = FVector::Dist(H0,K0), Lower = FVector::Dist(K0,A0);
        FVector Line = Ankle[I]-Hip;
        const double Far = FMath::Clamp(Line.Size(),FMath::Abs(Upper-Lower)+1,(Upper+Lower)*.9985);
        Line = Line.GetSafeNormal();
        const FVector Out = FRotator(0,FRotator::NormalizeAxis(Feet[I].Yaw-Turned)*.6f,0).RotateVector(FVector::RightVector);
        const FVector Fore = Out.Cross(Line).GetSafeNormal()*-1;
        const double Along = (Upper*Upper-Lower*Lower+Far*Far)/(2*Far), Bend = FMath::Sqrt(FMath::Max(0.,Upper*Upper-Along*Along));
        const FVector Knee = Hip+Line*Along+(Fore.X>0 ? Fore : -Fore)*Bend;
        const FVector End = Hip+Line*Far;
        Give(EBone(First[I]),Carry(K0-H0,FVector::RightVector,Knee-Hip,Out));
        Give(EBone(First[I]+1),Carry(A0-K0,FVector::RightVector,End-Knee,Out));
        Give(EBone(First[I]+2),FootTurn[I]);
        // Toes stay on the ground while the heel comes up.
        const float Toes = Feet[I].Swinging ? 0 : FMath::Clamp(-Feet[I].Pitch,0.f,56.f);
        Give(EBone(First[I]+3),FootTurn[I]*Q(Toes,0,0));
    }

    const int32 Limb[2] = {ArmL,ArmR};
    for (int32 I=0; I<2; ++I)
    {
        const double Side = I ? 1 : -1, Swing = (I ? 1 : -1)*Reach*W;
        const float Hold = I ? Raised : 0;
        // Forwards at the shoulder and at the elbow, in degrees.
        const double Shoulder = FMath::Lerp(2+17*Swing+Idle*1.5*(1-W),24.,Hold), Elbow = FMath::Lerp(13+7*W+9*Swing,104.,Hold);
        auto Hang = [&](double Fwd,double Apart)
        {
            const double F = FMath::DegreesToRadians(Fwd), A = FMath::DegreesToRadians(Apart);
            return Chest.RotateVector(FVector(FMath::Sin(F),Side*FMath::Sin(A)*FMath::Abs(FMath::Cos(F)),-FMath::Cos(F)*FMath::Cos(A)).GetSafeNormal());
        };
        const FVector U0 = Rest[Index[Limb[I]]].GetLocation(), F0 = Rest[Index[Limb[I]+1]].GetLocation(), W0 = Rest[Index[Limb[I]+2]].GetLocation();
        const FVector Upper = Hang(Shoulder,9), Fore = Hang(Shoulder+Elbow,FMath::Lerp(1.,-12.,Hold));
        const FVector Hinge0 = (F0-U0).Cross(W0-F0).GetSafeNormal(), Hinge = Upper.Cross(Fore).GetSafeNormal();
        Give(EBone(Limb[I]),Carry(F0-U0,Hinge0,Upper,Hinge));
        Give(EBone(Limb[I]+1),Carry(W0-F0,Hinge0,Fore,Hinge));
    }

    TArray<FTransform,TInlineAllocator<96>> Whole;
    Whole.SetNum(Rest.Num());
    for (int32 B=0; B<Rest.Num(); ++B)
    {
        const int32 P = Parent[B];
        if (!Set[B]) Turn[B] = P>=0 ? Turn[P] : FQuat::Identity;
        if (Curl[B])
        {
            const float Close = Curl[B]==4 ? 7.f : Curl[B]==2 ? 30.f : 21.f;
            const bool Grips = Raised>.01f && CurlAxis[B].Dot(CurlAxis[B])>0 && Rest[B].GetLocation().Y>0;
            Turn[B] = Turn[P]*FQuat(CurlAxis[B],FMath::DegreesToRadians(Close*(Grips ? 1+1.3f*Raised : 1.f)));
        }
        At[B] = B==Index[Pelvis] ? Middle : P>=0 ? At[P]+Turn[P].RotateVector(Rest[B].GetLocation()-Rest[P].GetLocation()) : Rest[B].GetLocation();
        Whole[B] = FTransform(Turn[B]*Rest[B].GetRotation(),At[B],Rest[B].GetScale3D());
        if (BoneSpaceTransforms.IsValidIndex(B)) BoneSpaceTransforms[B] = P>=0 ? Whole[B].GetRelativeTransform(Whole[P]) : Whole[B];
    }
    MarkRefreshTransformDirty();
    if (Umbrella)
    {
        const bool Up = Raised>.55f;
        if (Umbrella->IsVisible()!=Up) Umbrella->SetVisibility(Up);
        if (Up)
        {
            const FVector Hand = At[Index[HandR]]+Turn[Index[HandR]].RotateVector((Rest[Index[HandR]].GetLocation()-Rest[Index[ForeR]].GetLocation()).GetSafeNormal()*7);
            // It leans over the head and a little into the way.
            Umbrella->SetRelativeLocationAndRotation(Hand,FRotator(-4,0,-15));
            Umbrella->SetRelativeScale3D(FVector(1,1,1)*FMath::Min(1.f,(Raised-.4f)*2));
        }
    }
}

FVector UPersonRig::Joint(FName Bone) const
{
    const auto* Shape = GetSkinnedAsset();
    const int32 I = Shape ? Shape->GetRefSkeleton().FindBoneIndex(Bone) : INDEX_NONE;
    return I>=0 ? GetComponentTransform().TransformPosition(At[I]) : FVector::ZeroVector;
}
