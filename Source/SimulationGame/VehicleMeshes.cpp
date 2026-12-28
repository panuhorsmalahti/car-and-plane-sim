#include "VehicleMeshes.h"
#include "VehicleArt.h"

int32 UVehicleMeshesCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
    FString Only;
    FParse::Value(*Params,TEXT("only="),Only);
    for (const TCHAR* Model : {TEXT("Skyline"),TEXT("SkylineRival"),TEXT("Airliner"),TEXT("Traffic"),TEXT("Cathedral")})
    {
        if (!Only.IsEmpty() && Only!=Model) continue;
        FVehicleArt Art;
        if (!Art.Read(Model) || !Art.Bake())
        {
            UE_LOG(LogTemp,Error,TEXT("Could not make the static meshes of %s"),Model);
            return 1;
        }
        CollectGarbage(RF_NoFlags);
    }
#endif
    return 0;
}
