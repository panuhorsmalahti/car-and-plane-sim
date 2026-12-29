// Cars on the real roads around the player: they choose their way at every junction, give way, and pass where there is room.
#include "HelsinkiTraffic.h"
#include "Land.h"
#include "Algo/BinarySearch.h"
#include "Components/BoxComponent.h"
#include "Components/MeshComponent.h"

namespace
{
    FIntPoint Knot(const FVector& P) { return {FMath::RoundToInt32(P.X/100),FMath::RoundToInt32(P.Y/100)}; }
    constexpr double RingNear = 9000, RingFar = 70000, RingLost = 95000, ViewCeiling = 900;
    FVector Bow(const FVector* C,double T) { return FMath::Lerp(FMath::Lerp(C[0],C[1],T),FMath::Lerp(C[1],C[2],T),T); }
}

const AHelsinkiTraffic::FRoute& AHelsinkiTraffic::Route(int32 Way)
{
    if (const auto* Known = Routes.Find(Way)) return *Known;
    if (Routes.Num()>4000) Routes.Reset();
    auto& R = Routes.Add(Way);
    const auto& P = Land->Ways()[Way].Points;
    R.Arc.Add(0);
    for (int32 I=1; I<P.Num(); ++I) R.Arc.Add(R.Arc.Last()+FMath::Max(1.,FVector::Dist(P[I],P[I-1])));
    return R;
}

FVector AHelsinkiTraffic::On(int32 Way,bool Back,double S,FVector* Course)
{
    const auto& Arcs = Route(Way).Arc;
    const auto& P = Land->Ways()[Way].Points;
    const double D = Back ? Arcs.Last()-S : S;
    const int32 I = FMath::Clamp(int32(Algo::UpperBound(Arcs,D)),1,Arcs.Num()-1);
    if (Course) *Course = (P[I]-P[I-1]).GetSafeNormal()*(Back ? -1 : 1);
    return FMath::Lerp(P[I-1],P[I],FMath::Clamp((D-Arcs[I-1])/(Arcs[I]-Arcs[I-1]),0.,1.));
}

// From the middle of the road to its own lane, to the right.
double AHelsinkiTraffic::Offset(int32 Way) const
{
    const auto& W = Land->Ways()[Way];
    return W.OneWay && W.Width<650 ? 0 : W.Width/4;
}

double AHelsinkiTraffic::Limit(int32 Way) const
{
    const double Kmh[] = {100,80,60,60,50,50,30};
    return Kmh[FMath::Min<int32>(Land->Ways()[Way].Grade,6)]*27.78;
}

bool AHelsinkiTraffic::Choose(FCar& Car)
{
    const auto& Ways = Land->Ways();
    const FVector End = Car.Back ? Ways[Car.Way].Points[0] : Ways[Car.Way].Points.Last();
    FVector Course;
    On(Car.Way,Car.Back,Along(Car.Way)-1,&Course);
    struct FOption { int32 Key; double Weight; };
    TArray<FOption> Options;
    double Sum = 0;
    if (const auto* Ends = Junctions.Find(Knot(End)))
        for (int32 Key : *Ends)
        {
            const int32 Way = Key/2;
            const bool Back = Key%2!=0;
            if (Way==Car.Way || (Ways[Way].OneWay && Back) || Land->Own(FVector2D(On(Way,Back,Along(Way))),500)) continue;
            FVector Out;
            On(Way,Back,1,&Out);
            const double Straight = Course|Out;
            if (Straight<-.8) continue;
            // Most stay on the larger road.
            const double Weight = (Straight>.8 ? 3 : 1)*(7.5-FMath::Min<double>(Ways[Way].Grade,6))/2;
            Options.Add({Key,Weight});
            Sum += Weight;
        }
    if (Options.IsEmpty())
    {
        if (Ways[Car.Way].OneWay) return false;
        Car.Next = Car.Way;             // a dead end: turn round
        Car.NextBack = !Car.Back;
    }
    else
    {
        double Pick = Luck.FRand()*Sum;
        for (const auto& Option : Options)
        {
            Car.Next = Option.Key/2;
            Car.NextBack = Option.Key%2!=0;
            if ((Pick -= Option.Weight)<=0) break;
        }
    }
    Bend(Car);
    return true;
}

// The way across the junction, from the end of one lane to the start of the next.
void AHelsinkiTraffic::Bend(FCar& Car)
{
    const double Long = Along(Car.Way), Trim = FMath::Min(ViewCeiling,Long*.4), TrimNext = FMath::Min(ViewCeiling,Along(Car.Next)*.4);
    FVector A, B;
    const FVector P = On(Car.Way,Car.Back,Long-Trim,&A), Q = On(Car.Next,Car.NextBack,TrimNext,&B);
    Car.Curve[0] = P+FVector(-A.Y,A.X,0)*(Offset(Car.Way)-Car.Side);
    Car.Curve[2] = Q+FVector(-B.Y,B.X,0)*Offset(Car.Next);
    // Their tangents meet at the control point, unless they are nearly parallel.
    const double Cross = A.X*B.Y-A.Y*B.X;
    const FVector Off = Car.Curve[2]-Car.Curve[0];
    const double T = FMath::Abs(Cross)>.15 ? (Off.X*B.Y-Off.Y*B.X)/Cross : 0;
    Car.Curve[1] = T>50 && T<Off.Size2D()*1.6 ? Car.Curve[0]+A*T : (Car.Curve[0]+Car.Curve[2])/2+(A-B)*Off.Size2D()*.25;
    Car.Curve[1].Z = (Car.Curve[0].Z+Car.Curve[2].Z)/2;
    Car.Bend = 0;
    for (int32 I=1; I<=8; ++I) Car.Bend += FVector::Dist(Bow(Car.Curve,(I-1)/8.),Bow(Car.Curve,I/8.));
    Car.Bend = FMath::Max(Car.Bend,50.);
}

// Puts a car on some road in the ring around the player.
bool AHelsinkiTraffic::Settle(FCar& Car,bool Anywhere)
{
    for (int32 Try=0; Try<6; ++Try)
    {
        const double Turn = Luck.FRandRange(0,UE_DOUBLE_TWO_PI), Far = Luck.FRandRange(Anywhere ? RingNear : RingFar*.45,RingFar);
        const FVector2D Aim = FVector2D(Viewer)+FVector2D(FMath::Cos(Turn),FMath::Sin(Turn))*Far;
        if (!Land->Beyond(Aim)) continue;
        TArray<int32> Found;
        Land->Near(Aim,100,Found);
        if (Found.IsEmpty()) continue;
        // The larger road of two.
        int32 Way = Found[Luck.RandHelper(Found.Num())];
        for (int32 K=0; K<3; ++K) if (const int32 Other = Found[Luck.RandHelper(Found.Num())]; Land->Ways()[Other].Grade<Land->Ways()[Way].Grade) Way = Other;
        const double Long = Along(Way);
        if (Long<3000) continue;
        const bool Back = !Land->Ways()[Way].OneWay && Luck.FRand()<.5f;
        const double S = Luck.FRandRange(float(ViewCeiling),float(Long-ViewCeiling));
        FVector Course;
        const FVector P = On(Way,Back,S,&Course)+FVector(-Course.Y,Course.X,0)*Offset(Way);
        const double Away = FVector::Dist2D(P,Viewer);
        if (Away<RingNear || Away>RingLost || Land->Own(FVector2D(P),500)) continue;
        bool Room = true;
        for (const FCar& Other : Cars) Room &= &Other==&Car || !Other.Body || FVector::DistSquared(Other.Body->GetComponentLocation(),P)>FMath::Square(1800.);
        if (!Room) continue;
        Car.Way = Way; Car.Back = Back; Car.S = S; Car.Side = Car.Aim = Car.Wait = 0;
        Car.Next = -1;
        Car.Speed = Limit(Way)*.8;
        return true;
    }
    return false;
}

int32 AHelsinkiTraffic::Abroad() const
{
    int32 Count = 0;
    for (const FCar& Car : Cars) Count += Car.Way>=0;
    return Count;
}

bool AHelsinkiTraffic::Clear(const FCar& Car,double Reach,double Time,const TArray<FVector>& Obstacles) const
{
    const FTransform& Mine = Car.Body->GetComponentTransform();
    const FVector From = Mine.GetLocation(), Ahead = Mine.GetUnitAxis(EAxis::X);
    for (const FCar& Other : Cars)
    {
        if (&Other==&Car || !Other.Body) continue;
        const FVector Off = Other.Body->GetComponentLocation()-From;
        const double Along_ = Off|Ahead, Away = (Off-Ahead*Along_).Size2D();
        if (FMath::Abs(Off.Z)>600) continue;
        const double Way = Other.Body->GetForwardVector()|Ahead;
        // Whoever comes the other way, and whoever is already passing.
        if (Way<-.5 && Along_>-500 && Along_<Reach+Other.Speed*Time+1500 && Away<900) return false;
        if (Way>.5 && Other.Aim>0 && Along_>-4500 && Along_<Reach && Away<700) return false;
    }
    for (const FVector& P : Obstacles)
    {
        const FVector Off = P-From;
        const double Along_ = Off|Ahead, Left_ = -(Off|Mine.GetUnitAxis(EAxis::Y));
        if (FMath::Abs(Off.Z)<600 && Along_>-1200 && Along_<Reach+2200*Time && Left_>240 && Left_<950) return false;
    }
    return true;
}

void AHelsinkiTraffic::Roam(double Frame,double Wetness,const TArray<FVector>& Obstacles)
{
    if (Junctions.IsEmpty())
    {
        const auto& Ways = Land->Ways();
        for (int32 I=0; I<Ways.Num(); ++I)
        {
            Junctions.FindOrAdd(Knot(Ways[I].Points[0])).Add(I*2);
            Junctions.FindOrAdd(Knot(Ways[I].Points.Last())).Add(I*2+1);
        }
    }
    const bool Jumped = FVector::Dist2D(Viewer,RoamSeen)>40000;
    RoamSeen = Viewer;
    // Nobody sees cars from high up.
    const bool High = Viewer.Z-Land->Height(FVector2D(Viewer))>90000;
    int32 Settling = Jumped ? Roaming : 2;
    for (int32 I=Loop; I<Cars.Num(); ++I)
    {
        FCar& Car = Cars[I];
        if (Car.Way>=0 && (High || FVector::Dist2D(CarPosition(I),Viewer)>RingLost))
        {
            Car.Way = -1;
            Car.Speed = 0;
            Car.Body->SetWorldLocation(FVector(I*1000.,3e6,-90000));
        }
        if (Car.Way<0 && !High && Settling>0)
        {
            --Settling;
            Settle(Car,Jumped);
        }
    }
    // Who is on each road, by direction.
    TMap<int32,TArray<int32>> Lanes;
    for (int32 I=Loop; I<Cars.Num(); ++I) if (Cars[I].Way>=0) Lanes.FindOrAdd(Cars[I].Way*2+Cars[I].Back).Add(I);

    for (int32 I=Loop; I<Cars.Num(); ++I)
    {
        FCar& Car = Cars[I];
        if (Car.Way<0) continue;
        const FVector Position = CarPosition(I);
        const bool Distant = FVector::DistSquared(Viewer,Position)>FMath::Square(25000.);
        Car.Accumulated += Frame;
        if (Distant && Car.Accumulated<.066) continue;
        const double Dt = FMath::Min(Car.Accumulated,.1);
        Car.Accumulated = 0;
        ++RoadUpdates;
        if (Car.Next<0 && !Choose(Car)) { Car.Way = -1; Car.Body->SetWorldLocation(FVector(I*1000.,3e6,-90000)); continue; }
        const auto& Way = Land->Ways()[Car.Way];
        const double Long = Along(Car.Way), Trim = FMath::Min(ViewCeiling,Long*.4), End = Long-Trim;
        const bool Crossing = Car.S>End;
        const double Braking = FMath::Max(290.,420-160*Wetness);
        double Target = (Crossing ? FMath::Min(Limit(Car.Way),Limit(Car.Next)) : Limit(Car.Way))*(.86+.028*(I%9))*(1-.2*Wetness);

        // Bends ahead, and the turn at the junction.
        FVector A, B, C;
        On(Car.Way,Car.Back,FMath::Min(Car.S+200,Long-1),&A);
        const double Look = FMath::Clamp(Car.Speed*2.2,1200.,6000.);
        On(Car.Way,Car.Back,FMath::Min(Car.S+Look*.5,Long-1),&B);
        On(Car.Way,Car.Back,FMath::Min(Car.S+Look,Long-1),&C);
        const double Turn = FMath::Acos(FMath::Clamp(FMath::Min(A|B,B|C),-1.,1.));
        if (Turn>.05) Target = FMath::Min(Target,FMath::Sqrt(320*(1-.4*Wetness)*FMath::Max(900.,Look*.5/Turn)));
        FVector In, Out;
        On(Car.Way,Car.Back,Long-1,&In);
        On(Car.Next,Car.NextBack,1,&Out);
        const double Angle = FMath::Acos(FMath::Clamp(In|Out,-1.,1.));
        const double Through = Angle<.25 ? Limit(Car.Next) : FMath::Clamp(1500-900*Angle,330.,1300.);
        Target = FMath::Min(Target,FMath::Sqrt(FMath::Square(Through)+2*Braking*.7*FMath::Max(0.,End-Car.S)));
        const double Side = In.X*Out.Y-In.Y*Out.X;
        Car.Blink = Car.Aim>Car.Side+40 ? -1.f : Car.Aim<Car.Side-40 ? 1.f : Angle>.5 && End-Car.S<4500 ? (Side>0 ? 1.f : -1.f) : 0.f;

        // The car ahead, on this road or the next.
        double Gap = 1e9, Ahead = 1e9;
        auto Follow = [&](int32 Key,double Extra)
        {
            if (const auto* On_ = Lanes.Find(Key))
                for (int32 J : *On_)
                {
                    const FCar& Other = Cars[J];
                    if (J==I || FMath::Abs(Other.Side-Car.Side)>200 && FMath::Abs(Other.Side-Car.Aim)>200) continue;
                    const double Off = Other.S+Extra-Car.S;
                    if (Off>0 && Off-620<Gap) { Gap = Off-620; Ahead = Other.Speed; }
                }
        };
        Follow(Car.Way*2+Car.Back,0);
        if (Long-Car.S<12000) Follow(Car.Next*2+Car.NextBack,Long+(Car.Bend-Trim-FMath::Min(ViewCeiling,Along(Car.Next)*.4)));
        const double Open = Gap, Lead = Ahead;

        // Give way: to larger roads, to the right among equals, to whoever is already crossing, and to oncoming cars when turning left.
        if (!Crossing && End-Car.S<3500 && Car.Next!=Car.Way)
        {
            const FIntPoint Here = Knot(Car.Back ? Way.Points[0] : Way.Points.Last());
            bool Yield = false;
            for (int32 J=Loop; J<Cars.Num() && !Yield; ++J)
            {
                const FCar& Other = Cars[J];
                if (J==I || Other.Way<0 || Other.Next<0 || (Other.Way==Car.Way && Other.Back==Car.Back)) continue;
                const auto& Theirs = Land->Ways()[Other.Way];
                if (Knot(Other.Back ? Theirs.Points[0] : Theirs.Points.Last())!=Here) continue;
                const double Left_ = Along(Other.Way)-FMath::Min(ViewCeiling,Along(Other.Way)*.4)-Other.S;
                const bool Inside = Left_<0;
                if (!Inside && Left_>FMath::Max(1500.,Other.Speed*3.2)) continue;
                double Meet = 1e30;
                for (int32 K=0; K<=6; ++K) for (int32 L=0; L<=6; ++L) Meet = FMath::Min(Meet,FVector::DistSquared2D(Bow(Car.Curve,K/6.),Bow(Other.Curve,L/6.)));
                if (Meet>FMath::Square(330.)) continue;
                FVector From;
                On(Other.Way,Other.Back,Along(Other.Way)-1,&From);
                const double Cross = In.X*From.Y-In.Y*From.X;       // below 0: they come from the right
                const bool Opposite = (In|From)<-.7;
                const bool Theirs_ = Theirs.Grade!=Way.Grade ? Theirs.Grade<Way.Grade : Opposite ? Side<-.3 : Cross<0;
                Yield = Inside || (Theirs_ && Car.Wait<7);
            }
            if (Yield) { Gap = FMath::Min(Gap,End-Car.S-120); if (Car.Speed<40) Car.Wait += Dt; }
            else if (Car.Speed>200) Car.Wait = 0;
        }

        // The player and people on foot, along the lane rather than straight ahead.
        for (const FVector& P : Obstacles)
        {
            if (FVector::DistSquared2D(P,Position)>FMath::Square(8000.) || FMath::Abs(P.Z-Position.Z)>500) continue;
            for (double Step=0; Step<=7500 && Step<Gap+500; Step+=150)
            {
                const double S = Car.S+Step;
                FVector Course, Q;
                if (S<=End) { Q = On(Car.Way,Car.Back,S,&Course); Q += FVector(-Course.Y,Course.X,0)*(Offset(Car.Way)-Car.Side); }
                else if (S<End+Car.Bend) Q = Bow(Car.Curve,(S-End)/Car.Bend);
                else { Q = On(Car.Next,Car.NextBack,S-End-Car.Bend+FMath::Min(ViewCeiling,Along(Car.Next)*.4),&Course); Q += FVector(-Course.Y,Course.X,0)*Offset(Car.Next); }
                if (FVector::DistSquared2D(Q,P)<FMath::Square(260.)) { Gap = FMath::Min(Gap,Step-430); break; }
            }
        }

        // Pass: in the second lane of a one-way road, or on the other side of a wide straight one.
        const bool Lanes2 = Way.OneWay && Way.Width>=650;
        const double Over = Lanes2 ? Way.Width/2 : Way.Width/2;
        const double Fast = Target*1.1, Closing = Fast-Lead;
        Car.Itch = Car.Itch<0 || (Open<4000 && Closing>150) ? Car.Itch+Dt : 0;
        if (Car.Aim==0 && Car.Side<20 && !Crossing)
        {
            if (Car.Itch>(Lanes2 ? 1 : 3)+I%4 && Open<3500 && Open>250 && Closing>150 && Way.Width>=600 && Way.Grade<=FLand::Tertiary)
            {
                const double Time = (Open+620+1300)/Closing, Reach = Time*Fast;
                if (Lanes2 ? End-Car.S>3000 : (Reach<End-Car.S-1500 && Turn<.08 && (In|A)>.97 && Clear(Car,Reach,Time,Obstacles))) { Car.Aim = Over; Car.Itch = -12; ++Passes; }
            }
        }
        else if (Car.Aim>0)
        {
            Target *= 1.1;
            bool Room = true;
            for (int32 J : Lanes.FindOrAdd(Car.Way*2+Car.Back))
                if (J!=I && Cars[J].Side<200 && Cars[J].S-Car.S>-900 && Cars[J].S-Car.S<(Lanes2 ? 2500 : 800)) Room = false;
            if ((Room && Car.Side>Over*.8) || End-Car.S<2500) Car.Aim = 0;
        }
        const double Slid = FMath::FInterpConstantTo(Car.Side,Car.Aim,Dt,FMath::Clamp(Car.Speed*.13,40.,200.))-Car.Side;
        if (!Crossing) Car.Side += Slid;

        // Following: brake for what is slower, stop short of what stands.
        if (Gap<1e8)
        {
            const double Theirs = Gap==Open ? Lead : 0;
            Target = FMath::Min(Target,FMath::Sqrt(Theirs*Theirs*.9+2*Braking*.8*FMath::Max(0.,Gap-Car.Speed*.55)));
        }
        if (Target<Car.Speed-Braking*Dt*.3) Car.Slowing = .35; else Car.Slowing -= Dt;
        Car.Speed = FMath::Clamp(Target,Car.Speed-Braking*1.5*Dt,Car.Speed+210*Dt);
        const double Travel = FMath::Min(Car.Speed*Dt,FMath::Max(0.,Gap+150));
        if (Travel<Car.Speed*Dt) Car.Speed = 0;
        Car.S += Travel;

        FVector Course, P;
        if (Car.S>=End+Car.Bend)
        {
            // Onto the next road.
            const double Rest = Car.S-End-Car.Bend;
            const int32 Before = Car.Way;
            Car.Way = Car.Next; Car.Back = Car.NextBack;
            Car.S = FMath::Min(ViewCeiling,Along(Car.Way)*.4)+Rest;
            Car.Side = Car.Aim = Car.Wait = 0;
            Car.Next = -1;
            Turns += Before!=Car.Way;
            if (!Choose(Car)) { Car.Way = -1; Car.Body->SetWorldLocation(FVector(I*1000.,3e6,-90000)); continue; }
        }
        if (Car.S<=Along(Car.Way)-FMath::Min(ViewCeiling,Along(Car.Way)*.4))
        {
            P = On(Car.Way,Car.Back,Car.S,&Course);
            P += FVector(-Course.Y,Course.X,0)*(Offset(Car.Way)-Car.Side);
            // Ease the corners between the straight pieces.
            FVector Later;
            On(Car.Way,Car.Back,Car.S+260,&Later);
            Course = (Course+Later).GetSafeNormal();
            if (Car.Speed>80) Course = (Course-FVector(-Course.Y,Course.X,0)*(Slid/Dt/Car.Speed)).GetSafeNormal();
        }
        else
        {
            const double T = (Car.S-(Along(Car.Way)-FMath::Min(ViewCeiling,Along(Car.Way)*.4)))/Car.Bend;
            P = Bow(Car.Curve,T);
            Course = (Bow(Car.Curve,FMath::Min(1.,T+.05))-Bow(Car.Curve,FMath::Max(0.,T-.05))).GetSafeNormal();
        }
        const FQuat Now = Car.Body->GetComponentQuat(), Wanted = Course.Rotation().Quaternion();
        Car.Body->SetWorldLocationAndRotation(P+FVector(0,0,72),FVector::DistSquared(P,Position)>FMath::Square(1500.) ? Wanted : FQuat::Slerp(Now,Wanted,FMath::Min(1.,Dt*7)));
        if (!Distant)
        {
            Car.Turn = FMath::Fmod(Car.Turn+FMath::RadiansToDegrees(Travel/31.6),360.);
            for (USceneComponent* Hub : Car.Wheels) if (Hub) Hub->SetRelativeRotation(FRotator(-Car.Turn,0,0));
            if (Wetness>.02f && Trace && FVector::DistSquared(Viewer,P)<FMath::Square(16000.))
                for (int32 W=0; W<2; ++W)
                    if (const USceneComponent* Hub = Car.Wheels[2+W])
                        Trace->Fling(Hub->GetComponentLocation()-FVector(0,0,30),Car.Body->GetForwardVector()*Car.Speed,float(Car.Speed),Wetness,0,.95f,Car.Spray[W],float(Dt));
        }
    }
}
