#pragma once
#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "TrackFloor.generated.h"

// The engine caches cooked collision under a key that leaves out procedural triangles, so an
// edited circuit would keep its old invisible ground. The fingerprint puts them back in.
UCLASS()
class UTrackFloor : public UProceduralMeshComponent
{
    GENERATED_BODY()
public:
    FString Fingerprint;
    virtual void GetMeshId(FString& OutMeshId) override { OutMeshId = Fingerprint; }
};
