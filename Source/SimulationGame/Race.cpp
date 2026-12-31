#include "Race.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "R34Suspension.h"
#include "CarDamage.h"
#include "RaceTrack.h"
#include "SimGameMode.h"
#include "SimSettings.h"
#include "Skyline.h"
#include "CanvasItem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

namespace
{
    struct FRival { const TCHAR* Name; FLinearColor Paint, Chip; double Skill; };
    // Paint is linear and deep under the clear coat; the chip is what the panels and the map show.
    const FRival Field[] = {
        {TEXT("Virtanen"),{.42f,.008f,.006f},{.95f,.06f,.04f},1.01},
        {TEXT("Korhonen"),{.62f,.33f,.006f},{1.f,.68f,.03f},.98},
        {TEXT("Nieminen"),{.62f,.64f,.66f},{.92f,.94f,.96f},.95},
        {TEXT("Laine"),{.012f,.2f,.035f},{.08f,.75f,.2f},.92}};
    const FLinearColor PlayerChip(.08f,.4f,1.f);
    constexpr double MarkEvery = 25;
    constexpr double FirstLight = 1, LightEvery = .6;
    constexpr double FreshGrip = 1.05;  // friction coefficient the pace is planned for
    // Relaxed, normal, quick, expert.
    constexpr double LevelSkill[] = {-.09,0,.03,.055}, LevelError[] = {1.,.5,.25,.1};
    constexpr double PitEntry = 139;       // metres before the line where the pit lane begins
    constexpr double GreenAt = FirstLight+5*LightEvery+.4;
}

ARace::ARace()
{
    PrimaryActorTick.bCanEverTick = true;
}

const FRaceTrack& ARace::Track() const { return GetWorld()->GetAuthGameMode<ASimGameMode>()->Track; }

ARace::FRules ARace::Chosen()
{
    const auto& S = FSimSettings::Get();
    return {FMath::RoundToInt32(S.RaceLaps),FMath::RoundToInt32(S.Rivals),FMath::RoundToInt32(S.Qualifying),S.RaceUse,S.PitStop};
}

bool ARace::Begin(ASkyline& Player,const FRules& Rules)
{
    if (!Track().Ready()) return false;
    LapCount = FMath::Clamp(Rules.Laps,1,30);
    Level = FMath::Clamp(Rules.Level,0,3);
    Use = FMath::Clamp(Rules.Use,1.f,10.f);
    MustStop = Rules.Stop && LapCount>1 && Track().Pit.Num()>150;
    QualifyingLaps = FMath::Clamp(Rules.Qualifying,0,3);
    Line = Track().RacingLine();
    if (const FR34Setup Mine = Player.Wanted(); !(Mine==Player.Setup)) Player.Fit(Mine);
    AskTyres = Player.Setup.Compound;
    for (int32 I=0; I<=int32(UE_ARRAY_COUNT(Field)); ++I)
    {
        ASkyline* Car = &Player;
        if (I)
        {
            const FTransform Slot = Track().Pose(-8-8*(I-1),(I-1)%2 ? 310 : -310,62);
            Car = GetWorld()->SpawnActorDeferred<ASkyline>(ASkyline::StaticClass(),Slot,nullptr,nullptr,
                ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
            if (!Car) return false;
            Car->Rival = true;
            Car->Paint = Field[I-1].Paint;
            Car->FinishSpawning(Slot);
            // Rivals take racing tyres when the player does.
            FR34Setup Theirs;
            if (Player.Setup.Compound!=Tire::Street) Theirs.Compound = RivalTyres();
            Car->Fit(Theirs);
        }
        FEntrant& Entrant = Entrants.AddDefaulted_GetRef();
        Entrant.Car = Car;
        Entrant.Name = I ? Field[I-1].Name : TEXT("You");
        Entrant.Colour = I ? Field[I-1].Chip : PlayerChip;
        Entrant.Skill = I ? Field[I-1].Skill+LevelSkill[Level] : .93;
        Entrant.Error = I ? LevelError[Level] : 0;
        PlanPace(Entrant);
        // The player starts last, with four cars to chase.
        if (I) Order.Add(I);
    }
    Order.Add(0);
    MarkBoxes();
    if (QualifyingLaps) Qualify(); else FormGrid();
    return true;
}

void ARace::MarkBoxes()
{
    if (!FApp::CanEverRender() || Track().Pit.Num()<150) return;
    auto Make = [this](FLinearColor Ink)
    {
        auto* Paint = NewObject<UInstancedStaticMeshComponent>(this);
        Paint->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
        Paint->SetMobility(EComponentMobility::Movable);
        Paint->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        if (!GetRootComponent()) SetRootComponent(Paint); else Paint->SetupAttachment(GetRootComponent());
        Paint->RegisterComponent();
        if (auto* Finish = Paint->CreateDynamicMaterialInstance(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"))))
            Finish->SetVectorParameterValue(TEXT("Color"),Ink);
        return Paint;
    };
    auto* White = Make(FLinearColor(.6f,.6f,.58f));
    auto* Orange = Make(FLinearColor(.8f,.2f,.01f));
    auto Lay = [this](UInstancedStaticMeshComponent* To,double Along,double Lateral,double Height,FVector Size)
    {
        FTransform At = Track().PitPose(Along,Lateral,Height);
        At.SetScale3D(Size/100);
        To->AddInstance(At,true);
    };
    const double Out = Track().PitSide();
    for (int32 I=0; I<5; ++I)
    {
        for (double Side : {30.,290.}) Lay(White,Box(I),Out*Side,.6,{560,8,1});
        for (double End : {-2.8,2.8}) Lay(White,Box(I)+End,Out*160,.6,{8,260,1});
    }
    for (double Along : {72.,168.}) Lay(Orange,Along,Out*360,70,{8,60,140});
}

void ARace::Qualify()
{
    Phase = EPhase::Qualifying;
    Clock = 0;
    // Far enough apart to leave each other alone, with a run-up to the line.
    for (int32 I=0; I<Entrants.Num(); ++I)
    {
        FEntrant& Me = Entrants[I];
        const double S = -620+110*I;
        Me.Car->PlaceAt(Track().Pose(S,0,62));
        if (!Me.Car->Owned) Me.Car->Repair();
        Me.Car->Held = true;
        Me.Car->Use = 1;
        Me.Progress = S;
        Me.S = Track().Path.Num()+S;
        Me.Shift = -Line[FMath::FloorToInt(Me.S)];
    }
}

void ARace::SkipQualifying()
{
    if (Phase==EPhase::Qualifying && !Entrants.IsEmpty()) Entrants[0].Done = true;
}

void ARace::FormGrid()
{
    // The painted slots alternate from side to side, eight metres apart.
    for (int32 Row=0; Row<Order.Num(); ++Row)
    {
        FEntrant& Me = Entrants[Order[Row]];
        const double S = -8-8*Row, Side = Row%2 ? 310 : -310;
        Me.Car->PlaceAt(Track().Pose(S,Side,62));
        // Everyone starts in a sound car.
        if (!Me.Car->Owned && (Order[Row]==0 || QualifyingLaps)) Me.Car->Repair();
        Me.Car->Pilot = {};
        Me.Car->Held = true;
        Me.Car->Use = Use;
        Me.Progress = S;
        Me.S = Track().Path.Num()+S;
        Me.Shift = Side-Line[FMath::FloorToInt(Me.S)];
        Me.Laps.Reset();
        Me.Marks.Reset();
        Me.Lost = Me.Done = Me.Dirty = Me.Timed = false;
        Me.Idle = 0;
        // Not everybody comes in on the same lap.
        Me.StopLap = MustStop ? FMath::Clamp(FMath::RoundToInt32(LapCount*(.3+.12*Order[Row])),1,LapCount-1) : 0;
    }
    Phase = EPhase::Lights;
    // Time to read the grid.
    Clock = QualifyingLaps ? -4 : 0;
}

int32 ARace::RivalTyres() const
{
    if (GetWorld()->GetAuthGameMode<ASimGameMode>()->Weather.Wetness>.4f) return Tire::Wet;
    const float Stint = Use*LapCount/(MustStop ? 2.f : 1.f);
    return Stint<6 ? Tire::Soft : Stint<14 ? Tire::Medium : Tire::Hard;
}

void ARace::End()
{
    for (int32 I=0; I<Entrants.Num(); ++I)
        if (auto* Car = Entrants[I].Car.Get())
        {
            Car->Held = false;
            Car->Pilot = {};
            Car->Use = 1;
            if (I) Car->Destroy();
        }
    Entrants.Reset();
    Order.Reset();
    if (auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>(); Game && Game->Race==this) Game->Race = nullptr;
    Destroy();
}

double ARace::Around(double Metres) const
{
    const double N = Track().Path.Num();
    Metres = FMath::Fmod(Metres,N);
    return Metres>N/2 ? Metres-N : Metres<-N/2 ? Metres+N : Metres;
}

void ARace::PlanPace(FEntrant& Driver) const
{
    // The speed each metre allows on the racing line.
    const auto& Path = Track().Path;
    const int32 N = Path.Num();
    TArray<FVector> Way;
    for (int32 I=0; I<N; ++I)
    {
        const FVector2D Along = FVector2D(Path[(I+3)%N]-Path[(I-3+N)%N]).GetSafeNormal();
        Way.Add((Path[I]+FVector(-Along.Y,Along.X,0)*Line[I])/100);
    }
    const double Grip = .8*Driver.Skill*Driver.Skill, G = 9.81;
    Driver.Pace.SetNum(N);
    for (int32 I=0; I<N; ++I)
    {
        const FVector A = Way[(I-8+N)%N], B = Way[I], C = Way[(I+8)%N];
        const FVector2D In(B-A), Out(C-B);
        const double Turn = FMath::Abs(FMath::Asin(FMath::Clamp(FVector2D::CrossProduct(In,Out)/(In.Size()*Out.Size()),-1.,1.)));
        const double Bend = Turn*2/(In.Size()+Out.Size());
        // Dips press the car into the road and crests lift it.
        const double Dip = ((C.Z-B.Z)/Out.Size()-(B.Z-A.Z)/In.Size())*2/(In.Size()+Out.Size());
        double Square = Grip*G/FMath::Max(1e-5,Bend-Grip*FMath::Clamp(Dip,-.02,.003));
        if (Dip<-1e-4) Square = FMath::Min(Square,.75*G/-Dip);
        Driver.Pace[I] = FMath::Min(70.,FMath::Sqrt(Square));
    }
}

void ARace::Follow(FEntrant& Entrant,double Now)
{
    const auto Place = Entrant.Place;
    const double Step = Around(Place.S-Entrant.S);
    // Cutting across the infield does not count. The car has to come back to where it left.
    Entrant.Lost = FMath::Abs(Step)>40 || Place.Away>2500;
    if (Entrant.Lost) return;
    const double Before = Entrant.Progress, N = Track().Path.Num();
    Entrant.S = Place.S;
    Entrant.Progress += Step;
    if (Entrant.Finish>0) return;
    if (Phase==EPhase::Qualifying)
    {
        // The clock starts at the line, and a lap with the whole car off the road does not count.
        if (Entrant.Progress<0 || Entrant.Done) return;
        if (!Entrant.Timed) { Entrant.Timed = true; Entrant.LapStart = Now; Entrant.Dirty = false; }
        if (FMath::Abs(Place.Lateral)>Place.Half+90) Entrant.Dirty = true;
    }
    else while (Entrant.Marks.Num()<=Entrant.Progress/MarkEvery) Entrant.Marks.Add(Now-Green);
    if (const double Line_ = (Entrant.Laps.Num()+1)*N; Entrant.Progress>=Line_)
    {
        const double At = Now-GetWorld()->GetDeltaSeconds()*FMath::Clamp((Entrant.Progress-Line_)/FMath::Max(Entrant.Progress-Before,1e-3),0.,1.);
        Entrant.Laps.Add(At-Entrant.LapStart);
        Entrant.LapStart = At;
        if (Phase==EPhase::Qualifying)
        {
            if (!Entrant.Dirty && (Entrant.Quick<=0 || Entrant.Laps.Last()<Entrant.Quick)) Entrant.Quick = Entrant.Laps.Last();
            Entrant.Dirty = false;
            Entrant.Done = Entrant.Laps.Num()>=QualifyingLaps;
        }
        else if (Entrant.Laps.Num()>=LapCount)
        {
            if (MustStop && !Entrant.Stops) Entrant.Penalty += MissedCost;
            Entrant.Finish = At-Green+Entrant.Penalty;
        }
    }
}

void ARace::Rank()
{
    if (Phase==EPhase::Qualifying)
    {
        Order.StableSort([this](int32 A,int32 B)
        {
            const double X = Entrants[A].Quick, Y = Entrants[B].Quick;
            return X>0 && (Y<=0 || X<Y);
        });
        return;
    }
    if (Phase==EPhase::Lights) return;
    Order.StableSort([this](int32 A,int32 B)
    {
        const FEntrant& X = Entrants[A];
        const FEntrant& Y = Entrants[B];
        if (X.Finish>0 && Y.Finish>0) return X.Finish<Y.Finish;
        if (X.Finish>0 || Y.Finish>0) return X.Finish>0;
        return X.Progress>Y.Progress;
    });
}

double ARace::Gap(const FEntrant& Behind,const FEntrant& Ahead) const
{
    if (Behind.Finish>0 && Ahead.Finish>0) return Behind.Finish-Ahead.Finish;
    const int32 Mark = FMath::Min(Behind.Marks.Num(),Ahead.Marks.Num())-1;
    return Mark<0 ? 0 : FMath::Max(0.f,Behind.Marks[Mark]-Ahead.Marks[Mark]);
}

void ARace::Tick(float Seconds)
{
    Super::Tick(Seconds);
    if (Entrants.IsEmpty()) return;
    for (const FEntrant& Entrant : Entrants) if (!Entrant.Car.IsValid()) { End(); return; }
    ASkyline* Player = Entrants[0].Car.Get();
    // Leaving the car or the circuit ends the event. Barriers stand within 12 m of the road,
    // so this far out means the access road, the paddock's far side or a teleport.
    if (!Player->GetController() || !Track().Contains(Player->GetActorLocation()) ||
        Track().Locate(Player->GetActorLocation()).Away>4000)
    {
        End();
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (Phase==EPhase::Qualifying)
    {
        if (GetWorld()->GetAuthGameMode<ASimGameMode>()->Rehearsal.Busy()) return;
        Clock += FMath::Min(Seconds,.1f);
        for (int32 I=0; I<Entrants.Num(); ++I)
        {
            FEntrant& Me = Entrants[I];
            if (Clock>1 && !Me.Done) Me.Car->Held = false;
            Me.Place = Track().Locate(Me.Car->GetActorLocation());
            Follow(Me,Now);
            if (I ? !Me.Done : !Me.Done && !Demonstration) { if (I) Steer(I,Seconds); continue; }
            if (!Me.Done) { Steer(I,Seconds); continue; }
            // Done: out of everybody's way.
            if (I && !Me.Car->Held)
            {
                Me.Car->Pilot = {};
                Me.Car->PlaceAt(Track().PitPose(Box(I),0,62));
                Me.Car->Held = true;
            }
        }
        Rank();
        if (!Demonstration) Player->Pilot.On = false;
        if (Entrants[0].Done) FormGrid();
        return;
    }
    if (Phase==EPhase::Lights)
    {
        // Loading makes the first frames long. They must not eat the countdown.
        if (GetWorld()->GetAuthGameMode<ASimGameMode>()->Rehearsal.Busy()) return;
        Clock += FMath::Min(Seconds,.1f);
        if (Clock<GreenAt) return;
        Phase = EPhase::Racing;
        Green = Now;
        for (FEntrant& Entrant : Entrants)
        {
            Entrant.Car->Held = false;
            Entrant.LapStart = Now;
        }
    }
    for (FEntrant& Entrant : Entrants)
    {
        Entrant.Place = Track().Locate(Entrant.Car->GetActorLocation());
        Follow(Entrant,Now);
    }
    Rank();
    if (Phase==EPhase::Racing && Entrants[0].Finish>0) Phase = EPhase::Over;
    for (int32 I=Demonstration ? 0 : 1; I<Entrants.Num(); ++I)
        if (Entrants[I].InLane) SteerPit(I,Seconds); else Steer(I,Seconds);
    if (!Demonstration) PlayerPit(Seconds);
    if (!Demonstration) Player->Pilot.On = false;
}

void ARace::Steer(int32 Index,double Seconds)
{
    FEntrant& Me = Entrants[Index];
    ASkyline* Car = Me.Car.Get();
    const auto& Road = Track();
    const int32 N = Road.Path.Num();
    const auto Place = Me.Place;
    const double V = Car->Drive->GetForwardSpeed()*.01;
    auto Index_ = [N](double S) { return ((FMath::FloorToInt(S)%N)+N)%N; };
    const double Here = Line[Index_(Place.S)];
    const double Edge = Place.Half-Wide+20;

    // Feel what the tyres and brakes have left: heat, wear and rain all take their share.
    auto* Drive = CastChecked<UR34Movement>(ToRawPtr(Car->Drive));
    double Feel = 0, Bite = 0, Spin = 0;
    for (int32 Wheel=0; Wheel<4; ++Wheel)
    {
        const FR34Tire Tyre = Drive->TireState(Wheel);
        Feel += Tyre.Friction/4;
        Spin = FMath::Max(Spin,double(Tyre.SlipRatio));
        Bite += Brake::Effectiveness(Drive->BrakeState(Wheel))/4;
    }
    // Losing grip is noticed at once, trusting it again takes a while. A wet road gets extra respect.
    Feel = FMath::Clamp(Feel/FreshGrip,.3,1.15);
    Feel *= FMath::Lerp(.82,1.,FMath::Clamp((Feel-.75)/.2,0.,1.));
    Me.Grip = FMath::FInterpTo(Me.Grip,Feel,Seconds,Feel<Me.Grip ? 3. : .4);
    // The bends ahead, seen through the braking distance.
    // Now and then somebody brakes too late.
    if (Me.Rash>0) Me.Rash -= Seconds;
    else if (Me.Laps.Num()+1<LapCount && FMath::FRand()<Me.Error*Seconds/110) Me.Rash = 2;
    const double Late = Me.Rash>0 ? 1.13 : 1;
    const double Slowing = FMath::Min(6.2*Me.Skill*Me.Grip*Late,8*Bite);
    double Pace = 70;
    for (double D=0; D<V*V/(2*Slowing)+15; D+=2)
    {
        const int32 K = Index_(Place.S+1+.14*V+D);
        const double Climb = (Road.Path[K].Z-Road.Path[Index_(Place.S)].Z)/100;
        Pace = FMath::Min(Pace,FMath::Sqrt(FMath::Max(9.,FMath::Square(Me.Pace[K])*Me.Grip+2*Slowing*D+2*9.81*Climb)));
    }
    // Into the pit lane: hug its side of the road and brake for the limit.
    const double ToEntry = Around(N-PitEntry-Place.S);
    if (Phase==EPhase::Racing && !Me.Pitting && !Me.Finish && ToEntry>100 && ToEntry<220 && WantsStop(Me)) Me.Pitting = true;
    if (Me.Pitting)
    {
        if (ToEntry<-8) { Me.InLane = true; Me.Idle = 0; }
        else Pace = FMath::Min(Pace,FMath::Sqrt(FMath::Square(PitLimit-1)+2*4.5*FMath::Max(0.,ToEntry+3)));
    }
    // Nurse a bent car home.
    if (Car->Damage->Mechanical()) Pace *= .93;
    // An easy slowing-down lap after the flag.
    if (Me.Finish>0) Pace = FMath::Min(Pace*.75,22.);

    // Where to be on the road, given everyone nearby.
    double Want = Me.Pitting && ToEntry<70 ? Track().PitSide()*(Place.Half-190) : Here;
    bool Alongside = false;
    for (int32 Other=0; Other<Entrants.Num(); ++Other)
    {
        if (Other==Index) continue;
        const ASkyline* Them = Entrants[Other].Car.Get();
        const auto Spot = Entrants[Other].Place;
        const double Ahead = Around(Spot.S-Place.S);
        const double Speed = Them->GetVelocity().Size()*.01, Closing = V-Speed;
        if (FMath::Abs(Ahead)<6.5)
        {
            // Side by side: leave each other room.
            const double Apart = Place.Lateral-Spot.Lateral;
            if (FMath::Abs(Apart)<330)
            {
                const double Side = Apart==0 ? (Index>Other ? 1 : -1) : FMath::Sign(Apart);
                const double Clear = Spot.Lateral+Side*270;
                Want = Side>0 ? FMath::Max(Want,Clear) : FMath::Min(Want,Clear);
                Alongside = true;
            }
            // Nose to tail within a car's length: the one behind gives way.
            if (Ahead>0 && FMath::Abs(Apart)<200) Pace = FMath::Min(Pace,Speed-1.5);
        }
        else if (Ahead>0 && Ahead<9+FMath::Max(0.,Closing)*2.2 && !Alongside)
        {
            if (FMath::Abs(Spot.Lateral-Want)<250 && Closing>-1)
            {
                const double Left = Spot.Lateral-275, Right = Spot.Lateral+275;
                const bool FitsLeft = Left>-Edge, FitsRight = Right<Edge;
                if (FitsLeft || FitsRight)
                    Want = FitsLeft && (!FitsRight || FMath::Abs(Left-Place.Lateral)<FMath::Abs(Right-Place.Lateral)) ? Left : Right;
            }
            // Not clear of them yet: do not run into the back.
            if (FMath::Abs(Spot.Lateral-Place.Lateral)<215)
                Pace = FMath::Min(Pace,FMath::Sqrt(FMath::Square(Speed)+2*5*FMath::Max(0.,Ahead-6.5)));
        }
    }
    const double Rate = (180+V*5)*Seconds;
    Me.Shift += FMath::Clamp(Want-Here-Me.Shift,-Rate,Rate);
    // Off the line the bends are tighter.
    Pace *= 1-.04*FMath::Min(1.,FMath::Abs(Me.Shift)/300);

    // Aim at a point down the road; a tighter wheel makes up for the tyres' slip angle.
    const double Look = 5+.38*V;
    const int32 Far = Index_(Place.S+Look);
    const double Room = Road.Half[Far]-Wide+20;
    const FVector Aim = Car->GetActorTransform().InverseTransformPosition(
        Road.Pose(Place.S+Look,FMath::Clamp(Line[Far]+Me.Shift,-Room,Room),0).GetLocation());
    const double Angle = FMath::RadiansToDegrees(FMath::Atan2(2*266.5*Aim.Y,Aim.SizeSquared2D()))*(1+.0009*V*V);
    // The car squares the wheel input and eases it off with speed.
    const double Lock = 33*Car->Drive->SteeringSetup.SteeringCurve.GetRichCurveConst()->Eval(V*2.23694f);
    const FVector Drift = Car->GetActorTransform().InverseTransformVectorNoScale(Car->GetVelocity());
    const double Slide = V>6 ? FMath::Abs(FMath::RadiansToDegrees(FMath::Atan2(Drift.Y,Drift.X))) : 0;

    auto& Pilot = Car->Pilot;
    Pilot.On = true;
    Pilot.Steer = FMath::Sign(Angle)*FMath::Sqrt(FMath::Min(1.,FMath::Abs(Angle)/FMath::Max(Lock,1.)));
    Pilot.Throttle = FMath::Clamp((Pace-V)*.6+.25,0.,1.)*FMath::Clamp(1.5-Slide/8,.1,1.);
    // What the tyres spend on cornering is not there for the engine, and wheelspin eases the foot.
    const double Cornering = V*V/FMath::Max(1.,FMath::Square(Me.Pace[Index_(Place.S)])*Me.Grip);
    Pilot.Throttle *= FMath::Clamp(FMath::Lerp(.6,1.6,Me.Grip)-Cornering*.75,.15,1.)*FMath::Clamp(1.6-Spin/.1,.05,1.);
    Pilot.Brake = FMath::Clamp((V-Pace-.3)*.3/FMath::Max(Bite,.4),0.,1.);
    if (Pilot.Brake>0) Pilot.Throttle = 0;

    // The lowest gear that stays under the red line, with a margin against hunting.
    auto Revs = [&](int32 Gear) { return FMath::Abs(V)*Car->Drive->TransmissionSetup.GetGearRatio(Gear)*60/(2*PI*.3266); };
    const int32 Gear = Car->Drive->GetTargetGear();
    if (Gear==Car->Drive->GetCurrentGear())
    {
        if (Gear<1) Car->Drive->SetTargetGear(1,true);
        else if (Gear<6 && Revs(Gear)>7300) Car->Drive->SetTargetGear(Gear+1,false);
        else if (Gear>1 && Revs(Gear-1)<6200) Car->Drive->SetTargetGear(Gear-1,false);
    }

    // Marshals put a stranded car back on the road.
    const bool Stranded = !Car->Held && !Me.InLane && (FMath::Abs(V)<1.5 || Place.Away>Place.Half+700 || Car->GetActorUpVector().Z<.4 || Me.Lost);
    Me.Idle = Stranded ? Me.Idle+Seconds : 0;
    if (Me.Idle>4)
    {
        const FTransform Spot = Rejoin(Car);
        UE_LOG(LogTemp,Display,TEXT("%s is put back on the road at %.0f m, %.1f m across, grip %.2f"),
            *Me.Name,Place.S,Place.Lateral/100,Me.Grip);
        Car->PlaceAt(Spot);
        Car->PatchUp();
        const auto Back = Road.Locate(Spot.GetLocation());
        Me.Shift = Back.Lateral-Line[Index_(Back.S)];
        Me.Idle = 0;
        Me.Pitting = false;
        ++Me.Rescues;
    }
}

double ARace::Box(int32 Entrant) const { return 88+14*((Entrant+4)%5); }

double ARace::ServiceTime(const FEntrant& Entrant,bool Tyres,float Fuel,bool Mend) const
{
    // Wheels and fuel at the same time, the hammer afterwards.
    return 2.5+FMath::Max(Tyres ? 7. : 0.,Fuel/4.)+(Mend && Entrant.Car->Damage->Mechanical() ? 9 : 0);
}

bool ARace::WantsStop(const FEntrant& Me) const
{
    const int32 Left = LapCount-Me.Laps.Num()-1;      // whole laps after this one
    if (Left<1 || Track().Pit.Num()<150) return false;
    if (MustStop && !Me.Stops && Me.Laps.Num()+1>=Me.StopLap) return true;
    const auto* Drive = CastChecked<UR34Movement>(ToRawPtr(Me.Car->Drive));
    float Tread = 8;
    for (int32 I=0; I<4; ++I) Tread = FMath::Min(Tread,Tire::Depth(Drive->TireState(I).State));
    const float Wet = GetWorld()->GetAuthGameMode<ASimGameMode>()->Weather.Wetness;
    const int32 On = Me.Car->Setup.Compound;
    return (Tread<1.4f && Left>1) || Me.Car->Systems.Fuel<1.4f*Use*1.5f || Me.Car->Damage->Mechanical() ||
        (On!=Tire::Street && Left>1 && (On==Tire::Wet ? Wet<.12f : Wet>.55f));
}

void ARace::Work(int32 Index)
{
    FEntrant& Me = Entrants[Index];
    ASkyline* Car = Me.Car.Get();
    const bool Mine = Index==0 && !Demonstration;
    FR34Setup Next = Mine ? Car->Wanted() : Car->Setup;
    const bool Tyres = !Mine || AskTyres>=0;
    Next.Compound = Mine ? (AskTyres>=0 ? AskTyres : Car->Setup.Compound) : Car->Setup.Compound==Tire::Street ? int32(Tire::Street) : RivalTyres();
    if (Mine && Car->Compound) Car->Compound = Next.Compound;
    Car->Fit(Next);
    if (Tyres) CastChecked<UR34Movement>(ToRawPtr(Car->Drive))->FitNewTires();
    Car->Systems.Fuel = FMath::Min(65.f,Car->Systems.Fuel+(Mine ? AskFuel : 65.f));
    if (!Mine || AskRepair)
    {
        Car->PatchUp();
        if (!Car->Owned) Car->Damage->Repair();
    }
    ++Me.Stops;
    Car->Held = false;
}

void ARace::PlayerPit(double Seconds)
{
    FEntrant& Me = Entrants[0];
    ASkyline* Car = Me.Car.Get();
    auto* PC = Cast<APlayerController>(Car->GetController());
    const auto Lane = Track().InPit(Car->GetActorLocation());
    const double V = Car->GetVelocity().Size()*.01;
    Me.InLane = Track().Pit.Num()>150 && Lane.Away<420 && Lane.Along>26 && Lane.Along<Track().Pit.Num()-26;
    if (!Me.InLane) { Me.Speeding = false; Me.Service = 0; return; }
    if (Phase!=EPhase::Racing || !PC) return;
    if (V>PitLimit+1 && !Me.Speeding) { Me.Speeding = true; Me.Penalty += SpeedingCost; }
    if (Me.Service>0)
    {
        if ((Me.Service -= Seconds)<=0) Work(0);
        return;
    }
    Me.Pitting = Lane.Along>70 && Lane.Along<170 && V<.6;
    if (!Me.Pitting) return;
    auto Hit = [PC](FKey Key) { return PC->WasInputKeyJustPressed(Key); };
    AskRow = (AskRow+(Hit(EKeys::Down) || Hit(EKeys::Gamepad_DPad_Down))-(Hit(EKeys::Up) || Hit(EKeys::Gamepad_DPad_Up))+3)%3;
    const int32 Step = (Hit(EKeys::Right) || Hit(EKeys::Gamepad_DPad_Right))-(Hit(EKeys::Left) || Hit(EKeys::Gamepad_DPad_Left));
    if (Step && AskRow==0) AskTyres = (AskTyres+1+Step+Tire::Compounds+1)%(Tire::Compounds+1)-1;
    if (Step && AskRow==1) AskFuel = FMath::Clamp(AskFuel+5*Step,0.f,65.f);
    if (Step && AskRow==2) AskRepair = !AskRepair;
    if (Hit(EKeys::Enter) || Hit(EKeys::Gamepad_FaceButton_Bottom))
    {
        Me.Service = ServiceTime(Me,AskTyres>=0,FMath::Min(AskFuel,65-Car->Systems.Fuel),AskRepair);
        Car->Held = true;
    }
}

void ARace::SteerPit(int32 Index,double Seconds)
{
    FEntrant& Me = Entrants[Index];
    ASkyline* Car = Me.Car.Get();
    const auto& Road = Track();
    const auto Lane = Road.InPit(Car->GetActorLocation());
    const double V = Car->Drive->GetForwardSpeed()*.01, Mine = Box(Index), Out = Road.PitSide();
    auto& Pilot = Car->Pilot;
    Pilot = {};
    Pilot.On = true;
    if (Me.Service>0)
    {
        if ((Me.Service -= Seconds)<=0) Work(Index);
        return;
    }
    const bool Stop = Me.Pitting;
    if (!Stop && Lane.Along>Road.Pit.Num()-7)
    {
        // Back on the lap, on the pit side of the road.
        Me.InLane = false;
        const auto Place = Road.Locate(Car->GetActorLocation());
        Me.Shift = Place.Lateral-Line[FMath::FloorToInt(Place.S)%Road.Path.Num()];
        return;
    }
    double Pace = PitLimit-.8;
    if (Stop) Pace = FMath::Min(Pace,FMath::Sqrt(2*2.5*FMath::Max(0.,Mine-Lane.Along)));
    if (Stop && FMath::Abs(V)<.7 && Lane.Along>Mine-2.5)
    {
        Me.Pitting = false;
        Me.Idle = 0;
        Me.Service = ServiceTime(Me,true,FMath::Min(65-Car->Systems.Fuel,1.4f*Use*(LapCount-Me.Laps.Num()+1)),true);
        Car->Held = true;
        return;
    }
    for (int32 I=0; I<Entrants.Num(); ++I)
    {
        if (I==Index) continue;
        const FVector At = Entrants[I].Car->GetActorLocation();
        const auto Them = Road.InPit(At);
        const double Ahead = Them.Along-Lane.Along;
        if (Them.Away<400 && Ahead>0 && Ahead<25 && FMath::Abs(Them.Lateral-Lane.Lateral)<200)
            Pace = FMath::Min(Pace,FMath::Sqrt(2*3*FMath::Max(0.,Ahead-7)));
    }
    // Along the side by the lap, and over to the boxes for the stop.
    const double Look = 6+.35*V, At = Lane.Along+Look;
    const bool Beside = Stop ? At>Mine-16 : At<Mine+9;
    const FVector Aim = Car->GetActorTransform().InverseTransformPosition(Road.PitPose(At,Out*(Beside ? 160 : At<30 || At>Road.Pit.Num()-40 ? 0 : -130),0).GetLocation());
    const double Angle = FMath::RadiansToDegrees(FMath::Atan2(2*266.5*Aim.Y,Aim.SizeSquared2D()));
    const double Lock = 33*Car->Drive->SteeringSetup.SteeringCurve.GetRichCurveConst()->Eval(V*2.23694f);
    Pilot.Steer = FMath::Sign(Angle)*FMath::Sqrt(FMath::Min(1.,FMath::Abs(Angle)/FMath::Max(Lock,1.)));
    Pilot.Throttle = V<Pace-.2 ? FMath::Clamp((Pace-V)*.4+.12,0.,.7) : 0;
    Pilot.Brake = FMath::Clamp((V-Pace)*.35,0.,1.);
    const int32 Gear = V<9 ? 1 : 2;
    if (Car->Drive->GetTargetGear()!=Gear && Car->Drive->GetTargetGear()==Car->Drive->GetCurrentGear()) Car->Drive->SetTargetGear(Gear,V<1);
    Me.Idle = FMath::Abs(V)<.5 ? Me.Idle+Seconds : 0;
    if (Me.Idle>25)
    {
        UE_LOG(LogTemp,Display,TEXT("%s was stuck in the pit lane at %.0f m"),*Me.Name,Lane.Along);
        Car->PlaceAt(Rejoin(Car));
        Me.InLane = Me.Pitting = false;
        Me.Idle = 0;
        ++Me.Rescues;
    }
}

FTransform ARace::Rejoin(const ASkyline* Car) const
{
    const FEntrant* Me = Entrants.FindByPredicate([Car](const FEntrant& E) { return E.Car.Get()==Car; });
    if (!Me) return FTransform::Identity;
    for (int32 Back=0; Back<12; ++Back)
        for (double Side : {0.,-300.,300.})
        {
            const FTransform Spot = Track().Pose(Me->S-Back*7,Side,62);
            const bool Taken = Entrants.ContainsByPredicate([&](const FEntrant& E)
            {
                return &E!=Me && FVector::Dist(E.Car->GetActorLocation(),Spot.GetLocation())<(Side==0 ? 700 : 500);
            });
            if (!Taken) return Spot;
        }
    return Track().Pose(Me->S,0,62);
}

float ARace::Wake(const ASkyline* Car) const
{
    float Deepest = 0;
    const FVector Where = Car->GetActorLocation(), Heading = Car->GetActorForwardVector();
    for (const FEntrant& Entrant : Entrants)
    {
        const ASkyline* Other = Entrant.Car.Get();
        if (!Other || Other==Car || Other->GetVelocity().SizeSquared()<FMath::Square(500.)) continue;
        const FVector Gap_ = Other->GetActorLocation()-Where, Ahead = Other->GetActorForwardVector();
        const double Behind = Gap_|Ahead, Across = (Gap_-Ahead*Behind).Size();
        if (Behind<=0 || Behind>3500 || Across>=200) continue;
        Deepest = FMath::Max(Deepest,float(FMath::Clamp((3500-Behind)/3000,0.,1.)*(1-Across/200)*FMath::Max(0.,Heading|Ahead)));
    }
    return Deepest;
}

void ARace::DrawPanel(AHUD& Hud) const
{
    if (Entrants.IsEmpty()) return;
    const FEntrant& Me = Entrants[0];
    const double Now = GetWorld()->GetTimeSeconds();
    const float X = 20, Y = 106, Wide_ = 250;
    const FLinearColor Dim(.66f,.72f,.78f), Back(0,.01f,.03f,.85f), White = FLinearColor::White;
    Hud.DrawRect(Back,X,Y,Wide_,112);
    Hud.DrawText(FString::Printf(TEXT("P%d"),Position(0)),White,X+12,Y+6,nullptr,2.4f);
    Hud.DrawText(FString::Printf(TEXT("/ %d"),Entrants.Num()),Dim,X+62,Y+22);
    Hud.DrawText(TEXT("LAP"),Dim,X+140,Y+22);
    Hud.DrawText(FString::Printf(TEXT("%d/%d"),FMath::Min(Me.Laps.Num()+1,Phase==EPhase::Qualifying ? QualifyingLaps : LapCount),Phase==EPhase::Qualifying ? QualifyingLaps : LapCount),White,X+172,Y+10,nullptr,1.9f);
    const double Current = Phase==EPhase::Lights || (Phase==EPhase::Qualifying && !Me.Timed) ? 0 : Me.Finish>0 ? Me.Laps.Last() : Now-Me.LapStart;
    Hud.DrawText(TEXT("Lap"),Dim,X+12,Y+50);
    Hud.DrawText(FRaceTrack::Clock(Current),White,X+60,Y+46,nullptr,1.4f);
    Hud.DrawText(TEXT("Last"),Dim,X+12,Y+72);
    Hud.DrawText(FRaceTrack::Clock(Me.Laps.IsEmpty() ? 0 : Me.Laps.Last()),White,X+60,Y+72);
    Hud.DrawText(TEXT("Best"),Dim,X+12,Y+90);
    Hud.DrawText(FRaceTrack::Clock(Me.Best()),White,X+60,Y+90);

    const float Top = Y+118;
    Hud.DrawRect(Back,X,Top,Wide_,10+Entrants.Num()*20);
    for (int32 I=0; I<Order.Num(); ++I)
    {
        const FEntrant& Entrant = Entrants[Order[I]];
        const float Row = Top+6+I*20;
        if (Order[I]==0) Hud.DrawRect(FLinearColor(1,1,1,.12f),X,Row-1,Wide_,20);
        Hud.DrawText(FString::FromInt(I+1),Dim,X+12,Row+1);
        Hud.DrawRect(Entrant.Colour,X+30,Row+2,5,14);
        Hud.DrawText(Entrant.Name,White,X+44,Row+1);
        FString Note;
        if (Phase==EPhase::Qualifying || (Phase==EPhase::Lights && QualifyingLaps)) Note = Entrant.Quick>0 ? FRaceTrack::Clock(Entrant.Quick) : FString(TEXT("No time"));
        else if (Entrant.InLane && Phase==EPhase::Racing) Note = TEXT("Pits");
        else if (I==0) Note = Entrant.Finish>0 ? FRaceTrack::Clock(Entrant.Finish) : FString::Printf(TEXT("Lap %d"),FMath::Min(Entrant.Laps.Num()+1,LapCount));
        else if (Phase!=EPhase::Lights) Note = FString::Printf(TEXT("+%.1f"),Gap(Entrant,Entrants[Order[0]]));
        Hud.DrawText(Note,Dim,X+178,Row+1);
    }
    TArray<TPair<FVector,FLinearColor>> Dots;
    for (int32 I=Entrants.Num()-1; I>=0; --I) Dots.Emplace(Entrants[I].Car->GetActorLocation(),Entrants[I].Colour);
    Track().DrawMap(Hud,X,Top+16+Entrants.Num()*20,Wide_,176,Dots);
}

void ARace::DrawBanners(AHUD& Hud,UCanvas& Canvas) const
{
    if (Entrants.IsEmpty()) return;
    const float W = Canvas.SizeX, H = Canvas.SizeY, U = FMath::Min(W/1280.f,H/720.f);
    const UFont* Face = LoadObject<UFont>(nullptr,TEXT("/Engine/EngineFonts/Roboto.Roboto"));
    auto Text = [&](const FString& Value,float X,float Y,float Size,FLinearColor Ink,bool Bold=false,bool Centre=false)
    {
        FCanvasTextItem Item(FVector2D(X,Y),FText::FromString(Value),
            FSlateFontInfo(Face,FMath::Max(7,FMath::RoundToInt(Size*U)),Bold ? TEXT("Bold") : TEXT("Regular")),Ink);
        Item.bCentreX = Centre;
        Item.bCentreY = true;
        Canvas.DrawItem(Item);
    };
    const FLinearColor White(.85f,.87f,.9f), Grey(.27f,.3f,.35f), Accent(.8f,.37f,.045f), Dark(.004f,.006f,.01f,.9f);
    const double Since = Phase==EPhase::Lights ? 0 : GetWorld()->GetTimeSeconds()-Green;
    if (Phase==EPhase::Qualifying)
    {
        const FEntrant& Mine = Entrants[0];
        const FString Say = Mine.Dirty ? FString(TEXT("TRACK LIMITS    This lap does not count")) :
            Mine.Lost ? FString(TEXT("OFF THE CIRCUIT    R  Rejoin")) :
            Mine.Timed ? FString() : FString::Printf(TEXT("QUALIFYING    %d %s from the line    ENTER  Skip"),QualifyingLaps,QualifyingLaps==1 ? TEXT("lap") : TEXT("laps"));
        if (!Say.IsEmpty())
        {
            Hud.DrawRect(Dark,W/2-270*U,150*U,540*U,40*U);
            Text(Say,W/2,170*U,15,White,true,true);
        }
        return;
    }
    if (Phase==EPhase::Lights && Clock<0)
    {
        Hud.DrawRect(Dark,W/2-200*U,130*U,400*U,(54+34*Order.Num())*U);
        Text(TEXT("STARTING GRID"),W/2,154*U,14,Accent,true,true);
        for (int32 I=0; I<Order.Num(); ++I)
        {
            const FEntrant& Entrant = Entrants[Order[I]];
            const float Row = (188+34*I)*U;
            Text(FString::FromInt(I+1),W/2-176*U,Row,15,White,true);
            Hud.DrawRect(Entrant.Colour,W/2-148*U,Row-9*U,5*U,18*U);
            Text(Entrant.Name,W/2-134*U,Row,15,White,Order[I]==0);
            Text(Entrant.Quick>0 ? FRaceTrack::Clock(Entrant.Quick) : FString(TEXT("No time")),W/2+80*U,Row,14,Entrant.Quick>0 ? White : Grey);
        }
        return;
    }
    if (Phase==EPhase::Lights || Since<1.4)
    {
        // Five red lights come on one by one; the race starts when they go out.
        const float Box = 46*U, Left = W/2-2.5f*Box-6*U, Top = 150*U;
        Hud.DrawRect(Dark,Left,Top,5*Box+12*U,Box+12*U);
        for (int32 I=0; I<5; ++I)
        {
            const bool On = Phase==EPhase::Lights && Clock>=FirstLight+I*LightEvery;
            Hud.DrawRect(Phase!=EPhase::Lights ? FLinearColor(.02f,.75f,.12f) : On ? FLinearColor(.95f,.01f,.005f) : FLinearColor(.03f,.03f,.035f),
                Left+6*U+I*Box+4*U,Top+10*U,Box-8*U,Box-8*U);
        }
        Text(Phase==EPhase::Lights ? FString::FromInt(LapCount)+(LapCount==1 ? TEXT(" LAP") : TEXT(" LAPS")) : FString(TEXT("GO")),W/2,Top+Box+36*U,Phase==EPhase::Lights ? 16 : 30,White,true,true);
        return;
    }
    const FEntrant& Me = Entrants[0];
    const FEntrant& First = Winner();
    if (Phase==EPhase::Racing)
    {
        if (Me.InLane && !Demonstration) { DrawPit(Hud,Canvas); return; }
        FString Message;
        if (Me.Lost || Track().Locate(Me.Car->GetActorLocation()).Away>1800) Message = TEXT("OFF THE CIRCUIT    R  Rejoin    Drive away to leave the race");
        else if (First.Finish>0) Message = First.Name.ToUpper()+TEXT(" WINS    Finish your race");
        else if (MustStop && !Me.Stops && Me.Laps.Num()==LapCount-2 && LapCount>2 && GetWorld()->GetTimeSeconds()-Me.LapStart<5) Message = TEXT("PIT STOP STILL TO DO    This is the last lap for it");
        else if (LapCount>1 && Me.Laps.Num()==LapCount-1 && GetWorld()->GetTimeSeconds()-Me.LapStart<4) Message = TEXT("FINAL LAP");
        if (!Message.IsEmpty())
        {
            Hud.DrawRect(Dark,W/2-270*U,150*U,540*U,40*U);
            Text(Message,W/2,170*U,15,White,true,true);
        }
        return;
    }
    if (!ShowResults) return;

    const float Wide_ = 620*U, Row = 38*U, Tall = 190*U+Row*Entrants.Num(), X = W/2-Wide_/2, Y = 120*U;
    Hud.DrawRect(Dark,X,Y,Wide_,Tall);
    Hud.DrawRect(First.Colour,X,Y,Wide_,5*U);
    Text(TEXT("WINNER"),W/2,Y+30*U,13,Accent,true,true);
    Text(&First==&Me ? FString(TEXT("YOU WIN")) : First.Name.ToUpper(),W/2,Y+66*U,32,White,true,true);
    const float Columns[] = {X+24*U,X+58*U,X+260*U,X+400*U,X+520*U};
    const TCHAR* Heads[] = {TEXT(""),TEXT("DRIVER"),TEXT("TIME"),TEXT("GAP"),TEXT("BEST LAP")};
    for (int32 I=1; I<5; ++I) Text(Heads[I],Columns[I]+(I==1 ? 14*U : 0),Y+112*U,10,Grey,true);
    for (int32 I=0; I<Order.Num(); ++I)
    {
        const FEntrant& Entrant = Entrants[Order[I]];
        const float Middle = Y+128*U+I*Row+Row/2;
        Hud.DrawRect(FLinearColor(1,1,1,Order[I]==0 ? .13f : .035f),X+12*U,Middle-Row/2+2*U,Wide_-24*U,Row-4*U);
        Text(FString::FromInt(I+1),Columns[0],Middle,15,White,true);
        Hud.DrawRect(Entrant.Colour,Columns[1],Middle-9*U,5*U,18*U);
        Text(Entrant.Penalty>0 ? FString::Printf(TEXT("%s  +%.0f s"),*Entrant.Name,Entrant.Penalty) : Entrant.Name,Columns[1]+14*U,Middle,15,White,Order[I]==0);
        Text(Entrant.Finish>0 ? FRaceTrack::Clock(Entrant.Finish) : FString(TEXT("Running")),Columns[2],Middle,14,Entrant.Finish>0 ? White : Grey);
        if (I) Text(FString::Printf(TEXT("+%.3f"),Gap(Entrant,First)),Columns[3],Middle,14,White);
        Text(FRaceTrack::Clock(Entrant.Best()),Columns[4],Middle,14,White);
    }
    FString Mine = TEXT("Your laps    ");
    for (int32 I=0; I<Me.Laps.Num(); ++I)
        if (Me.Laps.Num()<=5 || I>=Me.Laps.Num()-5) Mine += FString::Printf(TEXT("%s    "),*FRaceTrack::Clock(Me.Laps[I]));
    const float Foot = Y+128*U+Row*Entrants.Num();
    Text(Mine.TrimEnd(),W/2,Foot+18*U,13,White,false,true);
    if (!Me.Car->Owned) Text(TEXT("ENTER  Hide      F9  Race again      Drive away to leave"),W/2,Foot+44*U,11,Grey,true,true);
}

void ARace::DrawPit(AHUD& Hud,UCanvas& Canvas) const
{
    const FEntrant& Me = Entrants[0];
    const float W = Canvas.SizeX, H = Canvas.SizeY, U = FMath::Min(W/1280.f,H/720.f);
    const UFont* Face = LoadObject<UFont>(nullptr,TEXT("/Engine/EngineFonts/Roboto.Roboto"));
    auto Text = [&](const FString& Value,float X,float Y,float Size,FLinearColor Ink,bool Bold=false,bool Centre=false)
    {
        FCanvasTextItem Item(FVector2D(X,Y),FText::FromString(Value),
            FSlateFontInfo(Face,FMath::Max(7,FMath::RoundToInt(Size*U)),Bold ? TEXT("Bold") : TEXT("Regular")),Ink);
        Item.bCentreX = Centre;
        Item.bCentreY = true;
        Canvas.DrawItem(Item);
    };
    const FLinearColor White(.85f,.87f,.9f), Grey(.27f,.3f,.35f), Accent(.8f,.37f,.045f), Dark(.004f,.006f,.01f,.9f);
    const float X = W/2-210*U, Y = 130*U, Wide_ = 420*U;
    if (Me.Service>0 || !Me.Pitting)
    {
        Hud.DrawRect(Dark,X,Y,Wide_,64*U);
        Text(TEXT("PIT LANE"),W/2,Y+18*U,13,Accent,true,true);
        Text(Me.Service>0 ? FString::Printf(TEXT("%.1f"),Me.Service) : Me.Speeding ? FString::Printf(TEXT("SPEEDING   +%.0f s"),SpeedingCost) :
            Me.Car->Drive->GetForwardSpeed()*.01>PitLimit-1 ? FString(TEXT("60 km/h")) : Me.Stops ? FString(TEXT("Go")) : FString(TEXT("60 km/h    Stop between the boards")),
            W/2,Y+43*U,Me.Service>0 ? 20 : 15,White,true,true);
        return;
    }
    const float Fuel = Me.Car->Systems.Fuel;
    Hud.DrawRect(Dark,X,Y,Wide_,196*U);
    Text(TEXT("PIT STOP"),W/2,Y+20*U,14,Accent,true,true);
    const FString Rows[3][2] = {
        {TEXT("Tyres"),AskTyres<0 ? FString(TEXT("Keep these")) : FString(Tire::Kind(AskTyres).Name)},
        {TEXT("Fuel"),FString::Printf(TEXT("+%.0f L   (%.0f L in the tank)"),AskFuel,Fuel)},
        {TEXT("Repairs"),!Me.Car->Damage->Mechanical() ? FString(TEXT("Nothing broken")) : AskRepair ? FString(TEXT("Yes")) : FString(TEXT("No"))}};
    for (int32 I=0; I<3; ++I)
    {
        const float Middle = Y+(56+34*I)*U;
        if (I==AskRow) Hud.DrawRect(FLinearColor(1,1,1,.13f),X+12*U,Middle-15*U,Wide_-24*U,30*U);
        Text(Rows[I][0],X+26*U,Middle,14,White,I==AskRow);
        Text(Rows[I][1],X+150*U,Middle,14,I==AskRow ? White : Grey);
    }
    Text(FString::Printf(TEXT("ENTER  Start work, %.0f s        ARROWS  Change"),ServiceTime(Me,AskTyres>=0,FMath::Min(AskFuel,65-Fuel),AskRepair)),W/2,Y+174*U,12,Accent,true,true);
}
