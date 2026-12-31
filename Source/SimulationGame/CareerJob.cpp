#include "CareerJob.h"
#include "Career.h"
#include "Airfields.h"
#include "Airliner.h"
#include "Race.h"
#include "SimGameMode.h"
#include "Skyline.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"

namespace
{
    constexpr double Feet = .3048, Arrived = 1800;
    const FLinearColor InkPale(.85f,.87f,.9f), InkDull(.27f,.3f,.35f), InkAmber(.8f,.37f,.045f), InkShade(.004f,.006f,.01f,.88f), InkGood(.02f,.6f,.12f), InkBad(.75f,.03f,.02f);

    const FRunwayEnd* Under(const FlightState& S)
    {
        for (const FRunwayEnd& End : RunwayEnds)
            if (const double Along = End.Along(S.north,S.east); Along>0 && Along<End.Long && FMath::Abs(End.Across(S.north,S.east))<23) return &End;
        return nullptr;
    }

    FString Clocked(double Seconds)
    {
        const int32 Whole = FMath::CeilToInt32(FMath::Max(0.,Seconds));
        return FString::Printf(TEXT("%d:%02d"),Whole/60,Whole%60);
    }

    struct FWriter
    {
        UCanvas& Canvas;
        float U;
        const UFont* Face = LoadObject<UFont>(nullptr,TEXT("/Engine/EngineFonts/Roboto.Roboto"));
        void operator()(const FString& Value,float X,float Y,float Size,FLinearColor Ink,bool Bold=false,bool Centre=false) const
        {
            FCanvasTextItem Item(FVector2D(X,Y),FText::FromString(Value),
                FSlateFontInfo(Face,FMath::Max(7,FMath::RoundToInt(Size*U)),Bold ? TEXT("Bold") : TEXT("Regular")),Ink);
            Item.bCentreX = Centre;
            Item.bCentreY = true;
            Canvas.DrawItem(Item);
        }
    };
}

ACareerJob::ACareerJob()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
}

ASkyline* ACareerJob::Car() const { return Driven.Get(); }
AAirliner* ACareerJob::Jet() const { return Flown.Get(); }

bool ACareerJob::Begin(const FJob& What)
{
    Job = &What;
    const auto* PC = GetWorld()->GetFirstPlayerController();
    Driven = PC ? Cast<ASkyline>(PC->GetPawn()) : nullptr;
    Flown = PC ? Cast<AAirliner>(PC->GetPawn()) : nullptr;
    if (What.Air ? !Flown.IsValid() : !Driven.IsValid()) return false;
    const FCareer& Career = FCareer::Get();
    if (What.Air)
    {
        if (!What.Loan) Flown->BrakeShare = FMath::Lerp(1.f,.6f,FMath::Clamp((Career.Jet.Brakes-.5f)/.5f,0.f,1.f));
        return true;
    }
    if (!What.From.IsZero()) Driven->PlaceAt(FTransform(FRotator(0,What.From.Z,0),FVector(What.From.X,What.From.Y,75)));
    if (What.Loan) Driven->Compound = Tire::Street;
    else Driven->Load(Career.Car);
    Driven->Damage->Latest = 0;
    Last = Driven->GetActorLocation();
    return true;
}

TOptional<FVector> ACareerJob::Target() const
{
    return Job && Job->Kind==FJob::Deliver && !Over() ? Job->To : TOptional<FVector>();
}

void ACareerJob::Tow()
{
    ASkyline* C = Car();
    if (!C) return;
    // Not the newest place: that may be where it went wrong.
    FTransform Back = Trail.Num()>3 ? Trail[Trail.Num()-4] : Trail.Num() ? Trail[0] : C->GetActorTransform();
    if (Job->Kind==FJob::Lap)
    {
        const auto& Track = GetWorld()->GetAuthGameMode<ASimGameMode>()->Track;
        Back = Track.Pose(Track.Locate(C->GetActorLocation()).S,0,62);
    }
    if (C->Damage->Mechanical()) Charge(400);
    C->PlaceAt(FTransform(FRotator(0,Back.Rotator().Yaw,0),Back.GetLocation()+FVector(0,0,20)));
    C->PatchUp();
    Charge(100);
    Last = C->GetActorLocation();
    Trail.Reset();
}

void ACareerJob::Keep()
{
    // Before the first physics steps the car does not know its own tyres.
    if (!Job || Job->Loan || Age<1) return;
    FCareer& Career = FCareer::Get();
    if (const auto* C = Car(); C && C->Owned) C->Store(Career.Car);
}

bool ACareerJob::ShopOpen() const
{
    const auto* C = Car();
    return !C || !C->Owned || ((Over() || Job->Kind==FJob::Roam) && C->GetVelocity().Size()<100);
}

void ACareerJob::Collect()
{
    if (auto* C = Car(); C && C->Owned) C->Load(FCareer::Get().Car);
}

void ACareerJob::EndPlay(const EEndPlayReason::Type Reason)
{
    // Leaving early does not undo what happened to the car.
    if (Job && Age>=1)
    {
        Keep();
        if (!Over() && Fees) FCareer::Get().Enter(*Job,TEXT("Given up"),-Fees,false,0);
        FCareer::Get().Save();
    }
    Super::EndPlay(Reason);
}

void ACareerJob::Finish(bool Won,const FString& Why,int32 Earned,double Value)
{
    if (Over()) return;
    FCareer& Career = FCareer::Get();
    const int32 Before = Career.Licence(Job->Air);
    Phase = Won ? EPhase::Done : EPhase::Failed;
    Pay = Earned;
    Result = Why;
    Keep();
    Career.Enter(*Job,Why,Pay-Fees,Won,Value);
    if (const int32 Now = Career.Licence(Job->Air); Now>Before) Result += FString::Printf(TEXT(".  New: %s"),FCareer::LicenceName(Job->Air,Now));
    Career.Save();
}

void ACareerJob::Tick(float Seconds)
{
    Super::Tick(Seconds);
    if (!Job || GetWorld()->GetAuthGameMode<ASimGameMode>()->Rehearsal.Busy()) return;
    Age += Seconds;
    if (auto* C = Car()) Drive(*C,Seconds);
    else if (auto* J = Jet()) Fly(*J,Seconds);
}

void ACareerJob::Drive(ASkyline& C,double Seconds)
{
    const FVector At = C.GetActorLocation();
    const double V = C.GetVelocity().Size()*.01;
    if (const double Step = FVector::Dist(At,Last)*.01; Step<20)
    {
        FCareer& Career = FCareer::Get();
        if (C.Owned) Career.Car.Km += Step/1000;
        Career.Driven += Step/1000;
    }
    Last = At;
    if (Age-Saved>20) { Saved = Age; Keep(); FCareer::Get().Save(); }
    // Places a truck can bring it back to: upright, on a hard surface and in one piece.
    if (Age-Dropped>1.5 && C.GetActorUpVector().Z>.9 && C.OnGrass()<.1f && FMath::Abs(C.GetVelocity().Z)<200 && (Trail.IsEmpty() || FVector::Dist(Trail.Last().GetLocation(),At)>800))
    {
        Dropped = Age;
        Trail.Add(C.GetActorTransform());
        if (Trail.Num()>12) Trail.RemoveAt(0);
    }
    if (Over()) return;
    auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
    if (Phase==EPhase::Ready && (V>1.5 || Job->Kind==FJob::Race)) Phase = EPhase::Under;
    if (Phase==EPhase::Under) Clock += Seconds;
    const bool Sitting = C.GetController()!=nullptr;

    switch (Job->Kind)
    {
    case FJob::Stop:
    {
        constexpr double Hundred = 100/3.6;
        Fastest = FMath::Max(Fastest,V);
        if (V>Hundred) { Mark = At; Counted = true; }
        else if (Counted && V<.4)
        {
            Counted = false;
            const double Long = FVector::Dist2D(At,Mark)*.01;
            if (C.Damage->Latest>1) { C.Damage->Latest = 0; Say = TEXT("A wall is not a brake. Try again"); break; }
            if (Long<=Job->Limit) { Finish(true,FString::Printf(TEXT("Stopped in %.1f m"),Long),0,Long); break; }
            Say = FString::Printf(TEXT("%.1f m. Needed: %.0f m. Try again"),Long,Job->Limit);
            Fastest = 0;
        }
        else if (!Counted && Fastest<Hundred && Say.IsEmpty()) Say = TEXT("Get above 100 km/h, then brake hard to a stop");
        if (Counted) Say = V>Hundred ? TEXT("Brake to a stop") : TEXT("Braking");
        break;
    }
    case FJob::Lap:
    {
        const auto& Track = Game->Track;
        if (Track.Laps>Laps)
        {
            Laps = Track.Laps;
            if (Track.LastClean && Track.Last<=Job->Limit) { Finish(true,FString::Printf(TEXT("%s, needed %s"),*FRaceTrack::Clock(Track.Last),*FRaceTrack::Clock(Job->Limit)),0,Track.Last); break; }
            Quickest = Track.Last;
            Counted = Track.LastClean;
        }
        Say = FString::Printf(TEXT("A clean lap in %s"),*FRaceTrack::Clock(Job->Limit));
        if (Quickest>0) Say += Counted ? FString::Printf(TEXT("      Last  %s"),*FRaceTrack::Clock(Quickest)) : FString(TEXT("      The last one left the road"));
        break;
    }
    case FJob::Deliver:
    {
        const double Away = FVector::Dist2D(At,Job->To), Left = Job->Limit-Clock;
        Say = FString::Printf(TEXT("To %s      %.1f km      %s"),Job->Place,Away/100000,*Clocked(Left));
        if (Left<=0) { Finish(false,TEXT("Too late"),0); break; }
        if (Away<Arrived)
        {
            Say = FString::Printf(TEXT("Stop here      %s"),*Clocked(Left));
            if (V<.5)
            {
                // The cargo rides in the boot: the hardest knock counts.
                const double Hurt = FMath::Clamp((C.Damage->Latest-1)/9,0.,.9);
                const int32 Earned = FMath::RoundToInt32(Job->Pay*(1-Hurt)*(1+.25*Left/Job->Limit)/10)*10;
                Finish(true,FString::Printf(TEXT("Delivered in %s%s"),*Clocked(Clock),Hurt>.05 ? TEXT(", with dents") : TEXT("")),Earned,Clock);
            }
        }
        break;
    }
    case FJob::Race:
    {
        const ARace* Race = Game->Race;
        if (!Race) { if (Known) Finish(false,TEXT("Left the race"),0); break; }
        Known = true;
        if (Race->Phase!=ARace::EPhase::Over) break;
        FCareer& Career = FCareer::Get();
        const int32 Place = Race->Position(0);
        static const double Share[] = {1,.6,.4,.2,.1};
        ++Career.Races;
        Career.Wins += Place==1;
        static const TCHAR* Nth[] = {TEXT("1st"),TEXT("2nd"),TEXT("3rd"),TEXT("4th"),TEXT("5th")};
        const int32 Spot = FMath::Clamp(Place-1,0,4);
        // New tyres from the pit crew go on the bill.
        if (Race->Entrants[0].Stops && Race->AskTyres>=0) Charge(1500);
        Finish(Place<=int32(Job->Limit),FString::Printf(TEXT("%s of %d"),Nth[Spot],Race->Entrants.Num()),FMath::RoundToInt32(Job->Pay*Share[Spot]),Place);
        break;
    }
    default: break;
    }
    if (!Over() && !Sitting && Job->Kind==FJob::Lap) Say = TEXT("Get back into the car");
}

void ACareerJob::Fly(AAirliner& J,double Seconds)
{
    FCareer& Career = FCareer::Get();
    const FlightState& S = J.Readings();
    const double High = S.aboveGround-3.3;
    if (Over()) return;
    if (J.Wrecked())
    {
        if (!Job->Loan) { Career.Jet.Inspect = true; Career.Jet.Tyres = Career.Jet.Brakes = 1; }
        Finish(false,TEXT("The aircraft was lost"),0);
        return;
    }
    if (Phase==EPhase::Ready && S.groundKnots>30) Phase = EPhase::Under;
    if (Phase==EPhase::Ready) { Say = Job->Kind==FJob::Climb ? TEXT("Take off and climb straight ahead") : Job->Failure ? TEXT("Take off. Be ready for a failure") : TEXT("Take off"); return; }
    Clock += Seconds;
    // By the aircraft's own clock, which may run fast on the way.
    if (!Job->Loan) { Career.Jet.Hours += Seconds/3600; Career.Flown += Seconds/3600; }
    Helped |= J.Helped();
    if (!S.onGround && High>15)
    {
        Aloft = true;
        if (Down) { Down = false; Still = 0; }
        Sink = -S.climbFpm;
    }
    else if (!S.onGround) Sink = -S.climbFpm;

    if (Job->Kind==FJob::Climb)
    {
        const double Up = S.height/Feet, Turn = FMath::Abs(FRotator::NormalizeAxis(S.heading));
        Say = FString::Printf(TEXT("Climb to 3,000 ft      %.0f ft"),FMath::Max(0.,FMath::RoundToDouble(High/Feet/50)*50));
        if (Helped) Finish(false,TEXT("Somebody else flew it"),0);
        else if (Aloft && S.onGround) Finish(false,TEXT("Back on the ground"),0);
        else if (Aloft && Turn>20) Finish(false,TEXT("Turned off the runway heading"),0);
        else if (S.knots>255) Finish(false,TEXT("Above 250 kt"),0);
        else if (Up>=3000)
        {
            if (S.gear>.02 || S.flaps>.02) Say = S.gear>.02 ? TEXT("Gear up") : TEXT("Flaps up");
            else Finish(true,FString::Printf(TEXT("At 3,000 ft after %s"),*Clocked(Clock)),0,Clock);
        }
        return;
    }

    if (Job->Failure && Aloft && !Failing && High>120)
    {
        Failing = true;
        J.LoseEngine(1);
    }
    const FRunwayEnd* Goal = EndOf(Job->Field);
    if (!Aloft) { Say = TEXT("Take off"); return; }
    if (!S.onGround || !Down) Say = FString::Printf(TEXT("%sLand at %s      %.0f nm"),Failing && High<600 ? TEXT("Right engine on fire.  ") : TEXT(""),Goal->Town,
        FVector2D(S.north-Goal->North,S.east-Goal->East).Size()/1852);
    if (S.onGround && !Down)
    {
        Down = true;
        LandedAt = S.groundKnots;
        Mark = FVector(S.north,S.east,0);
        Height = FMath::Max(Height,Sink);       // the hardest of several touches
        const FRunwayEnd* On = Under(S);
        Past = On ? On->Along(S.north,S.east) : 0;
        Aside = On ? FMath::Abs(On->Across(S.north,S.east)) : 0;
        if (!Job->Loan)
        {
            Career.Jet.Tyres = FMath::Min(1.f,Career.Jet.Tyres+.03f+float(FMath::Max(0.,Sink-300)*.0002+Aside*.001));
            Career.Jet.Inspect |= Sink>600;
            ++Career.Jet.Landings;
        }
        if (!On) { Finish(false,TEXT("Landed beside the runway"),0); return; }
        if (FCString::Strcmp(On->Field,Job->Field)) { Finish(false,TEXT("Landed at the wrong airport"),0); return; }
    }
    if (!Down) return;
    Say = TEXT("Stop on the runway");
    if (!Under(S)) { Finish(false,TEXT("Ran off the runway"),0); return; }
    if (S.groundKnots>1) { Still = 0; return; }
    if ((Still += Seconds)<1) return;
    const double Metres = FVector::Dist2D(Mark,FVector(S.north,S.east,0));
    if (!Job->Loan)
    {
        // Harder braking uses more carbon.
        const double Pull = FMath::Square(LandedAt*.514444)/FMath::Max(100.,2*Metres);
        Career.Jet.Brakes = FMath::Min(1.f,Career.Jet.Brakes+float(.012+.012*Pull));
        ++Career.Flights;
    }
    const FString How = FString::Printf(TEXT("%.0f fpm, %.0f m from the centreline"),Height,Aside);
    if (Job->Grants && Helped) { Finish(false,TEXT("Somebody else flew it"),0); return; }
    if (Height>(Job->Grants ? 700 : 1000)) { Finish(false,TEXT("Too hard: ")+How,0); return; }
    // Passengers judge the landing, and a crew that did the flying takes half.
    const double Grade = FMath::Clamp(1.25-FMath::Max(0.,Height-120)/800-Aside*.01,.5,1.25);
    Finish(true,How+(Helped ? TEXT(".  The crew takes half") : TEXT("")),FMath::RoundToInt32(Job->Pay*Grade*(Helped ? .5 : 1)/50)*50,Height);
}

void ACareerJob::DrawPanel(AHUD& Hud,UCanvas& Canvas) const
{
    if (!Job || Over() || Job->Kind==FJob::Race || Job->Kind==FJob::Roam || Say.IsEmpty()) return;
    const float W = Canvas.SizeX, U = FMath::Min(W/1280.f,Canvas.SizeY/720.f);
    const FWriter Text{Canvas,U};
    const float Half = FMath::Max(150*U,(Say.Len()*4.1f+22)*U), Top = 84*U;
    Hud.DrawRect(InkShade,W/2-Half,Top,2*Half,46*U);
    Hud.DrawRect(InkAmber,W/2-Half,Top,2*Half,2*U);
    Text(FString(Job->Title).ToUpper(),W/2,Top+14*U,9,InkAmber,true,true);
    Text(Say,W/2,Top+31*U,12,InkPale,true,true);

    // The way there: over the place itself when it is in view, otherwise at the edge it lies beyond.
    const TOptional<FVector> To = Target();
    const auto* PC = Hud.GetOwningPlayerController();
    if (!To || !PC || !PC->PlayerCameraManager) return;
    const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
    const FVector Way = PC->PlayerCameraManager->GetCameraRotation().UnrotateVector(*To+FVector(0,0,250)-Eye);
    const double Away = FVector::Dist2D(*To,Eye)/100;
    const double Zoom = W/2/FMath::Tan(FMath::DegreesToRadians(PC->PlayerCameraManager->GetFOVAngle()/2));
    double X = Way.X>100 ? Way.Y/Way.X*Zoom : (Way.Y<0 ? -1e6 : 1e6);
    const bool Seen = FMath::Abs(X)<W/2-60*U;
    X = W/2+FMath::Clamp(X,-W/2+60*U,W/2-60*U);
    const double Y = Seen ? FMath::Clamp(Canvas.SizeY/2-Way.Z/FMath::Max(100.,Way.X)*Zoom,150.*U,Canvas.SizeY*.6) : Canvas.SizeY*.42;
    auto Corner = [&](FVector2D A,FVector2D B,FVector2D C)
    {
        FCanvasTriangleItem Item(A,B,C,GWhiteTexture);
        Item.SetColor(InkAmber);
        Canvas.DrawItem(Item);
    };
    const FVector2D P(X,Y);
    const double R = 9*U;
    if (Seen) Corner(P,P+FVector2D(-R*.8,-R*1.3),P+FVector2D(R*.8,-R*1.3));
    else { const double S = X<W/2 ? -1 : 1; Corner(P+FVector2D(S*R*1.3,-R),P+FVector2D(0,-R*1.8),P+FVector2D(0,-R*.2)); }
    Text(Away<950 ? FString::Printf(TEXT("%.0f m"),FMath::RoundToDouble(Away/10)*10) : FString::Printf(TEXT("%.1f km"),Away/1000),X,Y-24*U,11,InkPale,true,true);
}

void ACareerJob::DrawResult(AHUD& Hud,UCanvas& Canvas) const
{
    if (!Job || !Over()) return;
    const auto* Race = GetWorld()->GetAuthGameMode<ASimGameMode>()->Race.Get();
    if (Race && !Race->ShowResults) return;
    const float W = Canvas.SizeX, H = Canvas.SizeY, U = FMath::Min(W/1280.f,H/720.f);
    const FWriter Text{Canvas,U};
    const bool Won = Phase==EPhase::Done;
    // Below the table of a race.
    const float Wide = 620*U, Tall = 118*U, X = W/2-Wide/2, Y = Race ? 566*U : 200*U;
    Hud.DrawRect(InkShade,X,Y,Wide,Tall);
    Hud.DrawRect(Won ? InkGood : InkBad,X,Y,5*U,Tall);
    Text(FString(Job->Title).ToUpper(),X+26*U,Y+20*U,10,InkAmber,true);
    Text(Won ? (Job->Grants ? TEXT("PASSED") : TEXT("DONE")) : TEXT("FAILED"),X+26*U,Y+44*U,20,InkPale,true);
    Text(Result,X+26*U,Y+70*U,12,InkPale);
    FString Sum;
    if (Pay) Sum += FString::Printf(TEXT("Pay  \u20AC%s      "),*FText::AsNumber(Pay).ToString());
    if (Fees) Sum += FString::Printf(TEXT("Bills  \u20AC%s      "),*FText::AsNumber(Fees).ToString());
    Sum += FString::Printf(TEXT("Balance  \u20AC%s"),*FText::AsNumber(FCareer::Get().Money).ToString());
    Text(Sum,X+26*U,Y+96*U,12,InkDull);
    Text(TEXT("ENTER   Career"),X+Wide-140*U,Y+96*U,12,InkAmber,true);
}
