#pragma once

#include "CoreMinimal.h"

// Runway-relative positions in metres: north along the runway, east of its centreline.
struct FNavaid { int32 Frequency; const TCHAR* Ident; const TCHAR* Morse; double North, East; bool Ils; };
inline const FNavaid Navaids[] =
{
    {110300,TEXT("IHK"),TEXT(".. .... -.-"),1900,0,true},
    {114200,TEXT("HEL"),TEXT(".... . .-.."),500,600,false},
};
