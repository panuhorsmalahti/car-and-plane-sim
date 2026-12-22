#include "HelsinkiTraffic.h"
#include "Helsinki.h"
#include "VehicleMesh.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

void AHelsinkiTraffic::BuildPeople(UMaterialInterface* Surface)
{
    using namespace Helsinki;
    auto* Sphere = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    const FLinearColor Coats[] = {{.85f,.25f,.015f},{.025f,.14f,.35f},{.02f,.33f,.21f},{.6f,.035f,.055f}};
    auto Add = [&](FVector A,FVector B,double Start,bool Crossing=false)
    {
        const int I = People.Num();
        FPedestrian& Person = People.AddDefaulted_GetRef();
        Person.A = A;
        Person.B = B;
        Person.Distance = Start;
        Person.Crossing = Crossing;
        Person.Body = NewObject<UBoxComponent>(this);
        Person.Body->SetupAttachment(GetRootComponent());
        Person.Body->InitBoxExtent({20,25,82});
        Person.Body->SetCollisionProfileName(TEXT("BlockAllDynamic"));
        Person.Body->SetWorldLocationAndRotation(A+(B-A).GetSafeNormal()*Start,(B-A).Rotation());
        Person.Body->RegisterComponent();
        if (!FApp::CanEverRender()) return;
        auto Shape = [&](USceneComponent* Parent,FVector Centre,FVector Size,FLinearColor Colour)
        {
            auto* Mesh = NewObject<UStaticMeshComponent>(this);
            Mesh->SetupAttachment(Parent);
            Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Mesh->SetStaticMesh(Sphere);
            Mesh->SetCullDistance(30000);
            Mesh->SetRelativeLocation(Centre);
            Mesh->SetRelativeScale3D(Size/100.);
            Mesh->RegisterComponent();
            Mesh->CreateDynamicMaterialInstance(0,Surface)->SetVectorParameterValue(TEXT("Color"),Colour);
            return Mesh;
        };
        auto Pivot = [&](FVector Position)
        {
            auto* Joint = NewObject<USceneComponent>(this);
            Joint->SetupAttachment(Person.Body);
            Joint->SetRelativeLocation(Position);
            Joint->RegisterComponent();
            return Joint;
        };
        const FLinearColor Navy(.022f,.036f,.065f), Dark(.02f,.012f,.008f);
        const FLinearColor Skin = I%3 ? FLinearColor(.71f,.4f,.24f) : FLinearColor(.31f,.13f,.065f);
        const auto Coat = Coats[I%4];
        Shape(Person.Body,{0,0,31},{33,45,77},Coat);
        Shape(Person.Body,{0,0,6},{31,38,27},Navy);
        Shape(Person.Body,{1,0,75},{22,20,29},Skin);
        Shape(Person.Body,{-2,0,82},{23,22,18},Dark);
        Shape(Person.Body,{-15,0,31},{20,33,49},Navy);
        for (int J=0; J<2; ++J)
        {
            double S = J ? 1 : -1;
            auto* Leg = Person.Legs[J] = Pivot({0,S*10,5});
            Shape(Leg,{0,0,-23},{19,17,51},Navy);
            Shape(Leg,{0,0,-61},{14,14,46},Navy);
            Shape(Leg,{6,0,-82},{27,13,10},Dark);
            auto* Arm = Person.Arms[J] = Pivot({0,S*23,53});
            Shape(Arm,{1,0,-23},{14,13,57},Coat);
            Shape(Arm,{3,0,-54},{10,10,16},Skin);
        }
        Person.Umbrella = Pivot({17,20,25});
        Shape(Person.Umbrella,{0,0,40},{2,2,85},Dark);
        Shape(Person.Umbrella,{-8,-10,82},{112,112,24},Coat);
        Person.Umbrella->SetVisibility(false,true);
    };
    Add({Crosswalk,Parking-1380,89},{Crosswalk,Parking+1280,89},200,true);
    for (int I=0; I<3; ++I)
    {
        Add({-2110,Parking+820+I*165.,89},{2700,Parking+820+I*165.,89},700+1370*I);
        Add({HomeX-2350,HomeY+1000+I*325.,87},{HomeX-990,HomeY+1000+I*325.,87},200+I*390);
    }
}

void AHelsinkiTraffic::Walk(double Dt, float Rain, TArray<FVector>& Obstacles)
{
    using namespace Helsinki;
    const int PlayerCount = Obstacles.Num();
    for (FPedestrian& Person : People)
    {
        const FVector P = Person.Body->GetComponentLocation();
        const FVector Forward = (Person.B-Person.A).GetSafeNormal();
        bool Wait = false;
        for (int I=0; I<PlayerCount; ++I)
        {
            const FVector& Other = Obstacles[I];
            const FVector Offset = Other-P;
            if (FVector::DotProduct(Offset,Forward)>0 && Offset.Size2D()<330 && Other.Z<300) Wait = true;
        }
        if (Person.Crossing)
        {
            // Reserve both lanes before stepping off the curb. Allow vehicles already
            // inside the crossing to leave before admitting the pedestrian.
            const double FromCentre = (P.Y-Parking)*Forward.Y;
            if (FromCentre>=-730 && FromCentre<-665)
            {
                for (const FCar& Car : Cars)
                {
                    const FVector Q = Car.Body->GetComponentLocation();
                    if (FMath::Abs(Q.X-Crosswalk)<510 && FMath::Abs(Q.Y-Parking)<550) Wait = true;
                }
                for (const FVector& Other : Obstacles)
                    if (FMath::Abs(Other.X-Crosswalk)<1200 && FMath::Abs(Other.Y-Parking)<620) Wait = true;
            }
            if (FromCentre>=-730 && FromCentre<625 && (!Wait || FromCentre>=-665))
            {
                for (double Side : {-265.,265.})
                    Obstacles.Add({Crosswalk,Parking+Side,90});
            }
        }
        const double Step = Wait ? 0. : Dt*(135+Rain*25);
        Person.Distance += Step;
        Person.Phase += Step*.048;
        if (Person.Distance >= FVector::Distance(Person.A,Person.B))
        {
            Swap(Person.A,Person.B);
            Person.Distance = 0;
        }
        const FVector T = (Person.B-Person.A).GetSafeNormal();
        const FVector Position = Person.A+T*Person.Distance;
        Person.Body->SetWorldLocationAndRotation(Position,T.Rotation());
        Obstacles.Add(Position);
        if (!Person.Umbrella || FVector::DistSquared(Viewer,P)>FMath::Square(30000.)) continue;
        const double Swing = Wait ? 0 : 22*FMath::Sin(Person.Phase);
        const bool Open = Rain>.2f;
        if (Person.Umbrella->IsVisible()!=Open) Person.Umbrella->SetVisibility(Open,true);
        for (int I=0; I<2; ++I)
        {
            const double Angle = I ? Swing : -Swing;
            Person.Legs[I]->SetRelativeRotation(FRotator(Angle,0,0));
            Person.Arms[I]->SetRelativeRotation(FRotator(Open && I ? 32 : -Angle,0,0));
        }
    }
}
