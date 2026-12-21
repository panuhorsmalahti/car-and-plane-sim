#include "Airliner.h"
#include "VehicleMesh.h"
#include "Components/TextRenderComponent.h"

void AAirliner::BuildJet()
{
    using namespace VehicleMesh;
    auto* Base = LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    FPanelMesh Body, Gear;
    const FVector Up = FVector::UpVector, Forward = FVector::ForwardVector;
    // Cross sections in cm relative to the flight model reference point.
    struct Ring { double X, Radius, Z; };
    const Ring Sections[] = {
        {-2200,3,179},{-2070,40,170},{-1770,115,128},{-1440,179,93},
        {-1280,188,85},{1360,188,85},{1460,177,76},{1545,150,55},
        {1650,112,25},{1720,72,16},{1745,35,13},{1750,1,13}
    };
    auto Point = [](Ring R,int Index)
    {
        const double A = Index*UE_DOUBLE_PI/32;
        return FVector(R.X,R.Radius*FMath::Cos(A),R.Z+R.Radius*1.04*FMath::Sin(A));
    };
    for (int I=1; I<UE_ARRAY_COUNT(Sections); ++I)
    {
        Ring A = Sections[I-1], B = Sections[I];
        for (int J=0; J<64; ++J)
        {
            FVector P = Point(A,J), Q = Point(A,J+1);
            const double Band = FMath::Sin((J+0.5)*UE_DOUBLE_PI/32);
            EPaint Finish = Band<-.48 ? Alloy : Band<-.39 ? Blue : White;
            if (A.X>=1460 && A.X<1650 && Band>.43 && Band<.78) Finish = Glass;
            Body.Quad(Finish,P,Q,Point(B,J+1),Point(B,J),P+Q-FVector(A.X,0,A.Z)*2);
        }
    }

    auto Foil = [&](FVector A,FVector B,FVector C,FVector D,FVector Half,EPaint Finish)
    {
        FVector P[] = {A,B,C,D};
        for (double S : {-1.,1.})
        {
            FVector H = S*Half;
            Body.Quad(Finish,A+H,B+H,C+H,D+H,H);
        }
        for (int I=0; I<4; ++I)
        {
            FVector U = P[I], V = P[(I+1)%4];
            Body.Quad(I==0 ? Alloy : Finish,U-Half,V-Half,V+Half,U+Half,U+V-P[(I+2)%4]-P[(I+3)%4]);
        }
    };
    Foil({-1170,0,234},{-1810,0,920},{-2030,0,920},{-2020,0,190},{0,17,0},Blue);
    for (double S : {-1.,1.})
    {
        FVector Side(0,S,0);
        Foil({360,S*100,-35},{-505,S*1690,65},{-660,S*1690,65},{-520,S*100,-35},Up*18,White);
        Foil({-505,S*1690,65},{-602,S*1790,310},{-663,S*1790,310},{-660,S*1690,65},Side*6,Blue);
        Foil({-1480,S*55,169},{-1920,S*710,268},{-2050,S*710,268},{-1910,S*55,169},Up*10,White);
        Body.Box(S<0 ? Red : White,{-570,S*1695,78},{30,18,18});
        // Stylised globe grid on the blue fin.
        for (int K=-2; K<=2; ++K)
        {
            for (int I=-10; I<10; ++I)
            {
                auto Globe = [&](double T, bool Meridian)
                {
                    double U = FMath::Sin(T)*167, V = K*65*FMath::Cos(T);
                    return FVector(-1790+(Meridian ? V : U),S*19,538+(Meridian ? U : V));
                };
                for (bool Meridian : {false,true})
                {
                    FVector A = Globe(I*0.157,Meridian), B = Globe((I+1)*0.157,Meridian);
                    FVector H = Meridian ? Forward*4 : Up*4;
                    Body.Quad(White,A-H,A+H,B+H,B-H,Side);
                }
            }
        }
        for (int I=0; I<40; ++I)
        {
            const double X = 1170-I*60;
            Body.Box(Glass,{X,S*187,100},{27,7,36});
        }
        for (double X : {-1270.,1290.})
        {
            Body.Box(Alloy,{X,S*187,72},{95,7,188});
            Body.Box(White,{X,S*190,72},{86,6,179});
            Body.Box(Glass,{X,S*194,106},{23,5,32});
            Body.Box(Blue,{X,S*194,56},{26,6,6});
        }
        auto* Title = NewObject<UTextRenderComponent>(this);
        Title->SetupAttachment(GetRootComponent());
        Title->SetText(FText::FromString(TEXT("U N I T E D")));
        Title->SetWorldSize(105);
        Title->SetHorizontalAlignment(EHTA_Center);
        Title->SetVerticalAlignment(EVRTA_TextCenter);
        Title->SetTextRenderColor(FColor(8,51,143));
        Title->SetRelativeLocationAndRotation({800,S*181,178},FRotator(0,S*90,0));
        Title->RegisterComponent();

        const FVector Engine(230,S*575,-151);
        Body.Box(Alloy,Engine+FVector(-68,0,87),{280,34,132});
        Body.Disc(Blue,Engine,Forward,102,298);
        Body.Disc(Alloy,Engine+Forward*149,Forward,103,26);
        Body.Disc(Rubber,Engine+Forward*163,Forward,90,4);
        Body.Disc(Alloy,Engine-Forward*167,Forward,81,40);
        Body.Disc(Glass,Engine-Forward*189,Forward,68,8);
        for (int I=0; I<22; ++I)
        {
            FVector R = Up.RotateAngleAxis(360.*I/22,Forward);
            Body.Quad(Glass,Engine+Forward*166,Engine+Forward*166+R*87,
                Engine+Forward*166+R.RotateAngleAxis(9,Forward)*87,Engine+Forward*166,Forward);
        }
        Body.Disc(Alloy,Engine+Forward*170,Forward,19,18);
    }
    for (FVector P : {FVector(1340,0,-280),FVector(-240,-287,-275),FVector(-240,287,-275)})
    {
        const double Radius = P.X>0 ? 42 : 55;
        Gear.Box(Alloy,P+Up*128,{20,20,256});
        for (double S : {-1.,1.})
        {
            FVector C = P+FVector(0,22*S,0);
            Gear.Disc(Rubber,C,FVector::RightVector,Radius,35);
            Gear.Disc(Alloy,C,FVector::RightVector,Radius*0.58,37);
        }
    }
    Body.Attach(GetRootComponent(),FVector::ZeroVector,Base);
    Gear.Attach(Wheels,FVector::ZeroVector,Base);
}
