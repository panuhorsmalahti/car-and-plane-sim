#pragma once
#include "Airfields.h"

// Positions in metres as in Airfields.h.
struct FNavaid { int32 Frequency; const TCHAR* Ident; const TCHAR* Morse; double North, East; const FRunwayEnd* Beam; };
inline const FNavaid Navaids[] =
{
    {110300,TEXT("IHK"),TEXT(".. .... -.-"),1900,0,&RunwayEnds[0]},
    {114200,TEXT("HEL"),TEXT(".... . .-.."),500,600,nullptr},
    {110100,TEXT("TP"),TEXT("- .--."),124801.08,-65127.48-FieldEast,&RunwayEnds[1]},
    {116200,TEXT("PIR"),TEXT(".--. .. .-."),124036.16,-67571.26-FieldEast,nullptr},
};
