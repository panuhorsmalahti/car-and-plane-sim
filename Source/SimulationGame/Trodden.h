#pragma once

#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"

class ASimGameMode;
class UMaterialInstanceDynamic;
class UTexture2D;

// Grass pressed down by wheels and feet, pushed aside by cars and laid flat by jets. A map of the 64 m around the camera
// tells every blade which way it leans and how far; it wraps round as the camera moves. M_Grass and M_Plant read it.
class FTrodden
{
public:
    static constexpr int32 Side = 1024;
    static constexpr double Cell = 6.25, Reach = 2800;       // cm; past the reach the grass stands

    // Something heavy went from one place to the other. Hard is how far the blades go down, Kept how far they stay down.
    void Press(FVector2D From,FVector2D To,double Width,float Hard,float Kept);
    // Something passed over: tall plants bend beneath it and spring back.
    void Brush(FVector2D From,FVector2D To,double Width);
    // As Press, and laid again when the camera comes back to it.
    void Track(FVector2D From,FVector2D To,double Width,float Hard,float Kept);
    // Air out of an engine, for this frame. The strongest counts.
    void Blow(const FVector& Mouth,const FVector& Way,float Length,float Strength);
    void Follow(ASimGameMode& Game,const FVector& Eye,float Dt);
    void Dress(UMaterialInstanceDynamic& Look);

    // How far down the grass is at a point, 0 to 1.
    float Pressed(FVector2D At) const;
    float Brushed(FVector2D At) const;

private:
    struct FTrack { FVector2f From, To; float Width, Hard, Kept; };
    TArray<FTrack> Tracks;
    int32 NextTrack = 0;
    TArray<FColor> Map;          // R and G the way, B how far down, A how far aside
    TArray<uint8> Hold;
    TArray<bool> Full, Fresh;    // rows with anything in them; rows to send to the graphics card
    FIntPoint Middle = FIntPoint(MAX_int32/2,MAX_int32/2);
    TStrongObjectPtr<UTexture2D> Picture;
    FVector StepAt = FVector::ZeroVector, Mouth = FVector::ZeroVector, Way = FVector::ForwardVector;
    double Clock = 0;
    float Length = 0, Strength = 0, Shown = -1;
    int32 Feet = 0, Passes = 0;
    static int32 Wrap(int32 I) { return I&(Side-1); }
    static FIntPoint CellAt(FVector2D P) { return {FMath::FloorToInt32(P.X/Cell),FMath::FloorToInt32(P.Y/Cell)}; }
    bool Holds(FIntPoint C,FIntPoint Centre) const { return FMath::Abs(C.X-Centre.X)<Side/2 && FMath::Abs(C.Y-Centre.Y)<Side/2; }
    void Stamp(const FTrack& T,bool Aside,const FIntPoint* Before=nullptr);
    void Shift(FIntPoint To);
    void Recover();
    void Send();
};
