#pragma once
#include "CoreMinimal.h"

// The runway ends in use, in metres of the flight model: north of the start of runway 36, east of its centreline, and above it.
// Tampere-Pirkkala is as published in the Finnish AIP (EF-AD 2 EFTP).
struct FRunwayEnd
{
    const TCHAR* Field;
    const TCHAR* Town;
    const TCHAR* Name;
    const TCHAR* Spoken;
    double North, East;         // threshold
    double Track, Long;
    double Ground, Far;         // height of the threshold and of the other end
    double Touch;               // from the threshold to where the glide path meets the runway
    int32 Beam;                 // ILS in kHz, zero without one
    const TCHAR* Ident;
    int32 Tower, Taxi, Atis;

    FVector2D Way() const { double S,C; FMath::SinCos(&S,&C,FMath::DegreesToRadians(Track)); return {C,S}; }
    // Metres past the threshold, and to the right of the centreline.
    double Along(double N,double E) const { return FVector2D(N-North,E-East)|Way(); }
    double Across(double N,double E) const { return FVector2D::CrossProduct(Way(),FVector2D(N-North,E-East)); }
    double Level(double Along_) const { return FMath::Lerp(Ground,Far,FMath::Clamp(Along_/Long,0.,1.)); }
    // Degrees off the beams: positive when the runway lies to the right, and when the aircraft is above the glide path.
    double Localizer(double N,double E) const { return FMath::RadiansToDegrees(FMath::Atan2(-Across(N,E),FMath::Max(1.,Long+300-Along(N,E)))); }
    double Glide(double N,double E,double Height) const
    {
        return FMath::RadiansToDegrees(FMath::Atan2(FMath::Max(0.,Height-3.3-Level(Touch)),FMath::Max(1.,Touch-Along(N,E))))-3;
    }
    // Where both can be received.
    bool Covers(double N,double E) const
    {
        const double A = Along(N,E), Off = FMath::Abs(Localizer(N,E));
        return Beam && A<Long+250 && A>-46300 && (Off<10 || (Off<35 && A>-31500));
    }
};
inline constexpr double FieldEast = 6400;       // the game's y of the centreline of runway 36, metres
inline const FRunwayEnd RunwayEnds[] =
{
    {TEXT("EFHK"),TEXT("Helsinki"),TEXT("36"),TEXT("runway 36"),-200,0,0,3400,0,0,350,110300,TEXT("IHK"),118600,121700,135075},
    {TEXT("EFTP"),TEXT("Tampere"),TEXT("24"),TEXT("runway 24"),125033.88,-64903.66-FieldEast,245.671,2700.17,74.01,81.30,300,110100,TEXT("TP"),118700,124275,133550},
    {TEXT("EFTP"),TEXT("Tampere"),TEXT("06"),TEXT("runway 06"),123921.48,-67364.05-FieldEast,65.671,2700.17,81.30,74.01,300,0,TEXT(""),118700,124275,133550},
};
inline const FRunwayEnd& EndAt(double N,double E)
{
    return FVector2D(N-RunwayEnds[1].North,E-RunwayEnds[1].East).SizeSquared()<FVector2D(N,E).SizeSquared() ? RunwayEnds[1] : RunwayEnds[0];
}
inline const FRunwayEnd* EndOf(const FString& Field)
{
    for (const auto& End : RunwayEnds) if (Field==End.Field) return &End;
    return nullptr;
}
