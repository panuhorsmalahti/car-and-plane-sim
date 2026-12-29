#include "HelsinkiTraffic.h"
#include "Helsinki.h"
#include "PersonRig.h"
#include "Components/BoxComponent.h"

void AHelsinkiTraffic::BuildPeople(UMaterialInterface* Surface)
{
    using namespace Helsinki;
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
        Person.Speed = 135;
        Person.Figure = NewObject<UPersonRig>(this);
        Person.Figure->SetupAttachment(Person.Body);
        Person.Figure->RegisterComponent();
        const auto& Names = UPersonRig::Names();
        if (!Person.Figure->Dress(Names[I%Names.Num()],.13f+I*.61f)) UE_LOG(LogTemp,Error,TEXT("Pedestrian %d has no figure"),I);
        Person.Figure->SetCullDistance(30000);
        Person.Figure->SetWorldLocationAndRotation(Person.Body->GetComponentLocation()-FVector(0,0,A.Z),(B-A).Rotation());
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
        // Nobody walks at quite the same pace, and all hurry a little in the rain.
        Person.Pause = FMath::Max(0.,Person.Pause-Dt);
        const double Pace = Wait || Person.Pause>0 ? 0 : (126+(&Person-People.GetData())*31%22)+Rain*25;
        Person.Speed = FMath::FInterpConstantTo(Person.Speed,Pace,Dt,Pace<Person.Speed ? 330. : 190.);
        Person.Distance += Person.Speed*Dt;
        if (Person.Distance >= FVector::Distance(Person.A,Person.B))
        {
            Swap(Person.A,Person.B);
            Person.Distance = 0;
            Person.Speed = 0;
            Person.Pause = 1.7;
        }
        const FVector T = (Person.B-Person.A).GetSafeNormal();
        const FVector Position = Person.A+T*Person.Distance;
        Person.Body->SetWorldLocationAndRotation(Position,T.Rotation());
        Obstacles.Add(Position);
        if (Person.Figure && FVector::DistSquared(Viewer,P)<FMath::Square(30000.))
            Person.Figure->Advance(Dt,Position-FVector(0,0,Person.A.Z),T,Person.Speed,Rain>.2f);
    }
}
