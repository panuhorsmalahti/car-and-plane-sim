// Painted markings and lighting for the runway (ICAO precision approach layout, simplified).
#include "RunwayLamps.h"
#include "Helsinki.h"
#include "SimGameMode.h"
#include "VehicleMesh.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

FRunwayLamps::FRunwayLamps(AActor* InRegion,USceneComponent* InRoot,FLamplight& InLight,const FTransform& InPlace)
    : Region(InRegion), Root(InRoot), Light(InLight), Place(InPlace)
{
    Glow = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/M_Lamp.M_Lamp"));
    Ball = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    if (!Ready()) return;
    Clear = Make({1.f,.93f,.78f});
    Amber = Make({1.f,.45f,.02f});
    Green = Make({.03f,1.f,.25f});
    Red = Make({1.f,.015f,.005f});
    Blue = Make({.02f,.12f,1.f});
    Colours = {{Clear,{1.f,.86f,.62f}},{Amber,{1.f,.42f,.02f}},{Green,{.03f,1.f,.25f}},{Red,{1.f,.03f,.01f}},{Blue,{.05f,.16f,1.f}}};
}

FRunwayLamps::FGroup FRunwayLamps::Make(FLinearColor Colour,float Elevation,bool Shines)
{
    auto* Group = NewObject<UInstancedStaticMeshComponent>(Region);
    Group->SetupAttachment(Root);
    Group->SetStaticMesh(Ball);
    Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Group->SetCastShadow(false);
    auto* Look = Group->CreateDynamicMaterialInstance(0,Glow);
    Look->SetVectorParameterValue(TEXT("Color"),Colour);
    Look->SetScalarParameterValue(TEXT("Elevation"),Elevation);
    Group->RegisterComponent();
    if (Shines) Colours.Add(Group,Colour);
    return Group;
}

void FRunwayLamps::Put(FGroup Group,FVector P,double Size)
{
    Group->AddInstance(FTransform(FQuat::Identity,P,FVector(Size/100.)));
    const FLinearColor* Colour = Colours.Find(Group);
    if (!Colour || !Light.Cards()) return;
    Light.Cards()->Put(Place.TransformPosition(P+FVector(0,0,6)),*Colour*(Size>40 ? 1.7f : 1.1f),Size>40 ? 24 : 12);
    Light.Patch(Place.TransformPosition(P-FVector(0,0,19)),Size>40 ? 330 : 170,*Colour*(Size>40 ? .10f : .05f),true);
}

void FRunwayLamps::Beam(FVector P,FLinearColor Colour,FVector Way,float Size)
{
    if (Light.Cards()) Light.Cards()->Put(Place.TransformPosition(P),Colour*1.7f,Size,Place.TransformVectorNoScale(Way),1);
}

void FRunwayLamps::Papi(double X,double Y,double Step,double Z)
{
    // Four of them: two white and two red on a three degree glide path.
    const float Settings[] = {3.5f,3.17f,2.83f,2.5f};
    for (int I=0; I<4; ++I)
    {
        auto* Unit = Make({1.f,.93f,.78f},Settings[I]);
        for (int L=0; L<3; ++L) Put(Unit,{X,Y+I*Step+L*55-55,Z},48);
    }
}

void PaintNumber(int32 Number,double Threshold,double Centre,double In,double Z,TFunctionRef<void(double,double,double,double)> Rect)
{
    // Seven segments: top, upper right, lower right, bottom, lower left, upper left, middle.
    static const int Figures[] = {0x3F,0x06,0x5B,0x4F,0x66,0x6D,0x7D,0x07,0x7F,0x6F};
    for (int D=0; D<2; ++D)
    {
        const double Middle = Centre+In*(D ? 450. : -450.), X = Threshold+In*5400;
        auto Bar = [&](double Up,double Right,double Tall,double Wide) { Rect(X+In*Up,Middle+In*Right,Tall,Wide); };
        const int S = Figures[D ? Number%10 : Number/10%10];
        if (S&1)  Bar(825,0,150,550);
        if (S&2)  Bar(412,200,975,150);
        if (S&4)  Bar(-412,200,975,150);
        if (S&8)  Bar(-825,0,150,550);
        if (S&16) Bar(-412,-200,975,150);
        if (S&32) Bar(412,-200,975,150);
        if (S&64) Bar(0,0,150,550);
    }
}

void ASimGameMode::RunwayDetail(AActor* Region,USceneComponent* Root,VehicleMesh::FPanelMesh& Ground)
{
    using Helsinki::Runway;
    using namespace VehicleMesh;
    constexpr double Middle = 150000, Half = 170000, Edge = 2950;
    auto Rect = [&](EPaint Paint,double X,double Y,double Length,double Width,double Z)
    {
        Ground.Lay(Paint,{X-Length/2,Y,Z},{X+Length/2,Y,Z},Width,LandingStrip,(X-Length/2-Middle)/100,0,{Runway-Y,6000,1700});
    };
    for (double End : {-1.,1.})
    {
        const double Threshold = Middle+End*Half, In = -End;
        PaintNumber(End<0 ? 36 : 18,Threshold,Runway,In,3,[&](double X,double Y,double Long,double Wide) { Rect(White,X,Y,Long,Wide,3); });
        // Touchdown zone bars, three then two then one, either side of the centre line.
        const double Zones[] = {15000,45000,60000};
        for (int Z=0; Z<3; ++Z)
            for (int Bar=0; Bar<3-Z; ++Bar)
                for (double S : {-1.,1.})
                    Rect(White,Threshold+In*Zones[Z],Runway+S*(1000+Bar*240),2250,150,3);
    }

    FRunwayLamps Lamps(Region,Root,Lamplight);
    if (!Lamps.Ready()) return;
    auto* Clear = Lamps.Clear;
    auto Put = [&](FRunwayLamps::FGroup Group,double X,double Y,double Size=42.) { Lamps.Put(Group,{X,Y,24},Size); };
    for (double S : {-1.,1.})
    {
        // Edge lights every 60 m, amber over the last 600 m.
        for (double X=Middle-Half; X<=Middle+Half; X+=6000)
            Put(X>Middle+Half-60000 ? Lamps.Amber : Clear,X,Runway+S*Edge);
        // Green approaching, red at the far end.
        for (int I=0; I<10; ++I)
        {
            Put(Lamps.Green,Middle-Half-150,Runway+S*(250+I*290));
            Put(Lamps.Red,Middle+Half+150,Runway+S*(250+I*290));
        }
    }
    for (double X=Middle-Half+1500; X<Middle+Half; X+=3000) Put(Clear,X,Runway,22);
    // Approach lighting: 900 m of centre line bars with a crossbar at 300 m.
    for (int Step=1; Step<=30; ++Step)
        for (int I=-2; I<=2; ++I) Put(Clear,Middle-Half-Step*3000,Runway+I*100);
    for (int I=-12; I<=12; ++I) Put(Clear,Middle-Half-30000,Runway+I*150);
    Lamps.Papi(Middle-Half+30000,Runway-Edge-1500,-900);
    // Blue edge lights along the parallel taxiway.
    for (double X=-20000; X<=146000; X+=3000)
        for (double S : {-1.,1.}) Put(Lamps.Blue,X,Runway-30000+S*3550,18);
}
