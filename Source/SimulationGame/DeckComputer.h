#pragma once
#include "CoreMinimal.h"
#include "SimFlight.h"

// Coordinates are relative to the game's runway datum, in metres.
struct FDeckFix
{
    const TCHAR* Name;
    double North, East;
};
struct FDeckRoute
{
    TArray<int32> Legs;
    int32 CruiseFeet = 3000;
    int32 CruiseKnots = 195;
};
struct FDeckCdu
{
    FString Page = TEXT("INIT REF");
    FString Scratch;
    FString Message;
    int32 Offset = 0;
    float Brightness = 1;
};
struct FDeckComputer
{
    static constexpr FDeckFix Fixes[] = {
        {TEXT("EFHK"),0,0}, {TEXT("RWEND"),3200,0}, {TEXT("DEPT"),4600,0},
        {TEXT("XWIND"),6550,-1950}, {TEXT("DOWNW"),4600,-3900},
        {TEXT("BASE"),-5250,-3900}, {TEXT("FINAL"),-5250,0},
        {TEXT("STAND"),0,-160}, {TEXT("LAKE"),-5200,-1250}
    };
    FDeckCdu Cdu[2];
    FDeckRoute Active, Modified;
    bool Editing = false;
    int32 Leg = 0;
    void Press(int32 Side,const FString& Key);
    void Update(const FlightState& State);
    void Page(int32 Side,const FlightState& State,TArray<FString>& Rows) const;
    double Distance(const FlightState& State,int32 Index) const;
    double Bearing(const FlightState& State,int32 Index) const;
};
