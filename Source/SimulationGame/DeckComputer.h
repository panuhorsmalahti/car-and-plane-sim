#pragma once
#include "CoreMinimal.h"
#include "SimFlight.h"

// Coordinates are relative to the game's runway datum, in metres.
struct FDeckFix
{
    const TCHAR* Name;
    double North, East;
    int32 Feet = 0, Knots = 0;      // to be met there on the way down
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
        {TEXT("STAND"),0,-160}, {TEXT("LAKE"),-5200,-1250},
        {TEXT("HEL"),500,600}, {TEXT("PIR"),124036,-73971},
        // Tampere 24: eleven and six miles out, and the threshold.
        {TEXT("CI24"),133427,-52741,2500,210}, {TEXT("FF24"),129612,-61178,2200,180}, {TEXT("RW24"),125034,-71304,293,145},
        {TEXT("DP24"),121632,-78827},
        // Helsinki 36, from the north-west by the west side.
        {TEXT("DW36"),5000,-13000,7000,250}, {TEXT("BS36"),-20572,-13000,3000,230},
        {TEXT("CI36"),-20572,0,2000,210}, {TEXT("FF36"),-11312,0,2000,180}, {TEXT("RW36"),-200,0,50,145}
    };
    enum { ToTampere, ToHelsinki, Arrive24, Arrive36, Circuits, Straight };
    static TArray<int32> Ways(int32 Kind);
    // The flight from one field to the other, ready to fly.
    void Plan(int32 Kind,int32 Feet,int32 Knots);
    FDeckCdu Cdu[2];
    FDeckRoute Active, Modified;
    bool Editing = false;
    int32 Leg = 0;
    void Press(int32 Side,const FString& Key);
    void Update(const FlightState& State);
    void Page(int32 Side,const FlightState& State,TArray<FString>& Rows) const;
    double Distance(const FlightState& State,int32 Index) const;
    double Bearing(const FlightState& State,int32 Index) const;
    // Along the legs from here, NM; to the end of the route by default.
    double Remaining(const FlightState& State,int32 Until=INDEX_NONE) const;
    // The track that brings the aircraft onto the active leg and keeps it there.
    double Course(const FlightState& State) const;
    // The height and speed the route asks for now: cruise until the last moment for a three degree descent to what lies ahead.
    double PathFeet(const FlightState& State) const;
    double PathKnots(const FlightState& State) const;
    double ToDescent(const FlightState& State) const;
private:
    FVector2D From = FVector2D::ZeroVector;
    bool Tracking = false;
};
