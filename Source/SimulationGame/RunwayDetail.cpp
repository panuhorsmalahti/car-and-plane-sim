// Painted markings, tyre rubber and lighting for the runway (ICAO precision approach layout, simplified).
#include "Helsinki.h"
#include "SimGameMode.h"
#include "VehicleMesh.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

void ASimGameMode::RunwayDetail(AActor* Region,USceneComponent* Root,VehicleMesh::FPanelMesh& Ground)
{
    using Helsinki::Runway;
    using namespace VehicleMesh;
    constexpr double Middle = 150000, Half = 170000, Edge = 2950;
    auto Rect = [&](EPaint Paint,double X,double Y,double Length,double Width,double Z)
    {
        const FVector A(X-Length/2,Y-Width/2,Z), B(X+Length/2,Y-Width/2,Z), C(X+Length/2,Y+Width/2,Z), D(X-Length/2,Y+Width/2,Z);
        Ground.Quad(Paint,A,B,C,D,FVector::UpVector);
    };
    FRandomStream Skid(4218);
    for (double End : {-1.,1.})
    {
        const double Threshold = Middle+End*Half, In = -End;
        // Designator numerals, read by a pilot landing over this threshold: 36 from the south, 18 from the north.
        // Seven segments: top, upper right, lower right, bottom, lower left, upper left, middle.
        const int Digits[2] = {End<0 ? 0x4F : 0x06, End<0 ? 0x7D : 0x7F};
        for (int D=0; D<2; ++D)
        {
            const double Centre = Runway+In*(D ? 450. : -450.), X = Threshold+In*5400;
            auto Bar = [&](double Up,double Right,double Tall,double Wide)
            {
                Rect(White,X+In*Up,Centre+In*Right,Tall,Wide,3);
            };
            const int S = Digits[D];
            if (S&1)  Bar(825,0,150,550);
            if (S&2)  Bar(412,200,975,150);
            if (S&4)  Bar(-412,200,975,150);
            if (S&8)  Bar(-825,0,150,550);
            if (S&16) Bar(-412,-200,975,150);
            if (S&32) Bar(412,-200,975,150);
            if (S&64) Bar(0,0,150,550);
        }
        // Touchdown zone bars, three then two then one, either side of the centre line.
        const double Zones[] = {15000,45000,60000};
        for (int Z=0; Z<3; ++Z)
            for (int Bar=0; Bar<3-Z; ++Bar)
                for (double S : {-1.,1.})
                    Rect(White,Threshold+In*Zones[Z],Runway+S*(1000+Bar*240),2250,150,3);
        // Rubber laid down by years of touchdowns.
        for (int I=0; I<520; ++I)
        {
            const double Along = 36000+Skid.FRandRange(-17000,17000)+Skid.FRandRange(-9000,19000);
            const double Side = (I%2 ? 1 : -1)*(300+Skid.FRandRange(-190,190));
            Rect(Rubber,Threshold+In*Along,Runway+Side,Skid.FRandRange(300,2100),Skid.FRandRange(14,55),2.4+I*.0004);
        }
    }

    UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/M_Lamp.M_Lamp"));
    auto* Ball = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    if (!Glow || !Ball) return;
    auto Lamps = [&](FLinearColor Colour,float Elevation=0)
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
        return Group;
    };
    // Each has a glow around it after dark, and lights the ground it stands on.
    TMap<UInstancedStaticMeshComponent*,FLinearColor> Colours;
    auto Put = [&](UInstancedStaticMeshComponent* Group,double X,double Y,double Size=42.)
    {
        Group->AddInstance(FTransform(FQuat::Identity,FVector(X,Y,24),FVector(Size/100.)));
        const FLinearColor* Colour = Colours.Find(Group);
        if (!Colour || !Lamplight.Cards()) return;
        Lamplight.Cards()->Put(FVector(X,Y,30),*Colour*(Size>40 ? 1.7f : 1.1f),Size>40 ? 24 : 12);
        Lamplight.Patch(FVector(X,Y,5),Size>40 ? 330 : 170,*Colour*(Size>40 ? .10f : .05f),true);
    };
    auto* Clear = Lamps({1.f,.93f,.78f});
    auto* Amber = Lamps({1.f,.45f,.02f});
    auto* Green = Lamps({.03f,1.f,.25f});
    auto* Red = Lamps({1.f,.015f,.005f});
    auto* Blue = Lamps({.02f,.12f,1.f});
    Colours = {{Clear,{1.f,.86f,.62f}},{Amber,{1.f,.42f,.02f}},{Green,{.03f,1.f,.25f}},{Red,{1.f,.03f,.01f}},{Blue,{.05f,.16f,1.f}}};
    for (double S : {-1.,1.})
    {
        // Edge lights every 60 m, amber over the last 600 m.
        for (double X=Middle-Half; X<=Middle+Half; X+=6000)
            Put(X>Middle+Half-60000 ? Amber : Clear,X,Runway+S*Edge);
        // Green approaching, red at the far end.
        for (int I=0; I<10; ++I)
        {
            Put(Green,Middle-Half-150,Runway+S*(250+I*290));
            Put(Red,Middle+Half+150,Runway+S*(250+I*290));
        }
    }
    for (double X=Middle-Half+1500; X<Middle+Half; X+=3000) Put(Clear,X,Runway,22);
    // Approach lighting: 900 m of centre line bars with a crossbar at 300 m.
    for (int Step=1; Step<=30; ++Step)
        for (int I=-2; I<=2; ++I) Put(Clear,Middle-Half-Step*3000,Runway+I*100);
    for (int I=-12; I<=12; ++I) Put(Clear,Middle-Half-30000,Runway+I*150);
    // Four precision approach path indicators: two white and two red on a three degree glide path.
    const float Settings[] = {3.5f,3.17f,2.83f,2.5f};
    for (int I=0; I<4; ++I)
    {
        auto* Unit = Lamps({1.f,.93f,.78f},Settings[I]);
        for (int L=0; L<3; ++L) Put(Unit,Middle-Half+30000,Runway-Edge-1500-I*900+L*55-55,48);
    }
    // Blue edge lights along the parallel taxiway.
    for (double X=-20000; X<=146000; X+=3000)
        for (double S : {-1.,1.}) Put(Blue,X,Runway-30000+S*3550,18);
}
