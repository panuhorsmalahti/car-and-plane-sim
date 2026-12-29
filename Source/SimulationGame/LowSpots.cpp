#include "LowSpots.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
    constexpr int32 Dots = 256;
    struct FPatches
    {
        TArray<uint8> Data;
        FPatches()
        {
            if (FFileHelper::LoadFileToArray(Data,*(FPaths::ProjectContentDir()/TEXT("Environment/Patches.bin"))) && Data.Num()==Dots*Dots) return;
            UE_LOG(LogTemp,Error,TEXT("Content/Environment/Patches.bin is missing: no puddles"));
            Data.Init(127,Dots*Dots);
        }
        float At(double X,double Y,double Size,double Sin,double Cos) const
        {
            const double U = (X*Cos-Y*Sin)/Size*Dots-.5, V = (X*Sin+Y*Cos)/Size*Dots-.5;
            const double Fu = FMath::FloorToDouble(U), Fv = FMath::FloorToDouble(V);
            const int32 I = int32(int64(Fu)&(Dots-1)), J = int32(int64(Fv)&(Dots-1)), K = (I+1)&(Dots-1), L = (J+1)&(Dots-1);
            const float A = float(U-Fu), B = float(V-Fv);
            return FMath::Lerp(FMath::Lerp(float(Data[J*Dots+I]),float(Data[J*Dots+K]),A),FMath::Lerp(float(Data[L*Dots+I]),float(Data[L*Dots+K]),A),B)/255;
        }
    };
}

float LowSpots::Low(double X,double Y)
{
    static const FPatches Patches;
    // Sizes, turns and weights as in road_materials.py.
    static const double S1 = FMath::Sin(.2), C1 = FMath::Cos(.2), S2 = FMath::Sin(1.2), C2 = FMath::Cos(1.2), S3 = FMath::Sin(2.1), C3 = FMath::Cos(2.1);
    return 1-(.30f*Patches.At(X,Y,900,S1,C1)+.45f*Patches.At(X,Y,3100,S2,C2)+.25f*Patches.At(X,Y,14300,S3,C3));
}
