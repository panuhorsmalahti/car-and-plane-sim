// Where the lamps of the city, the roads and the airport stand. Lamps.cpp decides which of them really shine.
#include "Helsinki.h"
#include "Lamps.h"
#include "SimGameMode.h"

namespace
{
    const FLinearColor LampWarm(1.f,.70f,.40f), LampWhite(1.f,.86f,.66f), LampCool(1.f,.95f,.87f);
}

void ASimGameMode::StreetLamp(FVector At,FVector Over,bool City)
{
    // The head hangs over the road and shines down, a little ahead of itself.
    const FVector Way = (FVector(0,0,-1)+Over*.18).GetSafeNormal();
    Lamplight.Add({At,Way,City ? LampWarm : LampWhite,City ? 420.f : 640.f,3000,69},City ? 1150 : 1350,34);
}

void ASimGameMode::BuildLamplight(TFunctionRef<void(FVector,FVector)> Metal)
{
    using namespace Helsinki;
    // City streets: posts on the pavement, on alternate sides of the street.
    for (int Row=0; Row<=15; ++Row)
        for (int I=0; I<30; ++I)
        {
            const double Side = (I+Row)%2 ? 1 : -1, X = -48900+I*3200., Y = -7000.-Row*4200+Side*455;
            bool Crossing = false;
            for (int Column=0; Column<=4; ++Column) Crossing |= FMath::Abs(X-(-50400.+Column*24000))<450;
            if (Crossing) continue;
            Metal({X,Y,360},{13,13,720});
            Metal({X,Y-Side*75,716},{9,150,9});
            Metal({X,Y-Side*150,713},{22,62,12});
            StreetLamp({X,Y-Side*150,702},{0,-Side,0},true);
        }
    // The cathedral is lit from the square and from its own roofs.
    const FVector Church(56000,-58400,0);
    for (double SX : {-1.,1.})
        for (double SY : {-1.,1.})
        {
            const FVector From = Church+FVector(SX*5200,SY*3600,60);
            FLamplight::FPost Flood{From,(Church+FVector(SX*700,SY*500,2100)-From).GetSafeNormal(),LampWhite,26000,10000,44,5};
            Lamplight.Add(Flood,0,20);
            const FVector Roof = Church+FVector(SX*1450,SY*1450,2450);
            Lamplight.Add({Roof,(Church+FVector(0,0,4300)-Roof).GetSafeNormal(),LampWhite,6000,4600,42,5},0,14);
        }
    // Airport: floodlights along the roof of the terminal and high on the hangar, over the stands.
    for (int I=0; I<13; ++I)
    {
        const FVector At(34400+I*7200.,Stand-120,2080);
        Metal(At+FVector(0,-20,20),{160,40,50});
        Lamplight.Add({At,FVector(0,.80,-.60).GetSafeNormal(),LampCool,9000,9500,60,2.4f},4300,60);
    }
    for (double SX : {-1.,1.})
        for (double SY : {-1.,1.})
        {
            const FVector At(SX*2700,Stand+SY*2620,1880);
            Metal(At-FVector(0,SY*30,-14),{190,60,40});
            Lamplight.Add({At,FVector(SX*.25,SY*.72,-.66).GetSafeNormal(),LampCool,6000,8000,62,2},2700,54);
            // Inside, under the roof.
            Lamplight.Add({FVector(SX*1500,Stand+SY*1150,1880),FVector(0,0,-1),LampCool,1100,3400,76},0,40);
        }
    // Hangar door, car park and walkway.
    Lamplight.Add({FVector(1300,Stand-2560,330),FVector(0,-.35,-.94).GetSafeNormal(),LampWarm,70,1700,72},420,16);
    for (double X : {-900.,1300.,3400.})
    {
        const double Y = Parking-1230;
        Metal({X,Y,360},{13,13,720});
        Metal({X,Y+75,716},{9,150,9});
        StreetLamp({X,Y+150,702},{0,1,0},true);
    }
    // The yard at home and the lamp over the garage.
    Lamplight.Add({FVector(HomeX+268,HomeY,335),FVector(-.45,0,-.9).GetSafeNormal(),LampWarm,90,2000,74},520,16);
    Metal({HomeX-900,HomeY+1500,260},{10,10,520});
    Lamplight.Add({FVector(HomeX-900,HomeY+1500,520),FVector(0,0,-1),LampWarm,160,2200,72},700,24);
    // By the lake.
    for (double S : {-1.,1.})
    {
        const FVector At(FLakeRoad::JunctionX-2300,FLakeRoad::Y+S*1900,0);
        Metal(At+FVector(0,0,260),{10,10,520});
        Lamplight.Add({At+FVector(0,0,520),FVector(0,0,-1),LampWarm,190,2400,72},800,24);
    }
    // Floodlit grid and pit straight.
    if (Track.Ready())
        for (int I=-2; I<=3; ++I)
            for (double S : {-1.,1.})
            {
                const FTransform Foot = Track.Pose(I*2600.,S*1150,0);
                const FVector At = Foot.GetLocation();
                Metal(At+FVector(0,0,600),{18,18,1200});
                Lamplight.Add({At+FVector(0,0,1200),(Foot.GetUnitAxis(EAxis::Y)*-S*.62-FVector(0,0,1)).GetSafeNormal(),LampCool,2200,5000,66,1.6f},0,50);
            }
}
