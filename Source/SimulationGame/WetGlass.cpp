#include "WetGlass.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

void FWiper::Step(int32 Speed,double Dt,double Pause)
{
    Into = FMath::Min(Into+Dt,1000.);
    const double Whole = Beat+(Speed==1 ? Pause : 0);
    if (Speed<=0 || Into<Whole) return;
    // Continuous strokes follow each other without losing time.
    const double Late = Into-Whole<Dt ? Into-Whole : 0;
    Gap = Into-Late;
    Into = Late;
    Beat = Speed==3 ? .85 : 1.35;
    Used = true;
}

void FWetGlass::Fit(const TArray<TPair<FName,UMaterialInstanceDynamic*>>& Finishes,const TArray<FName>& Panes,FVector2D Foot,FVector2D Up,float From)
{
    // The slope is measured from zero at the foot.
    const FLinearColor Screen(Foot.X+Foot.Y*Up.Y/Up.X,Up.X,Up.Y,From);
    for (const auto& Pair : Finishes)
        if (Panes.Contains(Pair.Key))
        {
            Pair.Value->SetVectorParameterValue(TEXT("Screen"),Screen);
            Looks.Add(Pair.Value);
        }
}

void FWetGlass::SetWipers(const FVector4f (&Reach)[2],const float (&Lie)[2],float Rest,float Sweep)
{
    for (const auto& Look : Looks)
        if (Look.IsValid())
        {
            Look->SetVectorParameterValue(TEXT("WipeA"),FLinearColor(Reach[0].X,Reach[0].Y,Reach[0].Z,Reach[0].W));
            Look->SetVectorParameterValue(TEXT("WipeB"),FLinearColor(Reach[1].X,Reach[1].Y,Reach[1].Z,Reach[1].W));
            Look->SetVectorParameterValue(TEXT("Arc"),FLinearColor(Sweep,Lie[0],Lie[1],Rest));
        }
}

void FWetGlass::SetFog(float Left,float Right)
{
    for (const auto& Look : Looks) if (Look.IsValid()) Look->SetVectorParameterValue(TEXT("Fog"),FLinearColor(Left,Right,0,0));
}

void FWetGlass::Update(const FWiper (&Wipers)[2],float Air,float Rain,float Dt)
{
    // Drops creep down a parked car. From some 50 km/h the wind drives them up the screen, and back along the sides.
    if (Air>17) Upwards = true;
    if (Air<12) Upwards = false;
    Front += Dt*(.15+Rain)*(Upwards ? FMath::Min((Air-9)*2.6f,170.f) : FMath::Max(.8f,7-.45f*Air));
    Side += Dt*(.15+Rain)*FMath::Min(6+FMath::Max(0.f,Air-4)*1.9f,190.f);
    Lean = FMath::FInterpTo(Lean,FMath::Clamp((Air-4)*.12f,0.f,5.f),Dt,.7f);
    for (const auto& Look : Looks)
    {
        if (!Look.IsValid()) continue;
        Look->SetVectorParameterValue(TEXT("Move"),FLinearColor(float(Front),float(Side),Lean,Upwards ? 1.f : 0.f));
        const FName Names[] = {TEXT("BeatA"),TEXT("BeatB")};
        for (int32 I=0; I<2; ++I)
            Look->SetVectorParameterValue(Names[I],FLinearColor(float(Wipers[I].Into),float(Wipers[I].Beat),float(Wipers[I].Gap),Wipers[I].Used ? 1.f : 0.f));
    }
}

namespace
{
    // Right-hand drive: both blades lie towards the left and sweep up to the driver's pillar.
    constexpr double Slope = 72.56, Rest = 3, Sweep = 93;
    const FVector2D Pivots[] = {{52,-4},{-10,-4}};
    const double Reaches[] = {56,50};
    // The windscreen of skyline_body.py, by cm across and cm up its slope.
    FVector Screen(FVector2D P)
    {
        const double T = P.Y/Slope, U = FMath::Clamp(P.X/(76-16*T),-1.,1.), Bulge = 1-U*U, S = FMath::Sin(UE_DOUBLE_PI*FMath::Clamp(T,0.,1.));
        return {88-61*T+4.4*Bulge*S,P.X,88+39.3*T+4.1*Bulge*T+3.4*S};
    }
    FVector Out(FVector2D P)
    {
        const FVector A = Screen(P+FVector2D(1,0))-Screen(P-FVector2D(1,0)), B = Screen(P+FVector2D(0,1))-Screen(P-FVector2D(0,1));
        const FVector N = FVector::CrossProduct(A,B).GetSafeNormal();
        return N.X<0 ? -N : N;
    }
}

void FSkylineWipers::Build(USceneComponent* Chassis,FVector Road,const TArray<TPair<FName,UMaterialInstanceDynamic*>>& Finishes)
{
    Glass.Fit(Finishes,{TEXT("r34:window"),TEXT("r34:rear")},{88,88},{-61/Slope,39.3/Slope},22);
    const FVector4f Reach[2] = {FVector4f(Pivots[0].X,Pivots[0].Y,7,Reaches[0]),FVector4f(Pivots[1].X,Pivots[1].Y,7,Reaches[1])};
    Glass.SetWipers(Reach,{-1.f,-1.f},Rest,Sweep);
    if (!FApp::CanEverRender()) return;
    auto* Finish = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Vehicles/M_Coachwork.M_Coachwork"));
    for (int32 I=0; I<2; ++I)
    {
        auto* Part = NewObject<UProceduralMeshComponent>(Chassis->GetOwner());
        Part->SetupAttachment(Chassis);
        Part->SetRelativeLocation(Road);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->RegisterComponent();
        Mesh[I] = Part;
        Shape(I);
        if (auto* Look = Part->CreateDynamicMaterialInstance(0,Finish))
        {
            Look->SetVectorParameterValue(TEXT("Tint"),FLinearColor(.012f,.012f,.013f));
            Look->SetScalarParameterValue(TEXT("Metal"),0);
            Look->SetScalarParameterValue(TEXT("Rough"),.42f);
            Look->SetScalarParameterValue(TEXT("Outside"),1);
        }
    }
}

void FSkylineWipers::Shape(int32 Index)
{
    auto* Part = Mesh[Index].Get();
    if (!Part || FMath::IsNearlyEqual(Shown[Index],Blades[Index].Sweep(),1e-5)) return;
    const bool First = Shown[Index]<0;
    Shown[Index] = Blades[Index].Sweep();
    const double Angle = FMath::DegreesToRadians(Rest+Sweep*Shown[Index]);
    const FVector2D Pivot = Pivots[Index], Along(-FMath::Cos(Angle),FMath::Sin(Angle)), Across(-Along.Y,Along.X);
    TArray<FVector> Points, Normals;
    TArray<int32> Faces;
    // A bar along the blade through stations of reach, height over the glass, width and thickness.
    struct FStation { double Reach, Lift, Width, Thick; };
    auto Bar = [&](TConstArrayView<FStation> Stations,double Aside=0)
    {
        auto Section = [&](const FStation& S,FVector (&Corner)[4],FVector (&Face)[4])
        {
            const FVector2D At = Pivot+Along*S.Reach+Across*Aside;
            const FVector N = Out(At), Mid = Screen(At)+N*S.Lift;
            const FVector W = (Screen(At+Across)-Screen(At-Across)).GetSafeNormal();
            const FVector2D Way[] = {{-1,0},{1,0},{1,1},{-1,1}};
            for (int32 K=0; K<4; ++K) Corner[K] = Mid+W*Way[K].X*S.Width/2+N*Way[K].Y*S.Thick;
            Face[0] = -N; Face[1] = W; Face[2] = N; Face[3] = -W;
        };
        const FVector Middle = Screen(Pivot+Along*Stations[0].Reach);
        for (int32 I=0; I+1<Stations.Num(); ++I)
        {
            FVector A[4], B[4], Na[4], Nb[4];
            Section(Stations[I],A,Na);
            Section(Stations[I+1],B,Nb);
            for (int32 K=0; K<4; ++K)
            {
                const int32 L = (K+1)%4, At = Points.Num();
                Points.Append({A[K],A[L],B[L],B[K]});
                Normals.Append({Na[K],Na[K],Nb[K],Nb[K]});
                // Wound so that the engine sees the outside.
                const bool Flip = FVector::DotProduct(FVector::CrossProduct(A[L]-A[K],B[K]-A[K]),Na[K])>0;
                if (Flip) Faces.Append({At,At+2,At+1,At,At+3,At+2}); else Faces.Append({At,At+1,At+2,At,At+2,At+3});
            }
            for (int32 End=0; End<2; ++End)
            {
                if (End ? I+2<Stations.Num() : I>0) continue;
                const FVector (&C)[4] = End ? B : A;
                const FVector N = ((End ? B[0]-A[0] : A[0]-B[0])).GetSafeNormal();
                const int32 At = Points.Num();
                Points.Append({C[0],C[1],C[2],C[3]});
                Normals.Append({N,N,N,N});
                const bool Flip = FVector::DotProduct(FVector::CrossProduct(C[1]-C[0],C[2]-C[0]),N)>0;
                if (Flip) Faces.Append({At,At+2,At+1,At,At+3,At+2}); else Faces.Append({At,At+1,At+2,At,At+2,At+3});
            }
        }
    };
    const double R = Reaches[Index], Half = (R+7)/2;
    TArray<FStation> Rubber, Spine;
    for (int32 I=0; I<=14; ++I)
    {
        const double At = FMath::Lerp(7.,R,I/14.), Mid = 1-FMath::Square((At-Half)/(Half-7));
        Rubber.Add({At,.05,.34,.75});
        Spine.Add({At,.75,.95,.35+.45*Mid});
    }
    Bar(Rubber);
    Bar(Spine);
    // The arm: a boss on the spindle, a tapering arm and the hook that holds the blade.
    Bar({{-2.4,.2,3.6,2.4},{2.4,.2,3.6,2.6}},0);
    Bar({{2,1.2,2.6,1.5},{12,2.0,2.2,1.0},{24,2.1,1.5,.8},{Half-2,2.0,1.1,.7},{Half+1.5,1.5,1.1,.9}});
    Bar({{Half-2.2,.9,1.7,1.3},{Half+2.2,.9,1.7,1.3}});
    if (First) Part->CreateMeshSection(0,Points,Faces,Normals,{},{},{},false);
    else Part->UpdateMeshSection(0,Points,Normals,{},{},{});
}

void FSkylineWipers::Update(int32 Lever,bool Power,float Air,float Rain,float Wet,float Dt)
{
    // The automatic setting follows the rain, and clears what is left on the glass after it.
    int32 Speed = !Power ? 0 : Lever==Slow ? 2 : Lever==Fast ? 3 : 0;
    double Pause = 3.5;
    if (Power && Lever==Automatic)
    {
        Speed = Rain>.85f && Air>28 ? 3 : Rain>.5f ? 2 : Rain>.04f ? 1 : Wet>.45f ? 1 : 0;
        Pause = Rain>.04f ? FMath::Lerp(6.,1.,double(Rain)*2) : 9;
    }
    for (int32 I=0; I<2; ++I)
    {
        Blades[I].Step(Speed,Dt,Pause);
        Shape(I);
    }
    Glass.Update(Blades,Air,Rain,Dt);
}
