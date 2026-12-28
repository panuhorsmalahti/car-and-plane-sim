#pragma once
#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "VehicleMeshes.generated.h"

// Turns the .vmesh models into static meshes. Run after building a model in Blender:
// UnrealEditor-Cmd SimulationGame.uproject -run=VehicleMeshes [-only=Skyline]
UCLASS()
class UVehicleMeshesCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    virtual int32 Main(const FString& Params) override;
};
