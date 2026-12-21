#include "Skyline.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "VehicleMesh.h"
using namespace VehicleMesh;

void ASkyline::BuildBody()
{
    auto* Base = LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    FPanelMesh Shell;
    const FVector Up = FVector::UpVector;
    const FVector X = FVector::ForwardVector;
    const FVector Y = FVector::RightVector;
    // Cross sections follow the rear deck, cabin belt line and sloped bonnet.
    const double Stations[] = {-229,-219,-174,-169,-162,-151,-133.25,-115,-104,-97,-92,
        -45,35,92,97,104,115,133.25,151,162,169,174,216,229};
    auto Profile = [](double Pos, double Side)
    {
        const double Arch = FMath::Abs(FMath::Abs(Pos)-133.25);
        const double Edge = FMath::Max(0.,FMath::Abs(Pos)-217.);
        const double Height = 88 - 0.065 * FMath::Max(0.,Pos-55) - Edge*0.34;
        const double Width = 87 + (Arch < 47 ? 2 : 0) - Edge*0.42;
        const double Sill = Arch > 37 ? 16 : 33+FMath::Sqrt(37*37-Arch*Arch);
        return TArray<FVector>{{Pos,Side*Width,Sill},{Pos,Side*Width,Height-6},
            {Pos,Side*(Width-6),Height},{Pos,0,Height+1.5}};
    };
    for (double Side : {-1.,1.})
    {
        for (int I=1; I<UE_ARRAY_COUNT(Stations); ++I)
        {
            auto A = Profile(Stations[I-1],Side), B = Profile(Stations[I],Side);
            for (int J=0; J<3; ++J)
                Shell.Quad(Blue,A[J],B[J],B[J+1],A[J+1],J==0 ? Y*Side : Up);
            Shell.Quad(Rubber,A[0],B[0],B[0]-Y*Side*26,A[0]-Y*Side*26,-Up);
        }
        Shell.Box(Blue,{0,Side*86,17},{183,8,9});
        Shell.Box(DarkBlue,{0,Side*87,23},{181,2,2});
        Shell.Box(Rubber,{-46,Side*87.5,77},{16,2,3});
        // Greenhouse, pillars and door mirrors.
        FVector A(-146,Side*77,86), B(93,Side*77,86), C(24,Side*62,132), D(-80,Side*62,132);
        Shell.Quad(Glass,A,B,C,D,Y*Side);
        Shell.Quad(Blue,A,{-103,Side*78,86},{-60,Side*63,133},D,Y*Side);
        Shell.Quad(Rubber,{-55,Side*78,86},{-48,Side*78,86},{-43,Side*63,133},{-50,Side*63,133},Y*Side);
        Shell.Quad(Blue,{85,Side*78,86},B,C,{18,Side*63,133},Y*Side);
        Shell.Box(Blue,{68,Side*92,94},{13,24,10});
        Shell.Box(Glass,{61,Side*96,94},{1,15,7});
        // Twin round rear lamps with bezels, and high rear wing.
        for (double Lateral : {38.,64.})
        {
            const double R = Lateral>50 ? 10.5 : 8.5;
            Shell.Disc(Rubber,{-230,Side*Lateral,67},X,R+1.5,4);
            Shell.Disc(Red,{-232,Side*Lateral,67},X,R,2);
            Shell.Disc(DarkBlue, {-233,Side*Lateral,67},X,R*0.52,1);
        }
        Shell.Box(Blue,{-197,Side*66,101},{17,5,30},FRotator(16,0,0));
        Shell.Box(Blue,{-202,Side*82,115},{32,3,11});
        Shell.Box(Glass,{229,Side*54,63},{4,49,13});
        Shell.Box(White,{231,Side*52,63},{2,39,9});
        Shell.Box(Amber,{231,Side*76,63},{2,6,9});
        Shell.Box(Rubber,{229,Side*62,33},{4,31,16});
        Shell.Box(Red,{-230,Side*67,32},{2,15,4});
    }
    Shell.Quad(Glass,{93,-77,86},{93,77,86},{24,62,132},{24,-62,132},X);
    Shell.Quad(Glass,{-146,-77,86},{-146,77,86},{-80,62,132},{-80,-62,132},-X);
    Shell.Box(Blue,{-28,0,133},{106,127,5});
    Shell.Box(Rubber,{0,0,39},{439,123,42});
    Shell.Box(Blue,{-225,0,50},{9,162,66});
    Shell.Box(Blue,{224,0,45},{10,161,56});
    Shell.Box(Blue,{-201,0,116},{30,164,4},FRotator(-5,0,0));
    Shell.Box(Rubber,{-231,0,47},{3,155,2});
    Shell.Box(DarkBlue,{-230,0,40},{4,60,15});
    Shell.Box(White,{-233,0,40},{2,49,11});
    Shell.Box(White,{-230,0,66},{3,8,4});
    Shell.Box(Red,{-231,0,60},{4,9,5});
    Shell.Box(Rubber,{-226,0,17},{12,161,9});
    Shell.Disc(Alloy,{-230,-54,20},X,7,10);
    Shell.Disc(Rubber,{-235,-54,20},X,5.7,1);
    Shell.Box(Rubber,{230,0,61},{4,49,14});
    Shell.Box(Rubber,{230,0,33},{4,78,22});
    Shell.Box(Rubber,{226,0,15},{16,168,4});
    Shell.Attach(GetRootComponent(),FVector(0,0,-54.66),Base);

    for (const FChaosWheelSetup& Hub : Drive->WheelSetups)
    {
        auto* Pivot = NewObject<USceneComponent>(this);
        Pivot->SetupAttachment(GetRootComponent());
        Pivot->SetRelativeLocation(Hub.AdditionalOffset);
        Pivot->RegisterComponent();
        Wheels.Add(Pivot);
        FPanelMesh Wheel;
        const double Side = FMath::Sign(Hub.AdditionalOffset.Y);
        Wheel.Disc(Rubber,FVector::ZeroVector,Y,32.66,24.5);
        Wheel.Disc(Alloy,Y*Side*12.3,Y,23,1);
        Wheel.Disc(Glass,Y*Side*13,Y,21,1);
        for (int I=0; I<3; ++I)
            Wheel.Box(Alloy,Y*Side*14,{43,2,4},FRotator(I*60.,0,0));
        Wheel.Disc(Rubber,Y*Side*15,Y,5,2);
        Wheel.Attach(Pivot,FVector::ZeroVector,Base);
    }
}
