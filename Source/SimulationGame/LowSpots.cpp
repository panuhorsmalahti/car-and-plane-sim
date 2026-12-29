#include "LowSpots.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
    constexpr int32 SheetDots = 256;
    struct FPatches
    {
        TArray<uint8> Data;
        FPatches()
        {
            if (FFileHelper::LoadFileToArray(Data,*(FPaths::ProjectContentDir()/TEXT("Environment/Patches.bin"))) && Data.Num()==SheetDots*SheetDots) return;
            UE_LOG(LogTemp,Error,TEXT("Content/Environment/Patches.bin is missing: no puddles"));
            Data.Init(127,SheetDots*SheetDots);
        }
        float At(double X,double Y,double Size,double Sin,double Cos) const
        {
            const double U = (X*Cos-Y*Sin)/Size*SheetDots-.5, V = (X*Sin+Y*Cos)/Size*SheetDots-.5;
            const double Fu = FMath::FloorToDouble(U), Fv = FMath::FloorToDouble(V);
            const int32 I = int32(int64(Fu)&(SheetDots-1)), J = int32(int64(Fv)&(SheetDots-1)), K = (I+1)&(SheetDots-1), L = (J+1)&(SheetDots-1);
            const float A = float(U-Fu), B = float(V-Fv);
            return FMath::Lerp(FMath::Lerp(float(Data[J*SheetDots+I]),float(Data[J*SheetDots+K]),A),FMath::Lerp(float(Data[L*SheetDots+I]),float(Data[L*SheetDots+K]),A),B)/255;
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
