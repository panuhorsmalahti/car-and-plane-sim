#include "Film.h"
#include "Airfields.h"
#include "PersonRig.h"
#include "Components/RectLightComponent.h"
#include "Airliner.h"
#include "EngineUtils.h"
#include "CarDamage.h"
#include "Helsinki.h"
#include "HelsinkiTraffic.h"
#include "Race.h"
#include "SimGameMode.h"
#include "SimSettings.h"
#include "Skyline.h"
#include "Camera/CameraComponent.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "LakeRoad.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

// What the film shows. City streets: rows run north every 42 m, columns run east every 240 m.
namespace
{
    double Smoothly(double T) { T = FMath::Clamp(T,0.,1.); return T*T*(3-2*T); }
    double Row(int32 I) { return -7000.-I*4200; }
    double Column(int32 I) { return -50400.+I*24000; }

    // Lane keeping to the right of the given street corners, with rounded turns.
    TArray<FVector> Route(const TArray<FVector2D>& Corners,double Lane,double Round)
    {
        TArray<FVector2D> P;
        for (int32 I=0; I<Corners.Num(); ++I)
        {
            const FVector2D In = (Corners[I]-Corners[FMath::Max(0,I-1)]).GetSafeNormal(), Out = (Corners[FMath::Min(I+1,Corners.Num()-1)]-Corners[I]).GetSafeNormal();
            const FVector2D A = In.IsZero() ? Out : In, B = Out.IsZero() ? In : Out;
            const FVector2D RightA(-A.Y,A.X), RightB(-B.Y,B.X);
            if (A.Equals(B)) P.Add(Corners[I]+RightA*Lane);
            else P.Add(Corners[I]+(RightA+RightB)*Lane);
        }
        TArray<FVector> Way;
        auto To = [&](FVector2D Q)
        {
            if (Way.IsEmpty()) { Way.Add(FVector(Q,0)); return; }
            const FVector From = Way.Last();
            const int32 N = FMath::Max(1,FMath::RoundToInt(FVector::Dist2D(From,FVector(Q,0))/100));
            for (int32 K=1; K<=N; ++K) Way.Add(FMath::Lerp(From,FVector(Q,0),double(K)/N));
        };
        To(P[0]);
        for (int32 I=1; I+1<P.Num(); ++I)
        {
            const FVector2D A = (P[I]-P[I-1]).GetSafeNormal(), B = (P[I+1]-P[I]).GetSafeNormal();
            To(P[I]-A*Round);
            for (int32 K=1; K<=12; ++K)
            {
                const double T = K/12.;
                To(FMath::Lerp(FMath::Lerp(P[I]-A*Round,P[I],T),FMath::Lerp(P[I],P[I]+B*Round,T),T));
            }
        }
        To(P.Last());
        return Way;
    }
}

void AFilm::Studio()
{
    // The sun stands at 205 degrees; park where the road points the wanted way.
    auto Park = [this](double Heading)
    {
        Driving = false;
        double Best = 1e9, S = 0;
        for (int32 I=0; I<Game->Track.Path.Num(); I+=5)
            if (const double Off = FMath::Abs(FRotator::NormalizeAxis(Game->Track.Pose(I,0,0).Rotator().Yaw-Heading)); Off<Best-.5) { Best = Off; S = I; }
        Car->PlaceAt(Game->Track.Pose(S,-60,62));
        Car->Held = true;
        while (Car->Inside()) Car->NextView();
        Mine();
    };
    // Outside
    Add(TEXT("orbit"),8,[this](double T)
    {
        const double A = FMath::DegreesToRadians(-24+118*Smoothly((T+1.2)/9.4)), R = 690;
        Look(Side(*Car,{R*FMath::Cos(A),R*FMath::Sin(A),62+30*FMath::Sin(T*.35)}),Side(*Car,{0,0,2}),46);
    }).Begin = [=] { Park(175); };
    Add(TEXT("nose"),3.5,[this](double T)
    {
        const FTransform& Body = Car->GetActorTransform();
        Look(Body.TransformPosition({345-10*T,-150+42*T,8}),Body.TransformPosition({170,-20+6*T,-4}),42);
    }).Begin = [=] { Park(215); };
    Add(TEXT("tail"),3.5,[this](double T)
    {
        Look(Side(*Car,{-400,210-55*T,58}),Side(*Car,{-120,0,18}),44);
    }).Begin = [=] { Park(50); };
    // Inside: the car's own cabin view first, then closer.
    auto Sit = [this,Park]
    {
        Park(100);
        while (!Car->Inside()) Car->NextView();
        Mine();
        // Eyes get used to the shade in here.
        Adapt(.9f);
    };
    auto In = [this](FVector From,FVector To,double Fov)
    {
        const FTransform& Body = Car->GetActorTransform();
        Look(Body.TransformPosition(From),Body.TransformPosition(To),Fov);
    };
    Add(TEXT("cabin"),6,[=](double T)
    {
        const double K = Smoothly(T/6);
        In({-55,FMath::Lerp(-12.,14.,K),66},{70,FMath::Lerp(4.,16.,K),34},76);
    }).Begin = Sit;
    Add(TEXT("dials"),4,[=](double T)
    {
        In({-22+1.5*T,34,63},{40,30-3*T,40},48);
    }).Begin = Sit;
    Add(TEXT("console"),4,[=](double T)
    {
        In({-38,12-2*T,62},{18+4*T,0,10+3*T},50);
    }).Begin = Sit;
}

void AFilm::City()
{
    // Along the fourth street, right across town and on towards the cathedral.
    Road = Route({{Column(0)+1500,Row(4)},{Column(2),Row(4)},{Column(2),Row(12)},{Column(4)+200,Row(12)}},175,900);
    auto From = [this](int32 I,double Speed,double To)
    {
        return [=,this] { while (Car->Inside()) Car->NextView(); SetOff(I,Speed); Pace = To; Mine(); };
    };
    Add(TEXT("above"),6,[this](double T)
    {
        const FVector C = Car->GetActorLocation();
        Look(FVector(C.X-2500+150*T,C.Y-175,1750-190*T),C+FVector(700,-60,0),50);
    }).Begin = From(90,14,16);
    Add(TEXT("street"),5,[this](double T)
    {
        if (T<=-1.19) Held = Side(*Car,{8800,430,0});
        Look({Held.X,Held.Y,95},Car->GetActorLocation()+FVector(0,0,10),FMath::Clamp(62-T*4,40.,62.));
    }).Begin = From(170,15,17);
    Add(TEXT("chase"),6,[this](double) {}).Begin = [this] { while (Car->Inside()) Car->NextView(); SetOff(360,15); Pace = 17; Cut(Car); };
    Shots.Last().Hud = true;
    Add(TEXT("beside"),5,[this](double T)
    {
        Look(Side(*Car,{330-70*T,620,22}),Side(*Car,{20,0,0}),48);
    }).Begin = From(660,12,15);
    Add(TEXT("driver"),6,[this](double T)
    {
        if (T>1 && T<2.4) Car->ApplyLookInput(-1.5,0);
        if (T>3 && T<4.4) Car->ApplyLookInput(1.5,0);
    }).Begin = [this] { SetOff(860,12); Pace = 15; while (!Car->Inside()) Car->NextView(); Cut(Car); Adapt(.5f); };
    Add(TEXT("cathedral"),6,[this](double T)
    {
        Look(Side(*Car,{-1150,-260+40*T,95+14*T}),Side(*Car,{900,-150,190}),50);
    }).Begin = From(930,14,16);
    // Out of town in traffic.
    Add(TEXT("motorway"),7,[this](double T)
    {
        Look(Side(*Car,{-1050+60*T,-230,300}),Side(*Car,{900,-60,0}),52);
    }).Begin = [this]
    {
        while (Car->Inside()) Car->NextView();
        Road.Reset();
        for (double Y=90000; Y<200000; Y+=200)
        {
            const FVector2D T = FVector2D(Helsinki::RoadX(Y+100)-Helsinki::RoadX(Y-100),200).GetSafeNormal();
            Road.Add(FVector(Helsinki::RoadX(Y)-T.Y*265,Y+T.X*265,0));
        }
        // Fifty metres behind a car that is going our way.
        int32 Best = 40;
        for (int32 I=0; I<Game->Traffic->CarCount(); ++I)
        {
            const FVector P = Game->Traffic->CarPosition(I);
            for (int32 K=60; K<300; ++K) if (FVector::Dist2D(P,Road[K])<150) { Best = K-25; break; }
        }
        SetOff(Best,17); Pace = 17.5; Mine();
    };
}

void AFilm::Weather()
{
    Road = Route({{Column(0)+1500,Row(12)},{Column(4)+200,Row(12)}},175,900);
    auto Set = [this](FSimWeather::EMode Mode,float Rain,float Mist,float Wet)
    {
        Game->Weather.Mode = Mode; Game->Weather.Rain = Rain; Game->Weather.Mist = Mist; Game->Weather.Wetness = Wet;
    };
    auto Go = [this](int32 I,double Speed)
    {
        while (Car->Inside()) Car->NextView();
        SetOff(I,Speed); Pace = Speed; Mine();
    };
    // One place while the weather goes round.
    auto& Turn = Add(TEXT("turning"),12,[=,this](double T)
    {
        if (T>1 && T<4.5) Game->Weather.Mode = FSimWeather::Shower;
        else if (T>=4.5 && T<8) Game->Weather.Mode = FSimWeather::Fog;
        else if (T>=8) { Game->Weather.Mode = FSimWeather::Clear; Game->Weather.Wetness = FMath::Max(0.,Game->Weather.Wetness-.006); }
        Look({33500+T*60,Row(12)+500,1250},{56000,-58400,1900},56);
    });
    Turn.Begin = [=,this] { Set(FSimWeather::Clear,0,0,0); Go(815,7); };
    Add(TEXT("rain"),5,[this](double T)
    {
        Look(Side(*Car,{600-50*T,-430,45}),Side(*Car,{0,0,15}),52);
    }).Begin = [=] { Set(FSimWeather::Shower,1,0,1); Go(200,14); };
    Shots.Last().Settle = 2;
    Add(TEXT("wetcabin"),5,[](double) {}).Begin = [=,this]
    {
        Set(FSimWeather::Shower,1,0,1);
        Go(330,15);
        while (!Car->Inside()) Car->NextView();
        Cut(Car);
        Adapt(.6f);
    };
    Add(TEXT("fog"),6,[this](double T)
    {
        if (T<=-1.9) Held = Side(*Car,{9200,420,0});
        Look({Held.X,Held.Y,120},Car->GetActorLocation()+FVector(0,0,20),44);
    }).Begin = [=] { Set(FSimWeather::Fog,0,1,.7f); Go(420,15); };
    Shots.Last().Settle = 2;
}

void AFilm::Race()
{
    auto Start = [this]
    {
        while (Car->Inside()) Car->NextView();
        Game->StartRace(*Car);
        Game->Race->Demonstration = true;
        Game->Race->LapCount = 1;
        // Rivals a little below their best keep the field together and give the player someone to pass.
        for (int32 I=1; I<Game->Race->Entrants.Num(); ++I)
            for (float& Speed : Game->Race->Entrants[I].Pace) Speed *= .93f;
        Mine();
    };
    // Any of these shots can be taken alone.
    if (FParse::Param(FCommandLine::Get(),TEXT("FilmAlone"))) Start();
    auto Own = [this] { return Game->Race->Entrants[0].Progress; };
    auto Track = [this](double S,double Across,double Up)
    {
        FVector P = Game->Track.Pose(S,Across,0).GetLocation();
        P.Z = Floor(P)+Up;
        return P;
    };
    // Between the player and the closest rival, while there is one.
    auto Pack = [this]
    {
        const FVector Me = Car->GetActorLocation();
        FVector Other = Me;
        double Best = 3500;
        for (const auto& E : Game->Race->Entrants)
            if (const double Away = FVector::Dist(E.Car->GetActorLocation(),Me); E.Car.Get()!=Car && Away<Best) { Best = Away; Other = E.Car->GetActorLocation(); }
        return FMath::Lerp(Me,Other,.5*Smoothly((3500-Best)/1500));
    };
    auto& Grid = Add(TEXT("grid"),4.5,[=,this](double T)
    {
        // Low along the grid, then up as the lights go out.
        const double K = Smoothly(T/6);
        Look(Track(2+4*K,330-160*K,55+180*K),FMath::Lerp(Game->Track.Pose(-20,-20,60).GetLocation(),Car->GetActorLocation(),Smoothly((T-1)/2)),FMath::Lerp(50.,58.,K));
    });
    Grid.Begin = Start;
    Grid.Ready = [this] { return true; };
    Grid.Settle = 1.5;
    auto& Behind = Add(TEXT("chase"),3.5,[](double) {});
    Behind.Begin = [this] { Cut(Car); };
    Behind.Ready = [=] { return Own()>120; };
    Behind.Hud = true;
    // Beside the road at the place near S with the clearest view of it.
    auto Passing = [&](const TCHAR* Name,double Length,double S,double Lens)
    {
        auto Spot = MakeShared<TPair<double,FVector>>(S,FVector::ZeroVector);
        auto& Shot = Add(Name,Length,[=,this](double T)
        {
            const FVector To = Pack();
            Smooth = T<-1 ? To : FMath::VInterpTo(Smooth,To,1./60,10);
            const FVector From = Spot->Value;
            const double Metres = FVector::Dist(From,Smooth)/100;
            Look(From,Smooth+FVector(0,0,20),FMath::Clamp(FMath::RadiansToDegrees(2*FMath::Atan(Lens/FMath::Max(Metres,1.))),20.,72.));
        });
        Shot.Begin = [=,this]
        {
            while (Car->Inside()) Car->NextView();
            Mine();
            int32 Best = -1;
            for (double At=S-90; At<=S+90; At+=10)
                for (double Hand : {-1.,1.})
                {
                    const double Half = Game->Track.Half[FMath::RoundToInt(At)];
                    const FVector P = Track(At,Hand*(Half+330),190);
                    int32 Seen = 0;
                    FCollisionQueryParams Query(SCENE_QUERY_STAT(FilmView),false,Car);
                    for (double D=-80; D<=70; D+=5)
                        Seen += !GetWorld()->LineTraceTestByChannel(P,Game->Track.Pose(At+D,0,90).GetLocation(),ECC_Visibility,Query);
                    if (Seen>Best) { Best = Seen; *Spot = {At,P}; }
                }
            UE_LOG(LogTemp,Display,TEXT("Film camera at %.0f m sees %d of 31 points"),Spot->Key,Best);
        };
        Shot.Ready = [=] { return Own()>Spot->Key-75; };
    };
    Passing(TEXT("side1"),2.5,790,9);
    auto& Sky = Add(TEXT("heli"),3.5,[=,this](double T)
    {
        const FVector To = Pack();
        Smooth = T<-1.1 ? To : FMath::VInterpTo(Smooth,To,1./60,14);
        const double A = .5+T*.09;
        Look(Smooth+FVector(2900*FMath::Cos(A),2900*FMath::Sin(A),2000),Smooth,62);
    });
    Sky.Begin = [this] { Mine(); };
    Sky.Ready = [=] { return Own()>940; };
    auto& Cabin = Add(TEXT("driver"),3.5,[](double) {});
    Cabin.Begin = [this] { while (!Car->Inside()) Car->NextView(); Cut(Car); Adapt(.5f); };
    Cabin.Ready = [=] { return Own()>1230; };
    Passing(TEXT("side2"),2,1800,9);
    auto& Bumper = Add(TEXT("wheels"),2.5,[this](double T)
    {
        Look(Side(*Car,{-330,-175,-8}),Side(*Car,{300,-60,10}),66);
    });
    Bumper.Begin = [this] { Mine(); };
    Bumper.Ready = [=] { return Own()>2050; };
    auto& Flag = Add(TEXT("finish"),3.5,[=,this](double T)
    {
        Smooth = FMath::VInterpTo(T<-1 ? Pack() : Smooth,Pack(),1./60,9);
        Look(Track(24,560,230),Smooth,FMath::Clamp(30+T*8,30.,52.));
    });
    Flag.Begin = [this] { Mine(); };
    Flag.Ready = [=,this] { return Own()>Game->Track.Path.Num()-110; };
    // Two cars being worked on in the pits.
    auto& Pits = Add(TEXT("pits"),2,[=,this](double)
    {
        const double Side = Game->Track.PitSide();
        Look(Game->Track.PitPose(74,-Side*330,330).GetLocation(),Game->Track.PitPose(100,Side*120,40).GetLocation(),55);
    });
    Pits.Begin = [=,this]
    {
        Start();
        for (int32 I : {1,2}) Game->Race->Entrants[I].Car->PlaceAt(Game->Track.PitPose(Game->Race->Box(I),Game->Track.PitSide()*160,62));
        Car->PlaceAt(Game->Track.PitPose(Game->Race->Box(0),Game->Track.PitSide()*160,62));
    };
    Pits.Ready = [] { return true; };
    Pits.Settle = 2;
    // The ghost of the best lap just ahead.
    auto& Spirit = Add(TEXT("ghost"),2,[](double) {});
    Spirit.Begin = [=,this]
    {
        while (Car->Inside()) Car->NextView();
        if (Game->Race) Game->Race->End();
        auto& Lap = Game->Track;
        Lap.BestTape.Reset();
        for (int32 I=0; I<400; ++I)
        {
            const FTransform P = Lap.Pose(18+I*.15,-170,62);
            Lap.BestTape.Add({FVector3f(P.GetLocation()),FQuat4f(P.GetRotation())});
        }
        Lap.TapeTime = 40;
        Car->PlaceAt(Lap.Pose(2,170,62));
        Car->Held = true;
        Cut(Car);
    };
    Spirit.Frame = [this](double) { Game->Track.Running = true; Game->Track.LapStart = GetWorld()->GetTimeSeconds()-2; };
    Spirit.Ready = [] { return true; };
    Spirit.Hud = true;
}

void AFilm::Crash()
{
    // A garden wall across the end of a street, laid in the game's own brick.
    const FVector Base(Column(4)+900,Row(5),0);
    auto Build = [this,Base](FVector At,FVector Size,const TCHAR* Finish,FLinearColor Shade)
    {
        auto* Wall = GetWorld()->SpawnActor<AActor>();
        auto* Mesh = NewObject<UStaticMeshComponent>(Wall);
        Wall->SetRootComponent(Mesh);
        Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
        Mesh->SetWorldLocation(Base+At);
        Mesh->SetWorldScale3D(Size/100);
        Mesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));
        Mesh->RegisterComponent();
        if (auto* Look_ = LoadObject<UMaterialInterface>(nullptr,Finish))
            Mesh->CreateDynamicMaterialInstance(0,Look_)->SetVectorParameterValue(TEXT("Color"),Shade);
    };
    const FLinearColor Red(.37f,.103f,.052f), Grey(.36f,.36f,.34f);
    const TCHAR* Brick = TEXT("/Game/Environment/M_Brick.M_Brick");
    const TCHAR* Stone = TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");
    Build({0,0,125},{40,1700,250},Brick,Red);
    Build({0,0,256},{56,1720,12},Stone,Grey);
    for (double Y : {-850.,-425.,425.,850.})
    {
        Build({0,Y,140},{66,66,280},Brick,Red);
        Build({0,Y,286},{82,82,14},Stone,Grey);
    }
    Road = Route({{Column(4)-9000,Row(5)},{Base.X+9000,Row(5)}},40,900);
    // The same accident each time, seen from somewhere else.
    auto Again = [this]
    {
        Car->Repair();
        while (Car->Inside()) Car->NextView();
        SetOff(4,18.5);
        Pace = 21;
        Mine();
    };
    // Hands off when the wall is there; nobody keeps driving after that.
    auto Stop = [this,Base]
    {
        if (Car->GetActorLocation().X>Base.X-420) { Driving = false; Car->Pilot.Throttle = 0; Car->Pilot.Brake = 1; Car->Pilot.Steer = 0; }
    };
    auto Near = [this,Base](double Metres) { return [=,this] { return Car->GetActorLocation().X>Base.X-Metres*100; }; };
    auto& Wide = Add(TEXT("wide"),3.5,[=,this](double T)
    {
        Stop();
        Smooth = T<-.45 ? Car->GetActorLocation() : FMath::VInterpTo(Smooth,Car->GetActorLocation(),1./60,8);
        Look(Base+FVector(-1050,880,130),Smooth+FVector(40,0,10),56);
    });
    Wide.Begin = Again; Wide.Ready = Near(52); Wide.Settle = .5;
    auto& Slow = Add(TEXT("slow"),4.5,[=,this](double T)
    {
        Stop();
        Look(Base+FVector(-800,-600,62),Base+FVector(-250,0,62),50);
    });
    Slow.Begin = Again; Slow.Ready = Near(15); Slow.Settle = 1; Slow.Slow = .16;
    auto& Top = Add(TEXT("top"),2.5,[=,this](double T)
    {
        Stop();
        Look(Base+FVector(-900,300,800),Base+FVector(-290,0,30),50);
    });
    Top.Begin = Again; Top.Ready = Near(13); Top.Settle = .6; Top.Slow = .35;
    // What it leaves on the asphalt, close up.
    auto& Litter = Add(TEXT("litter"),3,[this](double T)
    {
        Look(Side(*Car,{470-20*T,-250,5}),Side(*Car,{270,-40,-50}),44);
    });
    Litter.Begin = [this,Base]
    {
        Driving = false;
        Car->Pilot = {};
        Car->Pilot.Brake = 1;
        Car->Repair();
        Car->PlaceAt(FTransform(FRotator(0,0,0),Base+FVector(-1500,60,62)));
        Mine();
        // A post in the nose, then something heavy in the door.
        const FTransform& Body = Car->GetActorTransform();
        Car->Damage->Strike(13,0,Body.TransformPosition({224,-20,-12}),-Body.GetUnitAxis(EAxis::X),false,13);
        Car->Damage->Strike(10.5,0,Body.TransformPosition({30,-88,10}),Body.GetUnitAxis(EAxis::Y),false,10.5);
    };
    Litter.Settle = 2.5;
    auto Same = Litter.Begin;
    auto& Pane = Add(TEXT("glass"),3,[this](double T)
    {
        Look(Side(*Car,{130-12*T,-330,20}),Side(*Car,{0,-125,-42}),44);
    });
    Pane.Begin = Same; Pane.Settle = 2.5;
    // Pulled back from the wall to see what is left of the front.
    Add(TEXT("wreck"),3,[this](double T)
    {
        const double A = FMath::DegreesToRadians(-62+74*Smoothly((T+1.5)/8));
        Look(Side(*Car,{90+560*FMath::Cos(A),560*FMath::Sin(A),80}),Side(*Car,{100,0,4}),46);
    }).Begin = [this,Base]
    {
        Driving = false;
        Car->Pilot = {};
        Car->PlaceAt(FTransform(FRotator(0,-8,0),Base+FVector(-1500,60,62)));
        Mine();
    };
    Shots.Last().Settle = 1.5;
}

void AFilm::Fly()
{
    auto State = [this]() -> const FlightState& { return Jet->Readings(); };
    auto Inside = [this](bool Wanted) { if (Jet->Inside()!=Wanted) for (int32 I=0; I<(Wanted ? 2 : 1); ++I) Key(EKeys::C); };
    auto Deck = [this](FVector From,FVector To,double Fov)
    {
        const FTransform& Body = Jet->GetActorTransform();
        Look(Body.TransformPosition(From),Body.TransformPosition(To),Fov);
    };
    // Standing at the threshold.
    Add(TEXT("ready"),3,[this](double T)
    {
        const double A = FMath::DegreesToRadians(-52+26*Smoothly((T+1)/7));
        Look(Side(*Jet,{600+4300*FMath::Cos(A),4300*FMath::Sin(A),-60+40*T}),Side(*Jet,{300,0,120}),52);
    }).Begin = [=,this] { Inside(false); Mine(); };
    // The flight deck: overhead, displays and pedestal.
    Add(TEXT("deck"),3.5,[=](double T)
    {
        const double K = Smoothly(T/7);
        Deck({1330-10*K,FMath::Lerp(-38.,30.,K),168},{1470,FMath::Lerp(-8.,6.,K),FMath::Lerp(118.,128.,K)},82);
    }).Begin = [=,this] { Inside(true); Mine(); };
    Add(TEXT("overhead"),2,[=](double T)
    {
        Deck({1322,0,128},{1420-6*T,0,186+4*T},62);
    }).Begin = [=,this] { Inside(true); Mine(); };
    auto& Roll = Add(TEXT("roll"),3.5,[this](double T)
    {
        Look({21000,Helsinki::Runway+4300,160},Jet->GetActorLocation()+FVector(300,0,60),FMath::Clamp(26+T*5,26.,60.));
    });
    Roll.Begin = [=,this] { Inside(false); Mine(); Key(EKeys::T); };
    Roll.Ready = [=] { return State().north>40; };
    // From the captain's seat, sitting tall enough to see the runway over the glareshield.
    auto Seat = [=](double) { Deck({1390,-49,162},{1490,-47,151},66); };
    auto& Rotate = Add(TEXT("rotate"),4,Seat);
    Rotate.Begin = [=,this] { Inside(true); Mine(); };
    Rotate.Ready = [=] { return State().knots>118; };
    auto& Climb = Add(TEXT("climb"),3.5,[this](double T)
    {
        if (T<=-1.19) Held = Jet->GetActorLocation()+FVector(46000,0,0);
        const FVector From(Held.X,Helsinki::Runway-17000,1500);
        Look(From,Jet->GetActorLocation(),FMath::Clamp(FMath::RadiansToDegrees(2*FMath::Atan(3000/FVector::Dist(From,Jet->GetActorLocation()))),12.,50.));
    });
    Climb.Begin = [=,this] { Inside(false); Mine(); };
    Climb.Ready = [=] { return State().height>25; };
    auto& Beside = Add(TEXT("beside"),4,[this](double T)
    {
        Look(Side(*Jet,{2600-420*T,-4700,500}),Side(*Jet,{0,0,60}),52);
    });
    Beside.Begin = [this] { Mine(); };
    Beside.Ready = [=] { return State().height>200 && State().bank<-12; };
    auto& Window = Add(TEXT("flightdeck"),3.5,[this](double T)
    {
        // A glance out to the left, then across to the first officer's side.
        const double Yaw = T<3 ? -20*Smoothly((T-.4)/2) : FMath::Lerp(-20.,32.,Smoothly((T-3)/3.2));
        Jet->ApplyLookInput((Yaw-Jet->GetLookYaw())/.25,0);
    });
    Window.Begin = [=,this] { Inside(true); Cut(Jet); };
    Window.Ready = [=] { return State().height>280 && State().north<3200 && State().east<-3000; };
    auto& Over = Add(TEXT("downwind"),3.5,[this](double T)
    {
        Look(Side(*Jet,{-6200+300*T,2100,1500}),Side(*Jet,{1500,0,-100}),58);
    });
    Over.Begin = [=,this] { Inside(false); Mine(); };
    Over.Ready = [=] { return State().north<0 && State().east<-3000; };
    auto& Final = Add(TEXT("final"),4,Seat);
    Final.Begin = [=,this] { Inside(true); Mine(); };
    Final.Ready = [=] { return State().north<-600 && State().north>-1600 && FMath::Abs(State().east)<60; };
    auto& Touch = Add(TEXT("touchdown"),4.5,[this](double T)
    {
        Smooth = T<-.7 ? Jet->GetActorLocation() : FMath::VInterpTo(Smooth,Jet->GetActorLocation(),1./60,14);
        const double Metres = FVector::Dist(FVector(62000,Helsinki::Runway+5200,190),Smooth)/100;
        Look({62000,Helsinki::Runway+5200,190},Smooth+FVector(0,0,40),FMath::Clamp(FMath::RadiansToDegrees(2*FMath::Atan(26/Metres)),13.,64.));
    });
    Touch.Begin = [=,this] { Inside(false); Mine(); };
    Touch.Ready = [=] { return State().north>-150 && FMath::Abs(State().east)<60 && State().height<40; };
    Touch.Settle = .8;
    auto& Brake = Add(TEXT("rollout"),3,[this](double T)
    {
        Look(Side(*Jet,{3000-160*T,4300,-40}),Side(*Jet,{150,0,70}),50);
    });
    Brake.Begin = [this] { Mine(); };
    Brake.Ready = [=] { return State().onGround!=0; };
}

void AFilm::Inspect()
{
    // Fixed viewpoints, to compare the picture before and after a change to the rendering.
    auto Stand = [this](FVector At,double Heading)
    {
        Driving = false;
        Car->PlaceAt(FTransform(FRotator(0,Heading,0),At));
        Car->Held = true;
        while (Car->Inside()) Car->NextView();
        Mine();
    };
    Add(TEXT("view_runway"),1,[this](double) { Look(Side(*Car,{560,-400,60}),Side(*Car,{40,0,-8}),46); }).Begin =
        [=] { Stand({120000,Helsinki::Runway-900,62},-150); };
    Add(TEXT("view_street"),1,[this](double) { Look(Side(*Car,{-900,260,130}),Side(*Car,{1500,-40,170}),62); }).Begin =
        [=] { Stand({Column(2)+300,Row(9)+320,62},0); };
    Add(TEXT("view_circuit"),1,[this](double) { Look(Side(*Car,{-760,-420,190}),Side(*Car,{900,60,20}),60); }).Begin = [=,this]
    {
        const FTransform Pose = Game->Track.Pose(300,-200,62);
        Stand(Pose.GetLocation(),Pose.Rotator().Yaw);
    };
    Add(TEXT("view_airport"),1,[](double) {}).Begin = [=,this]
    {
        Stand({-9000,Helsinki::Runway+9000,62},-60);
        TArray<AActor*> Jets;
        UGameplayStatics::GetAllActorsOfClass(this,AAirliner::StaticClass(),Jets);
        if (Jets.Num()) Look(Side(*Jets[0],{3900,-2700,-90}),Side(*Jets[0],{300,0,150}),58);
    };
    Add(TEXT("view_air"),1,[](double) {}).Begin = [this] { Mine(); Look({-60000,-30000,26000},{20000,-75000,0},62); };
    // Anywhere, from the command line: -FilmAt=x,y,height above the land,heading,pitch;... in metres and degrees.
    FString Spots;
    FParse::Value(FCommandLine::Get(),TEXT("FilmAt="),Spots,false);
    TArray<FString> Each;
    Spots.ParseIntoArray(Each,TEXT(";"));
    for (int32 I=0; I<Each.Num(); ++I)
    {
        TArray<FString> V;
        Each[I].ParseIntoArray(V,TEXT(","));
        if (V.Num()<5) continue;
        FVector From(FCString::Atod(*V[0])*100,FCString::Atod(*V[1])*100,0);
        const FVector Way = FRotator(FCString::Atod(*V[4]),FCString::Atod(*V[3]),0).Vector();
        const double Up = FCString::Atod(*V[2])*100;
        Add(*FString::Printf(TEXT("at%d"),I),2.5,[=,this](double)
        {
            const FVector Eye = From+FVector(0,0,Game->Land.Top(FVector2D(From))+Up);
            Look(Eye,Eye+Way*5000,62);
        }).Begin = [this]
        {
            Mine();
            // -FilmFront=250: fronts on their way over the region, that many seconds after a fine start.
            float Front;
            if (Game->Weather.Mode==FSimWeather::Auto || !FParse::Value(FCommandLine::Get(),TEXT("FilmFront="),Front)) return;
            Game->Weather.Mode = FSimWeather::Auto;
            for (float T=0; T<Front; T+=.1f) Game->Weather.Advance(.1f);
        };
    }
    Add(TEXT("view_lake"),1,[](double) {}).Begin = [this]
    {
        Mine();
        Look({FLakeRoad::JunctionX+9000,FLakeRoad::Y-900,420},{FLakeRoad::JunctionX+30000,FLakeRoad::Y+3500,60},64);
    };
    Add(TEXT("view_cabin"),1,[](double) {}).Begin = [=,this]
    {
        Stand({120000,Helsinki::Runway-900,62},-150);
        while (!Car->Inside()) Car->NextView();
        Cut(Car);
    };
    Add(TEXT("view_wet"),1,[this](double) { Look(Side(*Car,{560,-400,60}),Side(*Car,{40,0,-8}),46); }).Begin = [=,this]
    {
        Stand({120000,Helsinki::Runway-900,62},-150);
        Game->Weather.Mode = FSimWeather::Shower; Game->Weather.Rain = .8; Game->Weather.Wetness = 1;
    };
    Add(TEXT("dry"),1,[](double) {}).Begin = [this] { Game->Weather.Mode = FSimWeather::Clear; Game->Weather.Rain = Game->Weather.Mist = Game->Weather.Wetness = 0; };
    // Roads close up: the edge of a highway, a street, the runway's touchdown zone, the circuit and a field.
    auto Spot = [this](const TCHAR* Name,FVector From,FVector To,double Fov) { Add(Name,.6,[=,this](double) { Look(From,To,Fov); }).Begin = [this] { Mine(); }; };
    Spot(TEXT("road_edge"),{Helsinki::HomeX+20000,Helsinki::HomeY+35250,150},{Helsinki::HomeX+20900,Helsinki::HomeY+34700,0},62);
    Spot(TEXT("road_street"),{Column(2)+900,Row(9)+60,170},{Column(2)+2400,Row(9)-60,0},64);
    Spot(TEXT("near_road"),{Helsinki::HomeX+20300,Helsinki::HomeY+34980,60},{Helsinki::HomeX+20420,Helsinki::HomeY+34900,0},60);
    Spot(TEXT("near_street"),{Column(2)+1500,Row(9)+60,75},{Column(2)+1680,Row(9)-10,0},60);
    Spot(TEXT("near_grit"),{Column(2)+1500,Row(9)+60,28},{Column(2)+1540,Row(9)+45,0},50);
    Spot(TEXT("road_runway"),{4000,Helsinki::Runway-600,700},{26000,Helsinki::Runway+300,0},60);
    Spot(TEXT("road_field"),{-120000,250000,9000},{-160000,290000,0},64);
    {
        const FVector From = Game->Track.Pose(420,-300,190).GetLocation(), To = Game->Track.Pose(450,100,0).GetLocation();
        Spot(TEXT("road_circuit"),From,To,66);
    }
    // What grows wild: inside a wood, beside the road and at the lake.
    {
        FVector2D In(0,0), Verge(0,0);
        for (double Y=60000; Y<900000 && In.IsZero(); Y+=1700)
            for (double X=-300000; X<-90000; X+=1700)
                if (FUndergrowth::Ground(*Game,{X,Y})==FUndergrowth::Forest && FUndergrowth::Ground(*Game,{X+3500,Y})==FUndergrowth::Forest && FUndergrowth::Ground(*Game,{X-2500,Y})==FUndergrowth::Forest) { In = {X,Y}; break; }
        Spot(TEXT("wild_forest"),FVector(In,150),FVector(In.X+1500,In.Y+350,60),70);
        Spot(TEXT("shafts"),FVector(In,150),FVector(In,190)+FVector(FVector2D(Game->Clock.Sun()).GetSafeNormal()*1000,0),75);
        const int32 K = Game->Lake.Path.Num()/3;
        const FVector A = Game->Lake.Path[K], T = (Game->Lake.Path[K+1]-A).GetSafeNormal(), N = T^FVector::UpVector;
        // Grass that has been driven through, tall and mown, walked on and blown flat.
        auto Through = [this](const TCHAR* Name,FVector At,FVector Way,FVector From,FVector To,double Fov)
        {
            auto& Shot = Add(Name,.4,[=,this](double) { Look(From,To,Fov); });
            Shot.Begin = [=,this]
            {
                Mine();
                Car->PlaceAt(FTransform(Way.Rotation(),At+FVector(0,0,62)));
                CastChecked<UBoxComponent>(Car->GetRootComponent())->SetPhysicsLinearVelocity(Way*900);
            };
            Shot.Settle = 2;
        };
        Through(TEXT("grass_tall"),A+N*900,T,A-T*250+N*700+FVector(0,0,190),A+T*900+N*920,64);
        const FVector Mown(120000,Helsinki::Runway+6000,0);
        Through(TEXT("grass_track"),Mown,FVector(1,0,0),Mown+FVector(-150,-90,110),Mown+FVector(500,20,0),60);
        // The same lawn untouched, walked on, and rolled in a broad strip.
        for (int32 Kind=0; Kind<3; ++Kind)
        {
            const TCHAR* const Names[] = {TEXT("grass_still"),TEXT("grass_feet"),TEXT("grass_rolled")};
            const FVector Base = Mown+FVector(-2000-Kind*1500,0,0);
            Add(Names[Kind],.4,[=,this](double)
            {
                const FVector2D P(Base);
                if (Kind==1) for (int32 I=0; I<8; ++I) { const FVector2D F = P+FVector2D(20+I*70,I%2 ? 30 : 8); Game->Trod.Press(F,F+FVector2D(18,0),12,.85f,.8f); }
                if (Kind==2) Game->Trod.Press(P+FVector2D(0,20),P+FVector2D(800,20),70,1,1);
                // From the side: blades lying straight away from the eye look as if they stood.
                Look(Base+FVector(250,-170,75),Base+FVector(250,20,0),62);
            }).Begin = [this] { Mine(); };
        }
        for (const bool Blown : {false,true})
        {
            Add(Blown ? TEXT("grass_blast") : TEXT("grass_calm"),.4,[=,this](double)
            {
                if (Blown) Game->Trod.Blow(A-T*1300+N*1300+FVector(0,0,150),T,11000,1);
                Look(A+T*3000+N*500+FVector(0,0,170),A+T*4200+N*1150,64);
            }).Begin = [this] { Mine(); };
            Add(Blown ? TEXT("lawn_blast") : TEXT("lawn_calm"),.4,[=,this](double)
            {
                if (Blown) Game->Trod.Blow(Mown+FVector(-7500,0,150),FVector(1,0,0),11000,1);
                Look(Mown+FVector(-5600,300,60),Mown+FVector(-5300,650,0),50);
            }).Begin = [this] { Mine(); };
        }
        Spot(TEXT("wild_verge"),A+N*250+FVector(0,0,130),A+T*1500+N*1150+FVector(0,0,20),66);
        Spot(TEXT("wild_shore"),{FLakeRoad::JunctionX-5700,FLakeRoad::Y-3300,190},{FLakeRoad::JunctionX-7400,FLakeRoad::Y-4600,30},72);
        Spot(TEXT("water_edge"),{FLakeRoad::JunctionX-6100,FLakeRoad::Y+1200,170},{FLakeRoad::JunctionX-8200,FLakeRoad::Y+600,0},64);
        Spot(TEXT("water_sea"),{-21000,-70500,700},{-15000,-85000,0},66);
        Spot(TEXT("water_air"),{FLakeRoad::JunctionX+9000,FLakeRoad::Y-20000,16000},{FLakeRoad::JunctionX-21000,FLakeRoad::Y+6000,0},62);
        const FTransform Pose = Game->Track.Pose(900,0,0);
        Spot(TEXT("wild_circuit"),Pose.TransformPosition({0,-200,160}),Pose.TransformPosition({2500,1500,150}),66);
    }
    // Houses, at the door and on the roofs.
    const FVector House((25%20-10)*4800.,-9100.-4200,0);
    Spot(TEXT("house_door"),House+FVector(-900,-1750,170),House+FVector(-150,-940,190),62);
    Spot(TEXT("house_yard"),House+FVector(-1700,2700,170),House+FVector(300,900,900),75);
    Spot(TEXT("house_roof"),House+FVector(-3600,-3000,3900),House+FVector(1500,200,1200),62);
    Spot(TEXT("house_pane"),House+FVector(600,-1350,170),House+FVector(450,-940,185),60);
    // Furniture of the street, the airport and the circuit.
    Spot(TEXT("prop_street"),{-50400+1500+3900,-7000-4200*2+260,190},{-50400+1500+5300,-7000-4200*2+640,110},70);
    Spot(TEXT("prop_corner"),{-50400+300,-7000-4200*2+250,210},{-50400+2200,-7000-4200*2+380,170},60);
    Spot(TEXT("prop_gate"),{38000+3000,Helsinki::Stand+6800,420},{38000+3300,Helsinki::Stand+2000,300},80);
    Spot(TEXT("prop_ramp"),{38000+7200+5600,Helsinki::Stand+4100,200},{38000+7200+2600,Helsinki::Stand+2700,150},72);
    Spot(TEXT("garage"),{Helsinki::HomeX+340,Helsinki::HomeY+120,165},{Helsinki::HomeX+900,Helsinki::HomeY-250,110},86);
    Spot(TEXT("garage_out"),{Helsinki::HomeX+880,Helsinki::HomeY-420,170},{Helsinki::HomeX+300,Helsinki::HomeY+60,130},86);
    // The picture of the launcher's loading screen: the car on the circuit.
    for (int32 Kind=0; Kind<3; ++Kind)
    {
        const FTransform Pose = Game->Track.Pose(438,Kind==2 ? -150 : 60,62);
        auto& Shot = Add(*FString::Printf(TEXT("load_%d"),Kind),.4,[=,this](double)
        {
            const FVector From[] = {{680,390,80},{600,470,62},{700,-380,85}};
            Look(Car->GetActorTransform().TransformPosition(From[Kind]),Car->GetActorTransform().TransformPosition({10,Kind==2 ? -15. : 15.,Kind==1 ? 20. : 14.}),37);
        });
        Shot.Begin = [=,this]
        {
            while (Car->Inside()) Car->NextView();
            Mine();
            Car->Repair();
            Car->PlaceAt(FTransform(FRotator(Pose.Rotator().Pitch,Pose.Rotator().Yaw+(Kind==2 ? 14 : 10),0),Pose.GetLocation()));
            Car->Held = true;
            Game->Weather.Mode = FSimWeather::Clear; Game->Weather.Rain = Game->Weather.Wetness = Game->Weather.Mist = 0;
            Game->Clock.Set(Kind==2 ? 12.5f : 16.2f);
        };
        Shot.Settle = 2;
    }
    // The same places by the hour, with the lights on: (name, from, to, lens, hour, cover)
    auto Hour = [this](const TCHAR* Name,FVector From,FVector To,double Fov,float Clock,float Rain=0)
    {
        auto& Shot = Add(Name,.4,[=,this](double) { Look(From,To,Fov); });
        Shot.Begin = [=,this]
        {
            Mine();
            Game->Clock.Set(Clock);
            Game->Weather.Mode = Rain>0 ? FSimWeather::Shower : FSimWeather::Clear;
            Game->Weather.Rain = Game->Weather.Wetness = Rain; Game->Weather.Mist = 0;
            for (auto& Fitting : Game->Fittings) if (Fitting.Light.IsValid()) Fitting.Light->SetVisibility(true);
        };
        Shot.Settle = 1.5;
    };
    const FVector HomeAt(Helsinki::HomeX,Helsinki::HomeY,0), HangarAt(0,Helsinki::Stand,0);
    for (const bool Late : {false,true})
    {
        const float When = Late ? 24.4f : FSunClock::PhotoHour;
        Hour(Late ? TEXT("lit_garage_night") : TEXT("lit_garage"),HomeAt+FVector(340,120,165),HomeAt+FVector(900,-250,110),86,When);
        Hour(Late ? TEXT("lit_garage_out_night") : TEXT("lit_garage_out"),HomeAt+FVector(880,-420,170),HomeAt+FVector(300,60,130),86,When);
        Hour(Late ? TEXT("lit_hangar_night") : TEXT("lit_hangar"),HangarAt+FVector(2900,300,190),HangarAt+FVector(-2600,-1500,560),85,When);
        Hour(Late ? TEXT("lit_hangar_out_night") : TEXT("lit_hangar_out"),HangarAt+FVector(-6500,5200,250),HangarAt+FVector(0,1500,700),60,When);
    }
    {
        const FVector From(Column(2)+900,Row(9)+60,170), To(Column(2)+2400,Row(9)-60,120);
        Hour(TEXT("hour_noon"),From,To,64,FSunClock::PhotoHour);
        Hour(TEXT("hour_low"),From,To,64,20.2f);
        Hour(TEXT("hour_sunset"),From,To,64,21.55f);
        Hour(TEXT("hour_night"),From,To,64,24.4f);
        Hour(TEXT("hour_dawn"),From,To,64,5.35f);
        Hour(TEXT("hour_rain"),From,To,64,FSunClock::PhotoHour,1);
    }
    Spot(TEXT("prop_hangar"),{2900,Helsinki::Stand+300,190},{-2600,Helsinki::Stand-1500,560},85);
    Spot(TEXT("prop_hangar2"),{-2900,Helsinki::Stand-1900,190},{300,Helsinki::Stand+2300,260},85);
    // Where the airport's tarmac ends and the grass begins.
    Spot(TEXT("edge_runway"),{100000,Helsinki::Runway+2700,190},{100900,Helsinki::Runway+3500,0},75);
    Spot(TEXT("edge_taxi"),{36000+900,Helsinki::Runway-7000,190},{36000+1700,Helsinki::Runway-6100,0},75);
    Spot(TEXT("edge_apron"),{-9000,Helsinki::Stand-4600,190},{-8000,Helsinki::Stand-5500,0},75);
    Spot(TEXT("prop_apron"),{-9000,Helsinki::Stand-2600,260},{-5000,Helsinki::Stand-4200,150},75);
    {
        const double Pits = Game->Track.PitSide(), Half_ = 550;
        const FTransform Line = Game->Track.Pose(-20,0,0), Post = Game->Track.Pose(260,0,0);
        const auto Pit = Game->Track.Locate(Game->Track.PitAt());
        Spot(TEXT("prop_stands"),Line.TransformPosition({-3500,Pits*200,220}),Line.TransformPosition({2500,-Pits*1500,350}),70);
        Spot(TEXT("prop_marshal"),Post.TransformPosition({-1600,0,170}),Post.TransformPosition({0,1500,150}),60);
        Spot(TEXT("prop_pit"),Game->Track.Pose(Pit.S-42,Pit.Lateral-Pits*500,200).GetLocation(),Game->Track.PitAt()+FVector(0,0,-220),75);
        Spot(TEXT("prop_boards"),Game->Track.Pose(126*2+10,0,170).GetLocation(),Game->Track.Pose(126*2+48,Half_*2,60).GetLocation(),64);
    }
    // The sky on the way up through the clouds, and their shade on the land.
    for (int32 Km10 : {3,8,11,14,19,27,45})
        Spot(*FString::Printf(TEXT("sky_%d"),Km10),{-60000,150000,Km10*10000.},{40000,250000,Km10*10000.-(Km10>20 ? 35000. : 6000.)},75);
    const FVector Church(56000,-58400,0);
    Add(TEXT("church"),2,[=,this](double T) { Look(Church+FVector(-9500,-3600+1500*T,900),Church+FVector(0,0,2000),52); }).Begin = [this] { Mine(); };
    Add(TEXT("steps"),1,[=,this](double) { Look(Church+FVector(-6500,2600,170),Church+FVector(0,0,1900),66); }).Begin = [this] { Mine(); };
    // One of each body in the traffic, from the front and from behind.
    for (int32 I=0; I<4; ++I)
        Add(*FString::Printf(TEXT("traffic%d"),I),1,[=,this](double T)
        {
            TArray<UBoxComponent*> Boxes;
            Game->Traffic->GetComponents(Boxes);
            Boxes.RemoveAll([](const UBoxComponent* Box) { return Box->GetUnscaledBoxExtent().Y!=90; });
            if (!Boxes.IsValidIndex(I)) return;
            const FTransform Body = Boxes[I]->GetComponentTransform();
            Look(Body.TransformPosition(FVector(T<.45 ? 620 : -640,-430,110)),Body.TransformPosition(FVector(0,0,-5)),44);
        }).Begin = [this] { Mine(); };
    // Sideways along the runway.
    Add(TEXT("slide"),3,[this](double T)
    {
        Look(Side(*Car,{900,-300,120}),Side(*Car,{-60,0,20}),52);
    }).Begin = [this]
    {
        Car->PlaceAt(FTransform(FRotator::ZeroRotator,FVector(250000,Helsinki::Runway-1500,62)));
        CastChecked<UBoxComponent>(Car->GetRootComponent())->SetPhysicsLinearVelocity(FVector(500,2200,0));
        Mine();
    };
    Shots.Last().Settle = .3;
    // Off the runway, over the soil and onto the grass.
    Add(TEXT("slide_edge"),2,[this](double)
    {
        Look({250300,Helsinki::Runway+1500,420},{251400,Helsinki::Runway+3500,0},70);
    }).Begin = [this]
    {
        Car->PlaceAt(FTransform(FRotator(0,40,0),FVector(250000,Helsinki::Runway+2000,62)));
        CastChecked<UBoxComponent>(Car->GetRootComponent())->SetPhysicsLinearVelocity(FVector(900,1300,0));
        Mine();
    };
    Shots.Last().Settle = 1;
    Add(TEXT("slide_grass"),2,[this](double)
    {
        Look({250500,Helsinki::Runway+7150,190},{251100,Helsinki::Runway+8100,0},70);
    }).Begin = [this]
    {
        Car->PlaceAt(FTransform(FRotator(0,40,0),FVector(250000,Helsinki::Runway+7000,62)));
        CastChecked<UBoxComponent>(Car->GetRootComponent())->SetPhysicsLinearVelocity(FVector(900,1300,0));
        Mine();
    };
    Shots.Last().Settle = 1;
}

void AFilm::InspectJet()
{
    // The parts that move or were rebuilt, held still. The aircraft hangs in the air to be seen from below.
    auto Hang = [this](double Gear)
    {
        Jet->SetActorLocation({0,Helsinki::Runway,1500});
        Jet->Rig.Pose(Gear);
    };
    auto Below = [=,this](const TCHAR* Name,FVector From,FVector To,double Fov,double Gear)
    {
        Add(Name,.1,[=,this](double) { Hang(Gear); Look(Side(*Jet,From),Side(*Jet,To),Fov); }).Begin = [this] { while (Jet->Inside()) Jet->ChangeView(); Mine(); };
    };
    Below(TEXT("gear_down"),{2100,-900,-420},{700,0,-150},62,1);
    Below(TEXT("gear_half"),{2100,-900,-420},{700,0,-150},62,.55);
    Below(TEXT("gear_near"),{2100,-900,-420},{700,0,-150},62,.22);
    Below(TEXT("gear_up"),{2100,-900,-420},{700,0,-150},62,0);
    Below(TEXT("nose_down"),{1950,-420,-260},{1420,0,-150},50,1);
    Below(TEXT("nose_half"),{1950,-420,-260},{1420,0,-150},50,.6);
    Below(TEXT("main_down"),{350,-900,-330},{-240,-200,-150},50,1);
    Below(TEXT("main_half"),{350,-900,-330},{-240,-200,-150},50,.55);
    Below(TEXT("main_up"),{350,-500,-560},{-240,-60,-80},50,0);
    // The whole aircraft, from the angles of the photographs in References.
    Below(TEXT("jet_right"),{0,5600,60},{0,0,220},44,1);
    Below(TEXT("jet_left"),{2400,-4300,-60},{0,0,240},52,1);
    Below(TEXT("jet_head"),{5200,0,60},{0,0,160},44,1);
    Below(TEXT("jet_rear"),{-4300,-3300,300},{-300,0,220},52,1);
    Below(TEXT("jet_top"),{2600,-3600,3400},{-150,0,0},50,0);
    Below(TEXT("jet_under"),{700,-500,-1450},{-150,-100,0},95,0);
    Below(TEXT("jet_nose"),{2500,-1000,160},{1500,0,60},44,1);
    Below(TEXT("jet_intake"),{760,-900,-120},{230,-575,-112},40,1);
    // The wings at rest, in level flight and in a hard pull; then the flaps, spoilers and slats on a bent wing.
    auto Bent = [=,this](const TCHAR* Name,FVector From,FVector To,double Fov,double Left,double Right,double Flaps)
    {
        Add(Name,.1,[=,this](double)
        {
            Hang(0);
            Jet->Surfaces.Pose({Flaps,Flaps>0 ? .6 : 0.,0,Flaps>0 ? .8 : 0.},0);
            Jet->Surfaces.Hold(Left,Right);
            Jet->HangOnWings();
            Look(Side(*Jet,From),Side(*Jet,To),Fov);
        }).Begin = [this] { while (Jet->Inside()) Jet->ChangeView(); Mine(); };
    };
    Bent(TEXT("wing_rest"),{5200,0,60},{0,0,160},44,0,0,0);
    Bent(TEXT("wing_level"),{5200,0,60},{0,0,160},44,105,105,0);
    Bent(TEXT("wing_pull"),{5200,0,60},{0,0,160},44,230,200,0);
    Bent(TEXT("wing_flaps"),{-2300,-2300,520},{-250,-900,40},44,200,200,.75);
    Bent(TEXT("wing_slats"),{900,-2300,420},{-150,-1100,40},44,200,200,.75);
    Bent(TEXT("wing_engine"),{1300,-1500,40},{150,-620,-40},44,200,200,0);
    Below(TEXT("jet_winglet"),{-250,-2500,420},{-520,-1720,160},38,1);
    Below(TEXT("jet_tail"),{-900,-1900,420},{-1700,0,440},58,1);
    Below(TEXT("jet_door"),{1500,-900,120},{1200,-180,100},44,1);
    // The flight deck, from where the photographs in References were taken.
    auto Panel = [=,this](const TCHAR* Name,FVector From,FVector To,double Fov)
    {
        Add(Name,.6,[=,this](double) { Look(Side(*Jet,From),Side(*Jet,To),Fov); }).Begin = [this] { while (!Jet->Inside()) Jet->ChangeView(); Mine(); };
    };
    Panel(TEXT("panel_full"),{1290,0,152},{1520,0,62},78);
    Panel(TEXT("panel_wide"),{1300,0,172},{1500,0,70},104);
    Panel(TEXT("panel_main"),{1400,0,122},{1540,0,86},84);
    Panel(TEXT("panel_pedestal"),{1330,0,150},{1430,0,40},76);
    Panel(TEXT("panel_overhead"),{1330,0,100},{1400,0,200},84);
    Panel(TEXT("panel_left"),{1370,40,130},{1430,-150,80},84);
    Panel(TEXT("panel_right"),{1370,-40,130},{1430,150,80},84);
    Panel(TEXT("panel_aft"),{1480,0,130},{1250,0,80},88);
    Panel(TEXT("panel_p18"),{1385,-52,130},{1314,-87,134},78);
    Panel(TEXT("panel_p6"),{1385,-52,130},{1314,87,134},52);
    Panel(TEXT("panel_side"),{1385,-46,132},{1418,-84,82},70);
    Panel(TEXT("panel_mask"),{1385,46,130},{1412,82,76},50);
    Shots.Last().Begin = [this] { while (!Jet->Inside()) Jet->ChangeView(); Jet->Settings.Add(TEXT("OXY MASK R"),1); Jet->Settings.Add(TEXT("MAP LT R"),2); Jet->Settings.Add(TEXT("CB TANK 1 AFT"),0); Mine(); };
    // On the battery, and then with the auxiliary power unit on both buses and engine 2 turning on its starter.
    Panel(TEXT("panel_battery"),{1330,0,100},{1400,0,200},84);
    Shots.Last().Begin = [this] { while (!Jet->Inside()) Jet->ChangeView(); if (!Jet->Requested[0]) { Jet->Battery = true; Jet->Electrify(); } Mine(); };
    auto Alive = [this]
    {
        while (!Jet->Inside()) Jet->ChangeView();
        Jet->Battery = Jet->ApuStarted = true;
        Jet->ApuSpool = 1;
        Jet->ApuExhaust = 390;
        Jet->SetSetting(TEXT("APU START"),1);
        Jet->SetSetting(TEXT("APU BLEED"),1);
        Jet->OperateOverhead(TEXT("APU GEN 1"),1);
        Jet->OperateOverhead(TEXT("APU GEN 2"),1);
        Jet->FirePulled[0] = true;
        Mine();
    };
    Panel(TEXT("panel_elec"),{1375,-21,142},{1412,-21,181},56);
    Shots.Last().Begin = Alive;
    Panel(TEXT("panel_irs"),{1345,0,148},{1376,0,190},58);
    Panel(TEXT("panel_fire"),{1338,0,112},{1375,0,66},52);
    // The map with the ground below on the left and other aircraft on both.
    Panel(TEXT("panel_map"),{1462,-33,112},{1500,-34.5,102},56);
    Shots.Last().Begin = [this]
    {
        while (!Jet->Inside()) Jet->ChangeView();
        Jet->SetSetting(TEXT("XPDR MODE"),2);
        Jet->Terrain[0] = true;
        Jet->MapRange[0] = 20;
        Mine();
        Jet->State.height += 520;
        Jet->State.aboveGround += 520;
        Jet->State.onGround = 0;
    };
    Panel(TEXT("panel_yoke"),{1370,-52,130},{1470,-52,70},70);
    Panel(TEXT("panel_eye"),{1385,-52,128},{1540,-40,100},84);
    // Configured for landing: flaps, slats, spoilers and a turn to the left.
    auto Dirty = [=,this](const TCHAR* Name,FVector From,FVector To,double Fov)
    {
        Add(Name,.1,[=,this](double)
        {
            Hang(1);
            Jet->Surfaces.Pose({.85,1,.6,-.7,-.8,true},0);
            Look(Side(*Jet,From),Side(*Jet,To),Fov);
        }).Begin = [this] { while (Jet->Inside()) Jet->ChangeView(); Mine(); };
    };
    Dirty(TEXT("flaps_rear"),{-1500,-1500,330},{-250,-700,-40},52);
    Dirty(TEXT("flaps_side"),{-900,-2300,-160},{-150,-600,-60},52);
    Dirty(TEXT("flaps_front"),{1100,1500,-150},{-100,800,-20},55);
    Dirty(TEXT("tail_moved"),{-3300,-1200,500},{-1800,0,400},52);
    Below(TEXT("beacon"),{900,-900,520},{0,0,200},60,1);
    Shots.Last().Length = 2;
    auto Deck = [this](const TCHAR* Name,FVector From,FVector To,double Fov)
    {
        Add(Name,.1,[=,this](double)
        {
            const FTransform& Body = Jet->GetActorTransform();
            Look(Body.TransformPosition(From),Body.TransformPosition(To),Fov);
        }).Begin = [this] { while (!Jet->Inside()) Jet->ChangeView(); Mine(); };
    };
    Add(TEXT("deck_night"),.1,[=,this](double)
    {
        const FTransform& Body = Jet->GetActorTransform();
        Look(Body.TransformPosition({1335,-20,165}),Body.TransformPosition({1470,-30,135}),88);
    }).Begin = [this] { while (!Jet->Inside()) Jet->ChangeView(); Mine(); Game->Clock.Set(24.4f); };
    Add(TEXT("deck_day"),.1,[](double) {}).Begin = [this] { Game->Clock.Set(FSunClock::PhotoHour); };
    Deck(TEXT("deck_left"),{1370,-49,157},{1460,-100,140},82);
    Deck(TEXT("deck_seat"),{1390,-49,162},{1490,-60,151},76);
    Deck(TEXT("deck_right"),{1370,49,157},{1460,100,140},82);
    Deck(TEXT("deck_wide"),{1335,-20,165},{1470,-30,135},88);
    for (auto& Shot : Shots) Shot.Settle = .5;
}

void AFilm::InspectCar()
{
    // All round the car and through its cabin, standing on open concrete with the sun over the shoulder.
    auto Stand = [this](double Heading,bool Within)
    {
        Driving = false;
        Car->PlaceAt(FTransform(FRotator(0,Heading,0),FVector(120000,Helsinki::Runway-900,62)));
        Car->Held = true;
        while (Car->Inside()!=Within) Car->NextView();
        Mine();
        if (Within) Adapt(.9f);
    };
    auto View = [=,this](const TCHAR* Name,FVector From,FVector To,double Fov,double Heading,bool Within=false)
    {
        Add(Name,.1,[=,this](double)
        {
            const FTransform& Body = Car->GetActorTransform();
            Look(Body.TransformPosition(From),Body.TransformPosition(To),Fov);
        }).Begin = [=] { Stand(Heading,Within); };
    };
    View(TEXT("front"),{760,0,45},{0,0,5},34,205);
    View(TEXT("front34"),{560,-420,70},{20,0,0},38,235);
    View(TEXT("side"),{0,-820,40},{0,0,5},36,115);
    View(TEXT("rear34"),{-560,-420,80},{-20,0,5},38,85);
    View(TEXT("rear"),{-760,0,55},{0,0,8},34,25);
    View(TEXT("top"),{-120,-60,760},{0,0,0},42,205);
    View(TEXT("lamp"),{330,-175,35},{190,-60,0},36,225);
    View(TEXT("bumper"),{345,-175,0},{185,-62,-14},40,225);
    View(TEXT("skirt"),{175,-330,10},{0,-86,-22},48,115);
    View(TEXT("paint"),{125,-105,52},{105,-62,31},28,235);
    View(TEXT("wheel"),{175,-250,-5},{130,-75,-30},32,115);
    View(TEXT("tail"),{-360,-150,55},{-200,-40,20},40,55);
    View(TEXT("glass"),{150,-330,120},{-10,0,45},40,150);
    View(TEXT("cab_dash"),{-60,0,68},{70,5,38},80,100,true);
    // Close to the materials of the cabin.
    View(TEXT("cab_sill"),{-5,30,72},{40,78,38},62,100,true);
    View(TEXT("cab_sill2"),{-5,30,72},{40,78,38},62,10,true);
    View(TEXT("cab_lever"),{5,18,58},{42,0,18},48,100,true);
    View(TEXT("cab_cloth"),{30,20,60},{-32,38,30},50,190,true);
    View(TEXT("cab_floor"),{-5,36,45},{65,34,-12},62,190,true);
    View(TEXT("disc"),{190,-190,0},{131,-78,-26},16,235);
    View(TEXT("cab_driver"),{-45,34,68},{70,30,40},76,100,true);
    View(TEXT("cab_passenger"),{-20,-20,66},{60,-45,48},62,100,true);
    View(TEXT("cab_gauges"),{-16,34,62},{45,33,45},46,100,true);
    View(TEXT("cab_stack"),{-14,8,58},{46,2,34},46,100,true);
    Add(TEXT("cab_night"),.1,[=,this](double)
    {
        const FTransform& Body = Car->GetActorTransform();
        Look(Body.TransformPosition({-45,34,68}),Body.TransformPosition({70,30,40}),76);
    }).Begin = [=,this] { Stand(100,true); Game->Clock.Set(24.4f); };
    Add(TEXT("cab_day"),.1,[](double) {}).Begin = [this] { Game->Clock.Set(FSunClock::PhotoHour); };
    View(TEXT("cab_console"),{-45,12,75},{10,0,20},50,100,true);
    View(TEXT("cab_door"),{-25,20,62},{-5,85,30},76,100,true);
    View(TEXT("cab_doorleft"),{-25,-20,62},{-5,-85,30},76,100,true);
    View(TEXT("cab_seats"),{22,0,74},{-60,0,30},82,280,true);
    View(TEXT("cab_rear"),{-20,0,75},{-140,0,40},76,280,true);
    View(TEXT("cab_roof"),{-60,0,45},{30,0,95},84,100,true);
    // After a hundred kilometres, some of it through a field.
    for (const TCHAR* Name : {TEXT("dirt_front"),TEXT("dirt_side"),TEXT("dirt_rear"),TEXT("dirt_wheel"),TEXT("dirt_hood"),TEXT("dust_side")})
    {
        const FString N(Name);
        const bool Field = !N.StartsWith(TEXT("dust"));
        if (N.EndsWith(TEXT("front"))) View(Name,{560,-420,70},{20,0,0},38,235);
        else if (N.EndsWith(TEXT("rear"))) View(Name,{-560,-420,80},{-20,0,5},38,55);
        else if (N.EndsWith(TEXT("wheel"))) View(Name,{215,-250,5},{120,-75,-28},36,245);
        else if (N.EndsWith(TEXT("hood"))) View(Name,{240,-190,120},{70,0,40},48,205);
        else View(Name,{0,-820,40},{0,0,5},36,245);
        Shots.Last().Frame = [this,Field,Old=MoveTemp(Shots.Last().Frame)](double T)
        {
            const float Worn[] = {Field ? .75f : .6f,Field ? .7f : 0.f,.7f,.8f};
            for (int32 I=0; I<4; ++I) Car->Grime[I] = Worn[I];
            Old(T);
        };
    }
    View(TEXT("cab_feet"),{0,34,40},{70,34,0},70,100,true);
    for (auto& Shot : Shots) Shot.Settle = .5;
}

// Start with ?Fly?Depart?From=EFTP, or with ?From=EFHK?To=EFTP for the ones in the air.
void AFilm::Pirkkala()
{
    const FRunwayEnd& West = RunwayEnds[2];
    const FTransform Strip(FRotator(0,West.Track,0),FVector(West.North*100,Helsinki::Runway+West.East*100,West.Ground*100));
    auto Still = [=,this](const TCHAR* Name,FVector From,FVector To,double Fov)
    {
        auto& Shot = Add(Name,.1,[=,this](double) { Look(Strip.TransformPosition(From),Strip.TransformPosition(To),Fov); });
        Shot.Begin = [this] { if (Jet->Inside()) for (int32 I=0; I<2; ++I) Key(EKeys::C); Mine(); };
        Shot.Settle = 2.5;
    };
    Still(TEXT("threshold"),{276500,-5200,500},{267000,0,-500},62);
    Still(TEXT("final"),{390000,0,5600},{240000,0,-900},40);
    Still(TEXT("field"),{190000,60000,22000},{190000,-20000,0},70);
    Still(TEXT("terminal"),{215000,-28500,900},{210000,-38000,200},75);
    Still(TEXT("apron"),{233000,-30000,180},{212000,-37000,900},60);
    Still(TEXT("taxiway"),{152500,-17800,180},{152000,0,-300},75);
    Still(TEXT("ground"),{120000,-3600,120},{118000,-1200,-60},70);
    Still(TEXT("wide"),{-60000,300000,160000},{160000,-20000,0},70);
    // In the air: the crew flies until the moment wanted.
    auto Air = [=,this](const TCHAR* Name,double ToGo,bool Within,FVector From,FVector To,double Fov)
    {
        auto& Shot = Add(Name,.1,[=,this](double)
        {
            if (Within) { const FTransform& Body = Jet->GetActorTransform(); Look(Body.TransformPosition(From),Body.TransformPosition(To),Fov); }
            else Look(Side(*Jet,From),Side(*Jet,To),Fov);
        });
        Shot.Begin = [=,this]
        {
            if (!Jet->Crewed) Jet->ToggleCircuit();
            for (int32 I=0; I<40000 && (Jet->State.onGround || Jet->Computer.Remaining(Jet->State)>ToGo); ++I) { Jet->Accelerated = Jet->Hurries(); Jet->Tick(.25f); }
            Jet->Accelerated = false;
            for (int32 I=0; I<4 && Jet->Inside()!=Within; ++I) Jet->NextView();
            Mine();
        };
        Shot.Settle = 4;
    };
    Air(TEXT("cruise"),50,false,{-3800,-2600,900},{600,300,0},55);
    Air(TEXT("descent"),12,true,{1330,0,158},{1490,0,118},78);
    Air(TEXT("approach"),4,true,{1390,-49,162},{1490,-47,147},66);
    Air(TEXT("short"),1.1,false,{-5200,-700,1100},{3000,0,-300},50);
    Air(TEXT("flare"),.35,true,{1390,-49,162},{1490,-47,149},66);
}

void AFilm::InspectWorld()
{
    // The same few places at any hour (?Hour=22) and in any weather (-FilmRain).
    const bool Wet = FParse::Param(FCommandLine::Get(),TEXT("FilmRain")), Misty = FParse::Param(FCommandLine::Get(),TEXT("FilmMist"));
    Road = Route({{Column(0)+1500,Row(12)},{Column(4)+200,Row(12)}},175,900);
    auto Place = [=,this](const TCHAR* Name,FTransform Spot,FVector From,FVector To,double Fov,bool Within=false)
    {
        auto& Shot = Add(Name,.1,[=,this](double)
        {
            const FTransform& Body = Car->GetActorTransform();
            Look(Body.TransformPosition(From),Body.TransformPosition(To),Fov);
        });
        Shot.Settle = Wet ? 4.6 : 1.5;
        Shot.Begin = [=,this]
        {
            Driving = false;
            Game->Weather.Mode = Wet ? FSimWeather::Shower : FSimWeather::Clear;
            Game->Weather.Soak(Wet); if (Misty) { Game->Weather.Mist = 1; Game->Weather.Mode = FSimWeather::Fog; }
            Car->PlaceAt(Spot);
            Car->Pilot = {};
            Car->Repair();
            Car->Held = true;
            while (Car->Inside()!=Within) Car->NextView();
            Mine();
            if (Within) Adapt(.9f);
        };
    };
    auto On = [this](int32 I) { const FVector D = Road[I+2]-Road[I]; return FTransform(FRotator(0,D.Rotation().Yaw,0),Road[I]+FVector(0,0,62)); };
    const FTransform Street = On(150);
    const FTransform Apron(FRotator(0,150,0),FVector(9500,Helsinki::Stand+1800,62));
    const FTransform Runway(FRotator(0,0,0),FVector(-15500,Helsinki::Runway,62));
    const double Y = 200000;
    const FTransform Motorway(FRotator(0,(FVector(Helsinki::RoadX(Y+100),Y+100,0)-FVector(Helsinki::RoadX(Y-100),Y-100,0)).Rotation().Yaw,0),FVector(Helsinki::RoadX(Y)-265,Y,62));
    // Tracks behind the car on a snowed-over street and in a field.
    for (const bool Field : {false,true})
    {
        const FTransform Start = Field ? FTransform(FRotator::ZeroRotator,FVector(250000,Helsinki::Runway+8000,62)) : Street;
        auto& Shot = Add(Field ? TEXT("snowfield") : TEXT("snowstreet"),4,[this](double T)
        {
            Car->Pilot.On = true; Car->Pilot.Throttle = T<2.2 ? .2f : 0; Car->Pilot.Brake = T<2.2 ? 0 : .7f; Car->Pilot.Steer = T>.5 && T<1.3 ? .45f : T<2 ? -.35f : 0;
            Look(Side(*Car,{-1500,-190,190}),Side(*Car,{-650,-20,-60}),62);
        });
        Shot.Begin = [=,this]
        {
            Driving = false;
            Game->SeasonAsked = FSimWeather::Winter;
            Game->Weather.SetSeason(FSimWeather::Winter);
            Game->Weather.Mode = FSimWeather::Clear;
            Game->Weather.Snow = Game->Weather.Road = 1;
            Car->PlaceAt(Start);
            Car->Held = false;
            CastChecked<UBoxComponent>(Car->GetRootComponent())->SetPhysicsLinearVelocity(Start.GetUnitAxis(EAxis::X)*800);
            Car->Drive->SetTargetGear(2,true);
            while (Car->Inside()) Car->NextView();
            Mine();
        };
    }
    Place(TEXT("street"),Street,{-900,-260,150},{700,-60,60},60);
    Place(TEXT("streetfront"),Street,{620,-250,40},{0,0,20},46);
    Place(TEXT("apron"),Apron,{-1100,-500,260},{500,0,120},62);
    Place(TEXT("runway"),Runway,{-900,0,320},{4000,0,-60},60);
    Place(TEXT("motorway"),Motorway,{-800,0,240},{1500,0,20},60);
    Place(TEXT("rear"),Motorway,{-520,-240,60},{0,0,10},46);
    Place(TEXT("cabin"),Motorway,{-45,34,68},{70,32,52},82,true);
    Place(TEXT("lake"),FTransform(FRotator(0,180,0),FVector(FLakeRoad::JunctionX+12500,FLakeRoad::Y-240,62)),{-900,-200,260},{2000,0,0},60);
    Place(TEXT("sky"),Runway,{0,0,150},{-600,-900,650},80);
    // On the move: spray behind the car, and drops and wipers from the seat.
    auto Run = [=,this](const TCHAR* Name,FVector From,FVector To,double Fov,bool Within,bool Grass)
    {
        auto& Shot = Add(Name,.1,[=,this](double)
        {
            const FTransform& Body = Car->GetActorTransform();
            Look(Body.TransformPosition(From),Body.TransformPosition(To),Fov);
        });
        Shot.Settle = 6.4;
        Shot.Begin = [=,this]
        {
            Driving = false;
            Game->Weather.Mode = Wet ? FSimWeather::Shower : FSimWeather::Clear;
            Game->Weather.Soak(Wet); if (Misty) { Game->Weather.Mist = 1; Game->Weather.Mode = FSimWeather::Fog; }
            // The runway is long and straight; the grass lies beside it.
            Car->PlaceAt(FTransform(FRotator(0,0,0),FVector(20000,Helsinki::Runway+(Grass ? 6500 : 0),62)));
            Car->Repair();
            Car->Held = false;
            Car->Pilot = {true,1,0,0};
            while (Car->Inside()!=Within) Car->NextView();
            Mine();
            if (Within) Adapt(.9f);
        };
    };
    Run(TEXT("spray"),{-1300,-420,170},{200,0,40},50,false,false);
    Run(TEXT("wipe"),{-45,34,68},{70,32,56},82,true,false);
    Run(TEXT("dust"),{-1300,-420,170},{200,0,40},50,false,true);
    // From the captain's seat, with the left wiper going.
    Place(TEXT("deck"),Apron,FVector::ZeroVector,FVector(1000,0,0),70);
    Shots.Last().Frame = [this](double)
    {
        if (!Jet) for (TActorIterator<AAirliner> It(GetWorld()); It; ++It) Jet = *It;
        if (!Jet) return;
        Jet->SetSetting(TEXT("WIPER L"),2);
        Jet->SetActorLocation({9500,Helsinki::Stand+6500,Jet->GetActorLocation().Z});
        const FTransform& Body = Jet->GetActorTransform();
        Look(Body.TransformPosition({1385,-53,150}),Body.TransformPosition({1600,-40,140}),78);
    };
    // Smoke, fire and hot air.
    auto Hurt = [this](float Engine) { Car->Damage->Engine = Engine; Car->Damage->Radiator = Engine>.7f ? 0 : .8f; Car->Systems.Coolant = 105; Car->Systems.Running = true; Car->Damage->Blows = 1; };
    Run(TEXT("burnout"),{-700,-560,190},{0,0,40},56,false,false);
    Shots.Last().Settle = 3.6;
    Shots.Last().Frame = [=,this](double) { Car->Pilot = {true,1,0,1}; const FVector At = Car->GetActorLocation(); Look(At+FVector(-900,-700,220),At+FVector(0,0,60),56); };
    // The same from the driver's seat, and standing in the smoke.
    Run(TEXT("burnout_seat"),{-700,-560,190},{0,0,40},56,false,false);
    Shots.Last().Settle = 3.6;
    Shots.Last().Frame = [=,this](double) { Car->Pilot = {true,1,0,1}; const FTransform& B = Car->GetActorTransform(); Look(B.TransformPosition({-20,36,62}),B.TransformPosition({-300,-60,40}),80); };
    Run(TEXT("burnout_side"),{-700,-560,190},{0,0,40},56,false,false);
    Shots.Last().Settle = 3.6;
    Shots.Last().Frame = [=,this](double) { Car->Pilot = {true,1,0,1}; const FTransform& B = Car->GetActorTransform(); Look(B.TransformPosition({-120,-620,110}),B.TransformPosition({-40,0,10}),56); };
    // Standing in its own smoke, which must go round the body and stay out of the cabin.
    auto Shroud = [=,this](const TCHAR* Name,FVector From,FVector To,double Fov)
    {
        Place(Name,Runway,From,To,Fov);
        Shots.Last().Settle = 4;
        Shots.Last().Frame = [=,this](double)
        {
            const FTransform& B = Car->GetActorTransform();
            if (auto* Trace = Car->FindComponentByClass<UTyreTrace>(); Trace && FMath::FRand()<.6f)
                for (double Side : {-74.,74.}) Trace->Smoke(B.TransformPosition(FVector(-133,Side,-38)),B.TransformVector(FVector(90,-Side*.6,50))+FMath::VRand()*50,300,2.8f,.7f);
            Look(B.TransformPosition(From),B.TransformPosition(To),Fov);
        };
    };
    Shroud(TEXT("smoke_side"),{-120,-620,110},{-40,0,20},56);
    Shroud(TEXT("smoke_high"),{-560,-420,330},{-40,0,20},52);
    Shroud(TEXT("smoke_seat"),{-20,36,62},{300,-60,40},85);
    Shroud(TEXT("smoke_back"),{-20,36,62},{-300,-60,40},80);
    Place(TEXT("steam"),Runway,{620,-330,120},{60,0,60},50);
    Shots.Last().Settle = 5;
    Shots.Last().Frame = [=,this](double) { Hurt(.1f); const FTransform& B = Car->GetActorTransform(); Look(B.TransformPosition({620,-330,120}),B.TransformPosition({60,0,60}),50); };
    Place(TEXT("carfire"),Runway,{620,-330,120},{60,0,60},50);
    Shots.Last().Settle = 5;
    Shots.Last().Frame = [=,this](double) { Hurt(1); const FTransform& B = Car->GetActorTransform(); Look(B.TransformPosition({620,-330,120}),B.TransformPosition({60,0,70}),56); };
    Place(TEXT("exhaust"),Runway,{-620,-150,40},{-100,-40,10},22);
    Shots.Last().Settle = 3;
    Place(TEXT("mirage"),Runway,{-900,-300,110},{30000,-300,110},14);
    Add(TEXT("jet_furrow"),1,[this](double) { Look({145500,Helsinki::Runway+7600,520},{148200,Helsinki::Runway+9000,0},62); }).Begin = [this] { Mine(); };
    Shots.Last().Settle = 1;
    Shots.Last().Frame = [this](double T)
    {
        // Three furrows drawn by a bogie that lands on the grass.
        const double Way = 145000+FMath::Min(5200.,(T+1)*2600);
        if (auto* Trace = Car->FindComponentByClass<UTyreTrace>())
            Trace->Roll(FurrowTest,FTransform(FVector(Way,Helsinki::Runway+9000,265)),26,true,0,GetWorld()->GetDeltaSeconds());
        Look({145500,Helsinki::Runway+7600,520},{148200,Helsinki::Runway+9000,0},62);
    };
    auto Engines = [=,this](const TCHAR* Name,FVector From,FVector To,double Fov,bool Fire)
    {
        Place(Name,Apron,FVector::ZeroVector,FVector(1000,0,0),70);
        Shots.Last().Settle = 5;
        Shots.Last().Frame = [=,this](double)
        {
            if (!Jet) for (TActorIterator<AAirliner> It(GetWorld()); It; ++It) Jet = *It;
            if (!Jet) return;
            Jet->SetActorLocation({9500,Helsinki::Stand+6500,Jet->GetActorLocation().Z});
            const FTransform& Body = Jet->GetActorTransform();
            if (Fire) Jet->Trace->Burn(Body.TransformPosition(FVector(120,-575,-30)),FVector::ZeroVector,1.5f,1,Jet->FlameDue[0],GetWorld()->GetDeltaSeconds());
            else for (double Side : {-575.,575.}) Game->Warm(Body.TransformPosition(FVector(20,Side,-112)),-Body.GetUnitAxis(EAxis::X),3500,.8f);
            Look(Body.TransformPosition(From),Body.TransformPosition(To),Fov);
        };
    };
    Engines(TEXT("jetheat"),{1500,-2300,60},{-900,0,0},50,false);
    Engines(TEXT("jetfire"),{1300,-2100,20},{0,-300,40},52,true);
    // The aircraft in front of its hangar.
    Place(TEXT("jet"),Apron,{900,3800,260},{500,-1500,250},66);
}

// The whole picture first, then its parts in rows from the top. Time stands still, so that the parts fit together.
void AFilm::People()
{
    TArray<UPersonRig*> All;
    for (TActorIterator<AHelsinkiTraffic> It(GetWorld()); It; ++It) It->GetComponents(All);
    if (All.Num()<7) return;
    // Beside one of them as they go: from the front quarter, from the side, and at the feet.
    auto Beside = [this,All](const TCHAR* Name,int32 Who,FVector From,FVector To,double Fov,float Rain,double Length=2)
    {
        auto& Shot = Add(Name,Length,[=,this](double)
        {
            const FTransform& Body = All[Who]->GetComponentTransform();
            // It follows the body but not its turns.
            const FVector At = Body.GetLocation();
            Look(At+From,At+To,Fov);
        });
        Shot.Settle = 2;
        Shot.Begin = [=,this]
        {
            Game->Weather.Mode = Rain>0 ? FSimWeather::Shower : FSimWeather::Clear;
            Game->Weather.Rain = Game->Weather.Wetness = Rain;
            // They only walk where the player can see them.
            Driving = false;
            Car->PlaceAt(FTransform(FRotator(0,90,0),All[Who]->GetComponentLocation()+FVector(-900,-900,80)));
            Mine();
        };
    };
    Beside(TEXT("front"),6,{420,-240,150},{0,0,92},38,0);
    Beside(TEXT("side"),4,{0,-560,110},{0,0,92},36,0);
    Beside(TEXT("feet"),2,{20,-190,40},{10,0,30},40,0);
    Beside(TEXT("face"),2,{120,-45,165},{0,0,152},36,0,1);
    Beside(TEXT("umbrella"),4,{380,-260,150},{0,0,115},40,1);
    Beside(TEXT("parking"),1,{520,-300,130},{0,60,85},42,0);
    Beside(TEXT("shoes"),1,{60,-190,30},{10,0,22},40,0);
    Beside(TEXT("back"),6,{-420,-240,150},{0,0,92},38,0);
    Beside(TEXT("group"),4,{620,-420,150},{0,150,100},46,0);
}

void AFilm::Portrait()
{
    constexpr int32 Side = 5;
    constexpr double Part = .25, Step = (1-Part)/(Side-1);
    auto* Tile = Cast<UFilmTile>(PC->PlayerCameraManager->AddNewCameraModifier(UFilmTile::StaticClass()));
    if (!Tile) return;
    const FTransform Pose = Game->Track.Pose(438,-150,62);
    auto Aim = [this](double)
    {
        const FTransform& Body = Car->GetActorTransform();
        const FVector Eye = Body.TransformPosition({700,-500,22});
        Look(Eye,Body.TransformPosition({-20,-25,84}),44);
        // One of the airliners climbs out over the trees.
        auto* Traffic = Game->Traffic.Get();
        if (!Traffic || Traffic->Flights.IsEmpty()) return;
        Traffic->SetActorTickEnabled(false);
        auto& Flight = Traffic->Flights[0];
        const FRotator View = GetActorRotation();
        const FVector Way = (View+FRotator(7.6,5.5,0)).Vector();
        Flight.Root->SetWorldLocationAndRotation(Eye+Way*15500,FRotator(9,View.Yaw+122,-4));
        Flight.Glow->SetVisibility(false);
        Flight.Gear.Pose(0);
        Flight.Surfaces.Pose({.25,0,.1,0,0,false},0);
        Flight.Surfaces.Hold(.5,.5);
    };
    auto& Rest = Add(TEXT("rest"),.02,Aim);
    Rest.Begin = [=,this]
    {
        while (Car->Inside()) Car->NextView();
        Mine();
        Car->Repair();
        Car->PlaceAt(FTransform(FRotator(Pose.Rotator().Pitch,Pose.Rotator().Yaw+14,0),Pose.GetLocation()));
        Car->Held = true;
        Game->Weather.Mode = FSimWeather::Clear; Game->Weather.Rain = Game->Weather.Wetness = Game->Weather.Mist = 0;
        Game->Clock.Set(11.f);
    };
    Rest.Settle = 4;
    for (int32 I=0; I<=Side*Side; ++I)
    {
        auto& Shot = Add(I ? *FString::Printf(TEXT("part_%02d"),I-1) : TEXT("whole"),.02,Aim);
        Shot.Begin = [=,this]
        {
            Tile->Part = I ? Part : 1;
            Tile->Centre = I ? FVector2D(Part-1+2*Step*((I-1)%Side),1-Part-2*Step*((I-1)/Side)) : FVector2D::ZeroVector;
            PC->PlayerCameraManager->SetGameCameraCutThisFrame();
        };
        Shot.Settle = 1.6;
        Shot.Slow = .0001;
    }
}
