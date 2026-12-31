#include "CarDamage.h"
#include "CrashShards.h"
#include "Skyline.h"
#include "TyreTrace.h"
#include "SynthSound.h"
#include "R34Suspension.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PhysicsEngine/BodySetup.h"
#include "ProceduralMeshComponent.h"

namespace
{
double Smooth(double From,double To,double X)
{
    const double T = FMath::Clamp((X-From)/(To-From),0.,1.);
    return T*T*(3-2*T);
}

double Speck(int32 X,int32 Y,int32 Z,uint32 Salt)
{
    uint32 H = uint32(X)*374761393u+uint32(Y)*668265263u+uint32(Z)*2147483647u+Salt*974634777u;
    H = (H^(H>>13))*1274126177u;
    return double((H^(H>>16))&0xFFFF)/32767.5-1;
}

// Smooth random bumps, -1 to 1, on a lattice fixed to the car.
double Bumps(const FVector& P,double Size,uint32 Salt)
{
    const FVector Q = P/Size;
    const FIntVector I(FMath::FloorToInt(Q.X),FMath::FloorToInt(Q.Y),FMath::FloorToInt(Q.Z));
    const double X = Smooth(0,1,Q.X-I.X), Y = Smooth(0,1,Q.Y-I.Y), Z = Smooth(0,1,Q.Z-I.Z);
    auto Edge = [&](int32 J,int32 K) { return FMath::Lerp(Speck(I.X,I.Y+J,I.Z+K,Salt),Speck(I.X+1,I.Y+J,I.Z+K,Salt),X); };
    return FMath::Lerp(FMath::Lerp(Edge(0,0),Edge(1,0),Y),FMath::Lerp(Edge(0,1),Edge(1,1),Y),Z);
}

// Which triangles belong to a piece that can come off, from the vertices of the undamaged car.
bool Belongs(UCarDamage::ELoose Part,const FVector& A,const FVector& B,const FVector& C,const FVector& Normal)
{
    const FVector Low = A.ComponentMin(B).ComponentMin(C), High = A.ComponentMax(B).ComponentMax(C);
    switch (Part)
    {
    case UCarDamage::MirrorLeft: return High.Y<-77 && Low.X>50 && Low.Z>85;
    case UCarDamage::MirrorRight: return Low.Y>77 && Low.X>50 && Low.Z>85;
    case UCarDamage::Wing: return High.X<-188 && Low.Z>97 && High.Z>99.3;
    case UCarDamage::GlassLeft: return High.Y<-55 && FMath::Abs(Normal.Y)>.6;
    case UCarDamage::GlassRight: return Low.Y>55 && FMath::Abs(Normal.Y)>.6;
    case UCarDamage::GlassRear: return High.X<-80 && FMath::Abs(Normal.Y)<=.6;
    default: return false;
    }
}
}

void UChassisBox::UpdateBodySetup()
{
    // The engine insists on a single box while it updates its own.
    if (ShapeBodySetup && ShapeBodySetup->AggGeom.BoxElems.Num()>1) ShapeBodySetup->AggGeom.BoxElems.SetNum(1);
    Super::UpdateBodySetup();
    if (!ShapeBodySetup || ShapeBodySetup->AggGeom.BoxElems.Num()!=1) return;
    FKBoxElem Cabin(164,116,46);
    Cabin.Center = FVector(-32,0,58);
    Cabin.SetContributeToMass(false);
    ShapeBodySetup->AggGeom.BoxElems.Add(Cabin);
}

double FCrush::Sample(const TArray<float>& Field,const FVector& P) const
{
    const double X = ((P|Across)-Left)/Cell-.5, Y = ((P|Up)-Bottom)/Cell-.5;
    const int32 I = FMath::FloorToInt(X), J = FMath::FloorToInt(Y);
    auto At = [&](int32 A,int32 B) { return A<0 || B<0 || A>=Columns || B>=Rows ? 0.f : Field[B*Columns+A]; };
    return FMath::BiLerp(At(I,J),At(I+1,J),At(I,J+1),At(I+1,J+1),X-I,Y-J);
}

double FCrush::Squeeze(const FVector& P) const
{
    const double In = Sample(Dent,P);
    if (In<.02) return 0;
    // What gives way behind the contact is a little longer than the dent itself.
    const double Behind = 11+1.35*In, From = Face-In-Behind, S = P|Push;
    if (S<=From) return 0;
    const double Whole = Face-From, T = FMath::Min(1.,(S-From)/Whole), Left_ = Behind/Whole;
    // Flat at the contact, blending into untouched metal at the far end.
    double Moved = S-(From+Whole*Left_*(1-FMath::Pow(1-T,1/Left_)));
    // The passenger cell resists what comes from either end.
    const double Lengthwise = Push.X*Push.X;
    const double Soft = Push.X>0 ? Smooth(78,114,P.X) : 1-Smooth(-132,-98,P.X);
    Moved *= 1-Lengthwise*(1-Soft);
    // Wheels hold the arches out when the side is pushed in.
    if (Push.Z<.5) Moved *= 1-.42*(1-Lengthwise)*(1-Smooth(26,62,FMath::Abs(FMath::Abs(P.X)-133)));
    return FMath::Max(0.,Moved);
}

FVector FCrush::Move(const FVector& P) const
{
    const double Pressed = Squeeze(P);
    FVector Out = -Push*Pressed;
    if (Pressed>.05)
    {
        // Bumpers and noses crumple small; broad doors and roofs cave in with long, shallow waves.
        const double Broad = 1-Push.X*Push.X, Fold = FMath::Min(5.5,Pressed*.27)*(1-.3*Broad);
        const FVector Q(P.X*(1-.55*Broad),P.Y*(1-.3*Broad),P.Z*(1-.35*Broad));
        for (int32 A=0; A<3; ++A)
            Out[A] += Fold*(.75*Bumps(Q,17,11+A)+.4*(1-.6*Broad)*Bumps(Q,8,31+A));
    }
    // A bonnet pushed from the front rises in the middle like a tent; the boot lid less so.
    const double In = Depth*FMath::Abs(Push.X);
    if (In>1 && P.Z>55)
    {
        const bool Nose = Push.X>0;
        const double T = Nose ? (P.X-94)/(Face-94) : (-P.X-152)/(Face-152);
        if (T>0 && T<1)
        {
            const double Here = Sample(Dent,FVector(P.X,P.Y,60));
            Out.Z += FMath::Min(Here,45.)*(Nose ? .36 : .16)*FMath::Sin(PI*FMath::Pow(T,.8))*Smooth(58,72,P.Z)
                *(1+.35*Bumps(FVector(P.X,P.Y,0),34,71));
        }
    }
    return Out;
}

double FCrush::Mark(const FVector& P) const
{
    const double S = P|Push, In = Sample(Dent,P);
    const double Reach = 5+In*.7;
    return Scuff*Sample(Touch,P)*Smooth(Face-Reach,Face-1,S);
}

double FCrush::Limit(const FVector& Push)
{
    if (Push.Z>.5) return 20;
    return FMath::Lerp(30.,62.,Push.X*Push.X);
}

double FCrush::DepthFor(double Speed,double Overlap,const FVector& Push)
{
    // Bumpers and mounts take the first walking pace. Beyond it the depth grows with speed, which is
    // what a structure of even stiffness does; a narrow contact goes deeper for the same energy.
    const double Stiff = Push.Z>.5 ? .5 : FMath::Lerp(.8,1.,Push.X*Push.X);
    return FMath::Min(Limit(Push),FMath::Max(0.,Speed-1.1)*3.4*Stiff/FMath::Sqrt(FMath::Clamp(Overlap,.38,1.)));
}

UCarDamage::UCarDamage() { PrimaryComponentTick.bCanEverTick = false; }

void UCarDamage::Fit(const TArray<UProceduralMeshComponent*>& Skins,const TArray<UProceduralMeshComponent*>& Mirrors,FVector Origin)
{
    Offset = Origin;
    for (auto* Mesh : Mirrors) MirrorGlass.Add(Mesh);
    for (auto* Mesh : Skins)
        for (int32 I=0; Mesh && I<Mesh->GetNumSections(); ++I)
        {
            FPanel& Panel = Panels.AddDefaulted_GetRef();
            Panel.Mesh = Mesh;
            Panel.Section = I;
            const FString Family = Mesh->GetMaterial(I) ? Mesh->GetMaterial(I)->GetBaseMaterial()->GetName() : FString();
            Panel.Glass = Family==TEXT("M_Window");
            Panel.Paint = Family==TEXT("M_R34Paint");
            Panel.Lamp = Family==TEXT("M_Coachwork");
        }
}

void UCarDamage::Cover(UProceduralMeshComponent* Skin,const TArray<UMeshComponent*>& Rigid)
{
    for (auto* Part : Rigid) Covers.FindOrAdd(Skin).Add(Part);
}

void UCarDamage::Bare(UProceduralMeshComponent* Skin,bool Dented)
{
    const auto* Rigid = Covers.Find(Skin);
    if (!Rigid) return;
    Skin->SetVisibility(Dented);
    for (const auto& Part : *Rigid) if (Part.IsValid()) Part->SetVisibility(!Dented);
}

void UCarDamage::Rehearse(bool On)
{
    if (Any()) return;
    for (const auto& Pair : Covers) if (Pair.Key.IsValid()) Bare(Pair.Key.Get(),On);
    if (!On)
    {
        if (Shards) Shards->Destroy();
        Shards = nullptr;
        return;
    }
    const FTransform& Body = GetOwner()->GetActorTransform();
    if (auto* Litter = Mess())
        for (int32 Kind=ACrashShards::Spark; Kind<=ACrashShards::Steel; ++Kind)
            Litter->Scatter(Body.TransformPosition({380,0,20}),Body.GetUnitAxis(EAxis::X),FVector::ZeroVector,12,ACrashShards::EKind(Kind),60);
}

void UCarDamage::EndPlay(const EEndPlayReason::Type Reason)
{
    // The pieces lie in the world, not on the car.
    for (AActor* Piece : Debris) if (Piece) Piece->Destroy();
    if (Shards) Shards->Destroy();
    Super::EndPlay(Reason);
}

bool UCarDamage::Imprint(FCrush& Crush,const FVector& Point,bool Ground,double Speed,double& Overlap) const
{
    const FTransform& Body = GetOwner()->GetActorTransform();
    const FVector& D = Crush.Push;
    const bool Roof = D.Z>.5;
    if (Roof) { Crush.Up = FVector::ForwardVector; Crush.Across = FVector::RightVector; }
    else { Crush.Up = FVector::UpVector; Crush.Across = FVector(-D.Y,D.X,0); }
    const double Wide = Roof ? 95 : FMath::Abs(Crush.Across.X)*241+FMath::Abs(Crush.Across.Y)*93;
    Crush.Left = -Wide;
    Crush.Bottom = Roof ? -240 : 12;
    Crush.Columns = FMath::CeilToInt(2*Wide/FCrush::Cell);
    Crush.Rows = Roof ? 34 : 9;
    const int32 Cells = Crush.Columns*Crush.Rows;
    auto CellOf = [&](const FVector& P)
    {
        const int32 I = FMath::FloorToInt(((P|Crush.Across)-Crush.Left)/FCrush::Cell);
        const int32 J = FMath::FloorToInt(((P|Crush.Up)-Crush.Bottom)/FCrush::Cell);
        return I<0 || J<0 || I>=Crush.Columns || J>=Crush.Rows ? -1 : J*Crush.Columns+I;
    };
    // How far the skin reaches in each cell as it is now, dents included.
    TArray<float> Skin;
    Skin.Init(-1e6f,Cells);
    for (const FPanel& Panel : Panels)
        if (Panel.Paint && Panel.Mesh.IsValid())
            for (const auto& V : Panel.Mesh->GetProcMeshSection(Panel.Section)->ProcVertexBuffer)
                // The mirrors stick out past the doors and give way first.
                if (const int32 C = FMath::Abs(V.Position.Y)<91 ? CellOf(V.Position) : -1; C>=0) Skin[C] = FMath::Max(Skin[C],float(V.Position|D));
    float Outer = -1e6f;
    for (float S : Skin) Outer = FMath::Max(Outer,S);
    if (Outer<20) return false;
    // Feel for the obstacle in front of every cell.
    TArray<float> Reach;
    Reach.Init(1e6f,Cells);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(CrushShape),false,GetOwner());
    for (AActor* Piece : Debris) if (Piece) Query.AddIgnoredActor(Piece);
    const FCollisionObjectQueryParams Solid(ECC_TO_BITFIELD(ECC_WorldStatic)|ECC_TO_BITFIELD(ECC_WorldDynamic)
        |ECC_TO_BITFIELD(ECC_Vehicle)|ECC_TO_BITFIELD(ECC_PhysicsBody));
    const double Start = Outer-55, End = Outer+75;
    float Nearest = 1e6f;
    for (int32 J=0; J<Crush.Rows; ++J)
        for (int32 I=0; I<Crush.Columns; ++I)
        {
            const int32 C = J*Crush.Columns+I;
            const FVector Line = Crush.Across*(Crush.Left+(I+.5)*FCrush::Cell)+Crush.Up*(Crush.Bottom+(J+.5)*FCrush::Cell)+Offset;
            FHitResult Hit;
            if (!GetWorld()->LineTraceSingleByObjectType(Hit,Body.TransformPosition(Line+D*Start),
                Body.TransformPosition(Line+D*End),Solid,Query)) continue;
            if (!Ground && !Hit.bStartPenetrating && Hit.ImpactNormal.Z>.7) continue;
            Reach[C] = Start+Hit.Distance;
            // Wheel openings have no skin, but what stands there still meets the wheel.
            if (Skin[C]>Outer-70) Nearest = FMath::Min(Nearest,Reach[C]);
        }
    int32 Pressed = 0;
    Crush.Face = -1e6;
    const FVector Middle = Body.InverseTransformPosition(Point)-Offset;
    const bool Blind = Nearest>1e5f;
    for (int32 C=0; C<Cells; ++C)
    {
        if (Blind)
        {
            // Too thin or too odd to feel: a round dent at the contact.
            const FVector At = Crush.Across*(Crush.Left+(C%Crush.Columns+.5)*FCrush::Cell)+Crush.Up*(Crush.Bottom+(C/Crush.Columns+.5)*FCrush::Cell);
            const FVector Apart = FVector::VectorPlaneProject(At-Middle,D);
            Reach[C] = Apart.Size()<60 ? Apart.SizeSquared()/90 : 1e6f;
        }
        else Reach[C] = FMath::Max(0.f,Reach[C]-Nearest);
        if (Reach[C]>14 || Skin[C]<-1e5f) continue;
        Crush.Face = FMath::Max(Crush.Face,double(Skin[C]));
    }
    if (Crush.Face<20) return false;
    for (int32 C=0; C<Cells; ++C) if (Reach[C]<=14 && Skin[C]>Crush.Face-22) ++Pressed;
    // About fifty five cells make up the whole front.
    Overlap = Pressed/55.;
    Crush.Touch = MoveTemp(Reach);
    return true;
}

void UCarDamage::Strike(double Speed,double Sliding,const FVector& Point,const FVector& Normal,bool Ground,double Closing)
{
    auto* World = GetWorld();
    if (!World || Panels.IsEmpty()) return;
    const FTransform& Body = GetOwner()->GetActorTransform();
    FVector Push = -Body.InverseTransformVectorNoScale(Normal);
    const double Now = World->GetTimeSeconds();
    const FVector Local = Body.InverseTransformPosition(Point)-Offset;

    if (Sliding>3 && Now-LastSpark>.05)
    {
        LastSpark = Now;
        if (auto* M = Mess()) M->Scatter(Point,Normal,GetOwner()->GetVelocity(),FMath::Clamp(int32(Sliding*.4),1,7),ACrashShards::Spark);
    }
    if (Sound) Sound->Scrape.Store(FMath::Max(Sound->Scrape.Load(),float(FMath::Clamp((Sliding-1)/18,0.,.7))));

    // The floor under the car carries scrapes and hard landings, not body damage.
    if (Push.Z<-.6)
    {
        if (Speed>4.5) Engine = FMath::Min(1.f,Engine+float(Speed-4.5)*.03f);
        return;
    }
    if (Push.Z<.6) { Push.Z = 0; Push = Push.GetSafeNormal(); }
    if (Push.IsNearlyZero()) return;

    const bool Same = Now-Pulse.Time<.12 && Now-Pulse.Start<.35 && (Pulse.Push|Push)>.7;
    const double Before = Same ? Pulse.Shown : 0, Most = FMath::Max(Closing,Same ? Pulse.Most : 0.),
        Total = FMath::Min((Same ? Pulse.Speed : 0)+Speed,Most);
    Pulse = {Now,Same ? Pulse.Start : Now,Total,Before,Most,Push};
    // Reshaping the body costs time, so the tail of a blow waits until it amounts to something.
    const bool Dents = Total>1.1 && Total-Before>(Same ? .7 : .1);
    if (!Dents && !(Sliding>3 && Now-LastScuff>.35)) return;

    FCrush Crush;
    Crush.Push = Push;
    double Overlap = 0;
    if (!Imprint(Crush,Point,Ground,Total,Overlap)) return;
    if (Dents) Pulse.Shown = Total;
    Crush.Depth = Dents ? FCrush::DepthFor(Total,Overlap,Push)-FCrush::DepthFor(Before,Overlap,Push) : 0;
    // Metal that is already flat gives less each time.
    double Already = 0;
    for (int32 Z=0; Z<ZoneCount; ++Z)
    {
        static const FVector Out[ZoneCount] = {{1,-.3,0},{1,0,0},{1,.3,0},{0,-1,0},{0,-1,0},{0,1,0},{0,1,0},{-1,-.3,0},{-1,0,0},{-1,.3,0},{0,0,1}};
        const FVector& O = Out[Z];
        if ((O.GetSafeNormal()|Push)>.6) Already = FMath::Max(Already,double(Zones[Z]));
    }
    Crush.Depth = FMath::Min(FMath::Sqrt(Already*Already+Crush.Depth*Crush.Depth*1.6)-Already,Crush.Depth);
    Crush.Depth = FMath::Clamp(Crush.Depth,0.,FMath::Max(0.,FCrush::Limit(Push)-Already*.9));
    Crush.Scuff = FMath::Clamp(.36+Total*.035+Sliding*.012,0.,.9);
    // Turn distances to the obstacle into dents, and round the edges off by a cell.
    const int32 W = Crush.Columns, H = Crush.Rows;
    TArray<float> Raw = MoveTemp(Crush.Touch);
    Crush.Touch.SetNum(W*H);
    Crush.Dent.Init(0,W*H);
    float Deepest = 0;
    for (int32 J=0; J<H; ++J)
        for (int32 I=0; I<W; ++I)
        {
            double Sum = 0, Weight = 0;
            for (int32 B=-1; B<=1; ++B)
                for (int32 A=-1; A<=1; ++A)
                {
                    const double K = (A ? 1 : 2)*(B ? 1 : 2);
                    Weight += K;
                    if (I+A<0 || J+B<0 || I+A>=W || J+B>=H) continue;
                    Sum += K*FMath::Max(0.,Crush.Depth-Raw[(J+B)*W+I+A]);
                }
            Crush.Dent[J*W+I] = Sum/Weight;
            Deepest = FMath::Max(Deepest,Crush.Dent[J*W+I]);
            Crush.Touch[J*W+I] = FMath::Clamp(1.2-Raw[J*W+I]/FMath::Max(8.,Crush.Depth),0.,1.);
        }
    if (Deepest>.1f) for (float& D : Crush.Dent) D *= Crush.Depth/Deepest;

    const double Began = FPlatformTime::Seconds();
    LastScuff = Now;
    Dent(Crush);
    // Scratches go first when there are too many to remember.
    if (Hits.Num()>=80)
    {
        int32 Least = 0;
        for (int32 I=1; I<Hits.Num(); ++I) if (Hits[I].Crush.Depth<Hits[Least].Crush.Depth) Least = I;
        Hits.RemoveAt(Least);
    }
    Hits.Add({Crush,Total,Local,Dents});
    if (Dents)
    {
        ++Blows;
        Worst = FMath::Max(Worst,float(Total));
        Latest = FMath::Max(Latest,float(Total));
        const bool Loud = !Same || Speed>1.5;
        if (!Sound)
        {
            Sound = NewObject<UCrashSound>(this);
            USynthSound::Place(Sound,GetOwner()->GetRootComponent(),350);
        }
        if (const auto* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
        {
            const bool Own = PC->GetPawn()==GetOwner(), Shut = FSoundscape::Enclosed(GetWorld());
            const float Metres = float(FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(),GetOwner()->GetActorLocation())/100);
            Sound->Cabin.Store(Shut ? 1.f : 0.f);
            Sound->Gain.Store(Own ? 1.f : FMath::Min(1.f,9/FMath::Max(1.f,Metres))*(Shut ? .5f : 1.f));
        }
        if (Loud)
        {
            Sound->Hit.Store(FMath::Clamp(float(Total)/11,.12f,1.3f));
            FSoundStage::Strike(FMath::Clamp(float(Total-2)/10,0.f,1.f)*FMath::Square(Sound->Gain.Load()));
            const FVector Going = GetOwner()->GetVelocity();
            if (auto* M = Mess())
            {
                // Bumpers are plastic, the sides are steel: a side sheds paint and trim, an end breaks up.
                const bool End = FMath::Abs(Push.X)>.6;
                const FVector Spread = Point+FVector(0,0,8);
                M->Scatter(Spread,Normal,Going,FMath::Clamp(int32(Total*Total*(End ? .55 : .25)),2,110),ACrashShards::Plastic,End ? 60 : 25);
                M->Scatter(Spread,Normal,Going,FMath::Clamp(int32(Total*Total*(End ? .38 : .22)),1,70),ACrashShards::Painted,End ? 55 : 30);
                if (Total>5) M->Scatter(Spread,Normal,Going,FMath::Min(int32(Total),24),ACrashShards::Steel,40);
                M->Scatter(Point,Normal,Going,FMath::Clamp(int32(Total*2),2,30),ACrashShards::Spark);
            }
            ACrashShards::Dust(GetOwner()->FindComponentByClass<UTyreTrace>(),Point,Normal,Going,Total);
        }
        Suffer(Crush,Total,Local);
        UE_LOG(LogTemp,Display,TEXT("%s hit at %.1f m/s, push (%.2f %.2f %.2f), overlap %.2f, dent %.1f cm"),
            *GetOwner()->GetName(),Total,Push.X,Push.Y,Push.Z,Overlap,Crush.Depth);
    }
    Show();
    LastUpdateMs = (FPlatformTime::Seconds()-Began)*1000;
}

void UCarDamage::Dent(const FCrush& Crush)
{
    const double Safe = Crush.Face-Crush.Depth-(11+1.35*Crush.Depth)-1;
    const bool Tent = FMath::Abs(Crush.Push.X)>.3 && Crush.Depth>1;
    for (FPanel& Panel : Panels)
    {
        if (!Panel.Mesh.IsValid()) continue;
        FProcMeshSection& Section = *Panel.Mesh->GetProcMeshSection(Panel.Section);
        FBox Box(ForceInit);
        TArray<FProcMeshVertex> Copy;
        for (int32 I=0; I<Section.ProcVertexBuffer.Num(); ++I)
        {
            FProcMeshVertex& V = Section.ProcVertexBuffer[I];
            const FVector P = V.Position;
            const bool Near = (P|Crush.Push)>Safe || (Tent && (Crush.Push.X>0 ? P.X>90 : P.X<-150));
            if (Near)
            {
                const FVector Shift = Crush.Move(P);
                const double Mark = Panel.Glass ? 0 : Crush.Mark(P);
                if (Shift.SizeSquared()>1e-4 || Mark>.02)
                {
                    if (Copy.IsEmpty() && Panel.Fresh.IsEmpty()) Copy = Section.ProcVertexBuffer;
                    Panel.Dirty = true;
                    // The normal follows the deformed surface: carry two tangents along with the point.
                    if (Shift.SizeSquared()>1e-4)
                    {
                        FVector A, B;
                        V.Normal.FindBestAxisVectors(A,B);
                        constexpr double E = 1.2;
                        const FVector Along = A*E+Crush.Move(P+A*E)-Shift, Over = B*E+Crush.Move(P+B*E)-Shift;
                        FVector Turned = Along.Cross(Over).GetSafeNormal();
                        if ((A.Cross(B)|V.Normal)<0) Turned = -Turned;
                        if (!Turned.IsZero()) V.Normal = Turned;
                    }
                    V.Position = P+Shift;
                    if (Mark>.02 && !Panel.Glass)
                        V.Color.R = uint8(FMath::Min(double(V.Color.R),255*(1-Mark)));
                }
            }
            Box += V.Position;
        }
        if (!Copy.IsEmpty())
        {
            Panel.Fresh = MoveTemp(Copy);
            Panel.Indices = Section.ProcIndexBuffer;
        }
        if (Panel.Dirty) Section.SectionLocalBox = Box;
    }
}

void UCarDamage::Suffer(const FCrush& Crush,double Speed,const FVector& At)
{
    const FVector& D = Crush.Push;
    auto Hit = [&](double X,double Y,double Z) { return Crush.Squeeze(FVector(X,Y,Z)); };
    auto Add = [](float& Value,double More) { Value = FMath::Clamp(Value+float(FMath::Max(0.,More)),0.f,1.f); };

    const FVector Spots[ZoneCount] = {{212,-62,52},{219,0,52},{212,62,52},{75,-87,58},{-75,-87,58},{75,87,58},{-75,87,58},
        {-228,-62,55},{-235,0,55},{-228,62,55},{-30,0,134}};
    for (int32 Z=0; Z<ZoneCount; ++Z) Zones[Z] += Crush.Squeeze(Spots[Z]);
    Zones[Roof] += FMath::Max(Hit(-30,-50,128),Hit(-30,50,128));

    // Behind the grille: intercooler low in the bumper, radiator behind it, then the straight six.
    double Core = 0, Charge = 0;
    for (double Y : {-26.,0.,26.})
    {
        Core = FMath::Max(Core,Hit(194,Y,50));
        Charge = FMath::Max(Charge,Hit(206,Y,34));
    }
    Add(Radiator,(Core-4)/20);
    Add(Intercooler,(Charge-5)/24);
    Add(Engine,(FMath::Max(Hit(172,0,55),Hit(158,0,60)*1.6)-6)/40);

    // Lamps, glass, mirrors and the wing.
    const FVector LampAt[4] = {{205,-68,66},{205,68,66},{-232,-64,72},{-232,64,72}};
    for (int32 I=0; I<4; ++I)
        if (!Lamps[I] && Crush.Squeeze(LampAt[I])>3)
        {
            Lamps[I] = true;
            for (FPanel& Panel : Panels)
            {
                if (!Panel.Lamp || Panel.Glass || !Panel.Mesh.IsValid()) continue;
                auto& Section = *Panel.Mesh->GetProcMeshSection(Panel.Section);
                const auto& Old = Panel.Fresh.IsEmpty() ? Section.ProcVertexBuffer : Panel.Fresh;
                if (Panel.Fresh.IsEmpty()) continue;
                for (int32 V=0; V<Old.Num(); ++V)
                    if (FVector::DistSquared(Old[V].Position,LampAt[I])<900) Section.ProcVertexBuffer[V].Color.R = 25;
                Panel.Dirty = true;
            }
            if (auto* M = Mess())
            {
                const FVector Place = GetOwner()->GetActorTransform().TransformPosition(LampAt[I]+Offset),
                    Out = GetOwner()->GetActorTransform().TransformVectorNoScale(D), Going = GetOwner()->GetVelocity();
                // Clear covers in front with an amber signal below, red ones behind, and the housing.
                M->Scatter(Place,Out,Going,I<2 ? 46 : 14,ACrashShards::ClearLens,16);
                if (I>=2) M->Scatter(Place,Out,Going,40,ACrashShards::RedLens,16);
                M->Scatter(Place-FVector(0,0,I<2 ? 22 : 0),Out,Going,I<2 ? 12 : 8,ACrashShards::AmberLens,8);
                M->Scatter(Place,Out,Going,10,ACrashShards::Plastic,16);
            }
        }
    const FVector Fling = GetOwner()->GetVelocity()*.6+GetOwner()->GetActorTransform().TransformVectorNoScale(D*180+FVector(0,0,160));
    for (int32 Right=0; Right<2; ++Right)
    {
        const double Side = Right ? 1 : -1;
        const bool Beside = D.Y*Side>.6;
        if ((Beside && (Hit(60,Side*88,86)>2.5 || (Speed>5 && FMath::Abs(At.X-60)<60))) || (D.Z>.5 && Hit(20,Side*70,120)>5))
            Shed(Right ? MirrorRight : MirrorLeft,Fling);
        if ((Beside && (Hit(10,Side*82,84)>6 || Speed>9)) || (D.Z>.5 && Hit(10,Side*62,126)>8))
            Shed(Right ? GlassRight : GlassLeft,Fling);
    }
    if ((D.X<-.6 && Speed>12.5) || Hit(-140,0,97)>2.5) Shed(GlassRear,Fling);
    if ((D.X<-.6 && Speed>9.5) || (D.Z>.5 && Speed>4)) Shed(Wing,Fling);
    if ((D.X>.6 && Speed>8.5) || (D.Z>.5 && Speed>3) || (FMath::Abs(D.Y)>.6 && Speed>12))
        Crack(FVector(58,FMath::Clamp(At.Y,-52.,52.),D.Z>.5 ? 126 : 104),FMath::Clamp(float(Speed-5)*.09f,.35f,1.5f));

    // Wheels stand proud of soft bodywork and are much harder. Whatever pushes one edge of the tyre
    // further than the other steers it, and the arms and tie rods stay bent.
    for (int32 I=0; I<4; ++I)
    {
        FCorner& C = Corners[I];
        const bool Fore = I<2;
        const double Side = I%2 ? 1 : -1, X = Fore ? 133.25 : -133.25, Y = Side*84;
        // The arms and tie rods inboard of the wheel carry a blow outwards.
        auto In = [&](double DX,double Z) { return FMath::Max(Crush.Squeeze(FVector(X+DX,Y,Z)),.8*Crush.Squeeze(FVector(X+DX,Side*58,Z))*FMath::Abs(D.X)); };
        const double Ahead = In(27,31), Behind = In(-27,31), Over = In(0,57), Under = In(0,14), Centre = In(0,31);
        // A wheel standing in the way of a frontal crush is reached through its leading edge.
        const double Hard = FMath::Max3(Ahead,Behind,Centre);
        if (Hard<1) continue;
        const double Inward = FMath::Max(0.,D.Y*Side), Lengthwise = D.X;
        const double Arm = .55;
        C.In = FMath::Min(10.f,C.In+float(Arm*Centre*Inward*1.2));
        C.Back = FMath::Clamp(C.Back-float(Arm*Hard*Lengthwise*.5),-13.f,13.f);
        const double Twist = FMath::RadiansToDegrees(FMath::Atan2((Ahead-Behind)*Inward,54.));
        const double Lean = FMath::RadiansToDegrees(FMath::Atan2((Over-Under)*Inward,43.));
        // Tie rods sit ahead of the front axle, so a square blow pulls the front wheel out.
        C.Toe = FMath::Clamp(C.Toe+float(Arm*Twist-Centre*Inward*.09-Hard*FMath::Abs(Lengthwise)*.22*(Fore ? 1 : -.6)),
            Fore ? -7.f : -4.5f,Fore ? 7.f : 4.5f);
        C.Camber = FMath::Clamp(C.Camber+float(-Arm*Lean+Centre*Inward*.14-Hard*FMath::Abs(Lengthwise)*.06),-9.f,8.f);
        C.Weak = FMath::Clamp(C.Weak+float((Hard-2)/34),0.f,.9f);
        if (Hard>8) C.Leak = FMath::Max(C.Leak,float((Hard-8)*.03));
        // Arch and liner pushed against the tyre.
        const double Arch = FMath::Max3(Crush.Squeeze(FVector(X+34,Side*87,52)),Crush.Squeeze(FVector(X-34,Side*87,52)),
            Crush.Squeeze(FVector(X,Side*87,68)))-Arm*Hard*.5;
        C.Rub = FMath::Clamp(C.Rub+float(FMath::Max(0.,Arch-4)*16),0.f,320.f);
        if (Hard>21 && Speed>9)
        {
            C.Broken = true;
            C.Weak = .9f;
            C.Leak = FMath::Max(C.Leak,1.5f);
        }
    }

    // A blunt, open nose drags, and the splitter and wing stop doing their work.
    const float Nose = (Zones[FrontLeft]+Zones[Front]+Zones[FrontRight])/3;
    const float Tail = (Zones[RearLeft]+Zones[Rear]+Zones[RearRight])/3;
    float Sides = 0;
    for (int32 Z=SideLeftFront; Z<=SideRightRear; ++Z) Sides += Zones[Z]/4;
    DragShare = FMath::Min(.7f,Nose*.011f+Tail*.003f+Sides*.006f+Zones[Roof]*.006f+(Lost[GlassLeft]+Lost[GlassRight])*.04f);
    FrontAero = FMath::Clamp(Nose/22,0.f,1.f);
    RearAero = Lost[Wing] ? 1.f : FMath::Clamp(Tail/45,0.f,.7f);
}

void UCarDamage::Shock(int32 Wheel,float Impulse)
{
    // Kerbs and landings that use up the whole travel bend the arms a little.
    FCorner& C = Corners[Wheel];
    const float Over = Impulse/220;
    const float Side = Wheel%2 ? 1.f : -1.f;
    C.Camber = FMath::Clamp(C.Camber-Over*.9f,-9.f,8.f);
    C.Toe = FMath::Clamp(C.Toe+Over*.45f*(Wheel<2 ? -1 : 1),-5.f,5.f);
    C.Weak = FMath::Min(.9f,C.Weak+Over*.12f);
    if (C.Weak>.35f) C.Leak = FMath::Max(C.Leak,C.Weak*.08f);
    Blows = FMath::Max(Blows,1);
}

void UCarDamage::OverRev(float Dt,float Rpm)
{
    const float Over = (Rpm-8300)/1000;
    if (Over<=0 || Engine>=.6f) return;
    Engine = FMath::Min(.6f,Engine+Dt*(.02f+.09f*Over*Over));
    if (Engine>.01f) Blows = FMath::Max(Blows,1);
}

void UCarDamage::Shed(ELoose Part,const FVector& Velocity)
{
    if (Lost[Part]) return;
    Lost[Part] = true;
    const bool Pane = Part>=GlassLeft;
    if (Part<=MirrorRight)
    {
        // Mounted as centre, left, right or centre, right, left: tell by where they sit.
        for (auto& Glass : MirrorGlass)
            if (Glass.IsValid() && Glass->GetRelativeLocation().Y*(Part==MirrorRight ? 1 : -1)>60) Glass->SetVisibility(false);
    }
    AActor* Piece = nullptr;
    UProceduralMeshComponent* Shape = nullptr;
    TArray<TTuple<UMaterialInterface*,TArray<FProcMeshVertex>,TArray<uint32>>> Cut;
    FBox Box(ForceInit);
    for (FPanel& Panel : Panels)
    {
        if (!Panel.Mesh.IsValid() || Panel.Glass!=Pane) continue;
        auto& Section = *Panel.Mesh->GetProcMeshSection(Panel.Section);
        const auto& Old = Panel.Fresh.IsEmpty() ? Section.ProcVertexBuffer : Panel.Fresh;
        TArray<uint32> Stay;
        TArray<FProcMeshVertex> Taken;
        TArray<uint32> Faces;
        TMap<uint32,uint32> Named;
        for (int32 T=0; T+2<Section.ProcIndexBuffer.Num(); T+=3)
        {
            const uint32 I[3] = {Section.ProcIndexBuffer[T],Section.ProcIndexBuffer[T+1],Section.ProcIndexBuffer[T+2]};
            if (!Belongs(Part,Old[I[0]].Position,Old[I[1]].Position,Old[I[2]].Position,Old[I[0]].Normal)) { Stay.Append(I,3); continue; }
            for (uint32 V : I)
            {
                const uint32* Known = Named.Find(V);
                if (!Known)
                {
                    Known = &Named.Add(V,Taken.Num());
                    Taken.Add(Section.ProcVertexBuffer[V]);
                    Box += Section.ProcVertexBuffer[V].Position;
                }
                Faces.Add(*Known);
            }
        }
        if (Faces.IsEmpty()) continue;
        if (Panel.Fresh.IsEmpty()) { Panel.Fresh = Section.ProcVertexBuffer; Panel.Indices = Section.ProcIndexBuffer; }
        Section.ProcIndexBuffer = MoveTemp(Stay);
        Panel.Dirty = true;
        if (!Pane) Cut.Emplace(Panel.Mesh->GetMaterial(Panel.Section),MoveTemp(Taken),MoveTemp(Faces));
    }
    if (!Box.IsValid || Quiet) return;
    const FTransform& Body = GetOwner()->GetActorTransform();
    const FVector Middle = Box.GetCenter();
    if (Pane)
    {
        // Tempered glass crumbles at once.
        if (auto* M = Mess())
            for (int32 I=0; I<8; ++I)
                M->Scatter(Body.TransformPosition(FVector(FMath::RandPointInBox(Box))+Offset),Velocity.GetSafeNormal()*.5,GetOwner()->GetVelocity(),95,ACrashShards::Glass,20);
        if (Sound) Sound->Glass.Store(1.f);
        return;
    }
    Piece = GetWorld()->SpawnActor<AActor>();
    if (!Piece) return;
    auto* Hull = NewObject<UBoxComponent>(Piece);
    Hull->InitBoxExtent(Box.GetExtent().ComponentMax(FVector(3)));
    Hull->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Hull->SetCollisionObjectType(ECC_PhysicsBody);
    // It lies on the ground but never throws a car about.
    Hull->SetCollisionResponseToAllChannels(ECR_Ignore);
    Hull->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);
    Hull->SetCollisionResponseToChannel(ECC_WorldDynamic,ECR_Block);
    Piece->SetRootComponent(Hull);
    Hull->SetWorldLocationAndRotation(Body.TransformPosition(Middle+Offset),Body.GetRotation());
    Hull->SetSimulatePhysics(true);
    Hull->SetAngularDamping(.6f);
    Hull->RegisterComponent();
    Hull->SetMassOverrideInKg(NAME_None,Part==Wing ? 9 : 2);
    Shape = NewObject<UProceduralMeshComponent>(Piece);
    Shape->SetupAttachment(Hull);
    Shape->SetRelativeLocation(-Middle);
    Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Shape->RegisterComponent();
    for (auto& [Finish,Points,Faces] : Cut)
    {
        FProcMeshSection Section;
        Section.ProcVertexBuffer = MoveTemp(Points);
        Section.ProcIndexBuffer = MoveTemp(Faces);
        for (const auto& V : Section.ProcVertexBuffer) Section.SectionLocalBox += V.Position;
        const int32 Index = Shape->GetNumSections();
        Shape->SetProcMeshSection(Index,Section);
        Shape->SetMaterial(Index,Finish);
    }
    Hull->SetPhysicsLinearVelocity(Velocity);
    Hull->SetPhysicsAngularVelocityInDegrees(FMath::VRand()*300);
    Debris.Add(Piece);
}

void UCarDamage::Crack(const FVector& At,float Reach)
{
    const bool First = Windscreen<=0;
    Windscreen = FMath::Min(2.f,FMath::Max(Windscreen,Reach));
    if (Sound && First) Sound->Glass.Store(.5f);
    // The plastic sheet inside holds the pane together, but splinters jump off its face.
    if (auto* M = First ? Mess() : nullptr)
        M->Scatter(GetOwner()->GetActorTransform().TransformPosition(At+Offset+FVector(6,0,4)),GetOwner()->GetActorForwardVector(),GetOwner()->GetVelocity(),50,ACrashShards::Glass,14);
    for (FPanel& Panel : Panels)
    {
        if (!Panel.Glass || !Panel.Mesh.IsValid()) continue;
        auto& Section = *Panel.Mesh->GetProcMeshSection(Panel.Section);
        if (Panel.Fresh.IsEmpty()) { Panel.Fresh = Section.ProcVertexBuffer; Panel.Indices = Section.ProcIndexBuffer; }
        bool Found = false;
        for (int32 I=0; I<Panel.Fresh.Num(); ++I)
        {
            const auto& Old = Panel.Fresh[I];
            if (Old.Position.X<24 || FMath::Abs(Old.Normal.Y)>.6) continue;
            auto& V = Section.ProcVertexBuffer[I];
            // The material draws the star from its centre, given in centimetres over the glass.
            if (First) V.UV1 = FVector2D(Old.Position.Y-At.Y,(Old.Position.Z-At.Z)*1.55);
            V.Color.R = uint8(255*(1-Windscreen/2));
            Found = true;
        }
        Panel.Dirty |= Found;
    }
}

void UCarDamage::Show()
{
    TSet<UProceduralMeshComponent*> Done;
    for (FPanel& Panel : Panels)
    {
        if (!Panel.Dirty || !Panel.Mesh.IsValid()) continue;
        Panel.Dirty = false;
        bool Already = false;
        Done.Add(Panel.Mesh.Get(),&Already);
        // One section handed back in place rebuilds bounds and render data for the whole mesh.
        if (!Already) Panel.Mesh->SetProcMeshSection(Panel.Section,*Panel.Mesh->GetProcMeshSection(Panel.Section));
        Bare(Panel.Mesh.Get(),true);
    }
}

double UCarDamage::Displaced(FVector Local) const
{
    const FVector P = Local-Offset;
    double Best = 1e9, Moved = 0;
    for (const FPanel& Panel : Panels)
        if (Panel.Paint && Panel.Mesh.IsValid() && !Panel.Fresh.IsEmpty())
        {
            const auto& Now = Panel.Mesh->GetProcMeshSection(Panel.Section)->ProcVertexBuffer;
            for (int32 I=0; I<Now.Num(); ++I)
                if (const double Away = FVector::DistSquared(Panel.Fresh[I].Position,P); Away<Best)
                {
                    Best = Away;
                    Moved = FVector::Dist(Panel.Fresh[I].Position,Now[I].Position);
                }
        }
    return Moved;
}

void UCarDamage::Repair()
{
    for (FPanel& Panel : Panels)
    {
        if (Panel.Fresh.IsEmpty() || !Panel.Mesh.IsValid()) continue;
        auto& Section = *Panel.Mesh->GetProcMeshSection(Panel.Section);
        Section.ProcVertexBuffer = MoveTemp(Panel.Fresh);
        Section.ProcIndexBuffer = MoveTemp(Panel.Indices);
        Section.SectionLocalBox = FBox(ForceInit);
        for (const auto& V : Section.ProcVertexBuffer) Section.SectionLocalBox += V.Position;
        Panel.Fresh.Reset();
        Panel.Indices.Reset();
        Panel.Dirty = true;
    }
    Show();
    for (const auto& Pair : Covers) if (Pair.Key.IsValid()) Bare(Pair.Key.Get(),false);
    for (auto& Glass : MirrorGlass) if (Glass.IsValid()) Glass->SetVisibility(true);
    for (AActor* Piece : Debris) if (Piece) Piece->Destroy();
    Debris.Reset();
    if (Shards) Shards->Destroy();
    Shards = nullptr;
    for (FCorner& C : Corners) C = {};
    for (float& Z : Zones) Z = 0;
    for (bool& L : Lamps) L = false;
    for (bool& L : Lost) L = false;
    Radiator = Intercooler = Engine = DragShare = FrontAero = RearAero = Windscreen = Worst = 0;
    Blows = 0;
    Hits.Reset();
    Pulse = {};
}

UCarDamage::FRecord UCarDamage::Record() const
{
    static_assert(ZoneCount==UE_ARRAY_COUNT(FRecord::Zones) && LooseCount==UE_ARRAY_COUNT(FRecord::Lost));
    FRecord Out;
    Out.Hits = Hits;
    for (int32 I=0; I<4; ++I) Out.Corners[I] = Corners[I], Out.Lamps[I] = Lamps[I];
    for (int32 I=0; I<ZoneCount; ++I) Out.Zones[I] = Zones[I];
    for (int32 I=0; I<LooseCount; ++I) Out.Lost[I] = Lost[I];
    Out.Radiator = Radiator; Out.Intercooler = Intercooler; Out.Engine = Engine;
    Out.DragShare = DragShare; Out.FrontAero = FrontAero; Out.RearAero = RearAero;
    Out.Windscreen = Windscreen; Out.Worst = Worst; Out.Blows = Blows;
    return Out;
}

void UCarDamage::Restore(const FRecord& From)
{
    if (Panels.IsEmpty()) Waiting = From;
    if (Any() || !Hits.IsEmpty()) Repair();
    Quiet = true;
    for (const FHit& Hit : From.Hits)
    {
        Dent(Hit.Crush);
        if (Hit.Dents) Suffer(Hit.Crush,Hit.Speed,Hit.At);
    }
    for (int32 I=0; I<LooseCount; ++I) if (From.Lost[I]) Shed(ELoose(I),FVector::ZeroVector);
    Show();
    Quiet = false;
    Hits = From.Hits;
    // What has been mended since the dents were made counts, not what they did.
    for (int32 I=0; I<4; ++I) Corners[I] = From.Corners[I], Lamps[I] = From.Lamps[I];
    for (int32 I=0; I<ZoneCount; ++I) Zones[I] = From.Zones[I];
    Radiator = From.Radiator; Intercooler = From.Intercooler; Engine = From.Engine;
    DragShare = From.DragShare; FrontAero = From.FrontAero; RearAero = From.RearAero;
    Windscreen = From.Windscreen; Worst = From.Worst; Blows = From.Blows;
}

void UCarDamage::Patch()
{
    for (FCorner& C : Corners) C = {};
    Radiator = Intercooler = Engine = 0;
}

bool UCarDamage::Mechanical() const
{
    for (const FCorner& C : Corners) if (C.Hurt()) return true;
    return Radiator>0 || Intercooler>0 || Engine>0 || DragShare>.02f || RearAero>.05f || FrontAero>.05f;
}

void UCarDamage::Publish(FR34Damage& Out) const
{
    for (int32 I=0; I<4; ++I)
    {
        const FCorner& C = Corners[I];
        Out.Toe[I] = C.Toe;
        Out.Camber[I] = C.Broken ? C.Camber+7 : C.Camber;
        Out.Weak[I] = C.Weak;
        Out.Rub[I] = C.Rub+(C.Broken ? 700 : 0);
        Out.Gas[I] = C.Gas;
        Out.Broken[I] = C.Broken;
    }
    Out.Drag = 1+DragShare-(Lost[Wing] ? .03f : 0);
    Out.Front = 1-FrontAero;
    Out.Rear = 1-RearAero;
}

TArray<FString> UCarDamage::Faults() const
{
    TArray<FString> Out;
    if (Engine>=.95f) Out.Add(TEXT("Engine wrecked"));
    else if (Engine>.03f) Out.Add(FString::Printf(TEXT("Engine %.0f%%"),100-Engine*100));
    if (Radiator>.03f) Out.Add(TEXT("Radiator leaking"));
    if (Intercooler>.03f) Out.Add(FString::Printf(TEXT("Intercooler %.0f%%"),100-Intercooler*100));
    const TCHAR* Names[] = {TEXT("FL"),TEXT("FR"),TEXT("RL"),TEXT("RR")};
    for (int32 I=0; I<4; ++I)
    {
        const FCorner& C = Corners[I];
        if (C.Broken) Out.Add(FString::Printf(TEXT("%s suspension broken"),Names[I]));
        else if (C.Gas<.9f) Out.Add(FString::Printf(TEXT("%s tyre going flat"),Names[I]));
        else if (C.Hurt()) Out.Add(FString::Printf(TEXT("%s bent: toe %+.1f camber %+.1f"),Names[I],C.Toe,C.Camber));
    }
    if (Lost[Wing]) Out.Add(TEXT("Rear wing lost"));
    return Out;
}

void UCarDamage::DrawHud(AHUD& Hud,float X,float Y) const
{
    // The car from above: every panel by how far it is crushed, every wheel by how bent it is.
    Hud.DrawRect(FLinearColor(.005f,.017f,.034f,.82f),X,Y,112,176);
    auto Ink = [](float Bad)
    {
        const FLinearColor Fine(.10f,.16f,.20f), Warn(.85f,.55f,.02f), Gone(.85f,.03f,.02f);
        return Bad<=.01f ? Fine : Bad<.5f ? FMath::Lerp(FLinearColor(.45f,.42f,.08f),Warn,Bad*2) : FMath::Lerp(Warn,Gone,FMath::Min(1.f,Bad*2-1));
    };
    auto Zone = [&](EZone Z,float Full,float A,float B,float W,float H) { Hud.DrawRect(Ink(Zones[Z]/Full),X+A,Y+B,W,H); };
    Zone(FrontLeft,28,30,12,16,12); Zone(Front,28,47,8,18,14); Zone(FrontRight,28,66,12,16,12);
    Hud.DrawRect(Ink(FMath::Max(Radiator,Intercooler)),X+42,Y+25,28,5);
    Hud.DrawRect(Ink(Engine),X+42,Y+32,28,22);
    Zone(SideLeftFront,16,30,58,7,38); Zone(SideLeftRear,16,30,98,7,38);
    Zone(SideRightFront,16,75,58,7,38); Zone(SideRightRear,16,75,98,7,38);
    Zone(Roof,14,42,70,28,48);
    Zone(RearLeft,28,30,148,16,12); Zone(Rear,28,47,150,18,14); Zone(RearRight,28,66,148,16,12);
    Hud.DrawRect(Ink(RearAero),X+34,Y+142,44,4);
    for (int32 I=0; I<4; ++I)
    {
        const FCorner& C = Corners[I];
        const float Bad = C.Broken ? 1 : FMath::Clamp(FMath::Max(FMath::Abs(C.Toe)/5+C.Weak*.6f+C.Rub/400,1.3f*(1-C.Gas)),0.f,1.f);
        const float Middle = X+(I%2 ? 93 : 19), Up = Y+(I<2 ? 32 : 116);
        // Drawn as steered by the damage, so a bent wheel looks bent.
        const float Lean = FMath::Sin(FMath::DegreesToRadians((I%2 ? -1 : 1)*C.Toe*3))*14;
        for (int32 S=0; S<7; ++S) Hud.DrawRect(Ink(Bad),Middle-5+Lean*(3-S)/3,Up+S*4,10,4);
    }
}

ACrashShards* UCarDamage::Mess()
{
    if (Quiet) return nullptr;
    if (!Shards)
    {
        FActorSpawnParameters How;
        How.ObjectFlags |= RF_Transient;
        Shards = GetWorld()->SpawnActor<ACrashShards>(How);
        if (!Shards) return nullptr;
        Shards->Car = GetOwner();
        if (const auto* Car = Cast<ASkyline>(GetOwner()); Car && Car->Paint.A>0) Shards->Paint = Car->Paint;
    }
    return Shards;
}

void UCarDamage::Advance(float Dt,float Speed,bool Running,float Coolant)
{
    for (FCorner& C : Corners)
        if (C.Leak>0) C.Gas = FMath::Max(.32f,C.Gas-C.Leak*Dt*.3f);
    if (Sound) Sound->Scrape.Store(Sound->Scrape.Load()*FMath::Exp(-14*Dt));
    if (!Any()) return;
    // Pieces that have come to rest stay as scenery and no longer trip the wheels.
    for (AActor* Piece : Debris)
        if (Piece && Piece->GetGameTimeSinceCreation()>3)
            if (auto* Hull = Cast<UBoxComponent>(Piece->GetRootComponent()); Hull && Hull->IsSimulatingPhysics()
                && (Hull->GetPhysicsLinearVelocity().Size()<20 || Piece->GetGameTimeSinceCreation()>8))
            {
                Hull->SetSimulatePhysics(false);
                Hull->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            }
    // Coolant boils off the exhaust side of a holed radiator; a hurt engine burns oil.
    const float Steam = Radiator>.03f && Coolant>70 ? .25f+Radiator : 0, Burn = Running && Engine>.3f ? Engine : 0;
    auto* Trace = GetOwner()->FindComponentByClass<UTyreTrace>();
    if (Trace && FApp::CanEverRender() && (Steam>0 || Burn>0))
    {
        const FTransform& Body = GetOwner()->GetActorTransform();
        const FVector Going = GetOwner()->GetVelocity();
        if (const double Now = GetWorld()->GetTimeSeconds(); Now>Due)
        {
            Due = Now+.09/FMath::Clamp(Steam+Burn,.3f,1.5f);
            const bool Oil = Burn>0 && FMath::FRand()<Burn/(Burn+Steam);
            Trace->Smoke(Body.TransformPosition(FVector(FMath::FRandRange(135.,190.),FMath::FRandRange(-45.,45.),72)+Offset),
                Going*.45+FVector(0,0,110)+FMath::VRand()*35,FMath::FRandRange(190.f,330.f),FMath::FRandRange(1.5f,2.9f),
                Oil ? .75f : .5f,Oil ? .82f : 0.f,70);
        }
        // Oil on a hot manifold catches fire in the end.
        if (Burn>.82f) Trace->Burn(Body.TransformPosition(FVector(150,-20,78)+Offset),Going,.55f,(Burn-.82f)/.18f*.6f+.4f,FlameDue,Dt);
    }

}
