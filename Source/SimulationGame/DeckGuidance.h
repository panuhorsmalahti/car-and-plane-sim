#pragma once
#include "CoreMinimal.h"
#include "DeckComputer.h"

// The guided airport circuit is separate from the pilot-selected modes.
struct FDeckGuidance
{
    enum class ELateral { Roll, Heading, Route, Localizer };
    enum class EVertical { Pitch, Hold, VerticalSpeed, LevelChange, Route, Approach };
    enum class EThrust { Manual, Speed, N1 };
    ELateral Lateral = ELateral::Roll;
    EVertical Vertical = EVertical::Pitch;
    EThrust Thrust = EThrust::Manual;
    bool Director[2] = {false,false};
    bool AutoThrottle = false;
    int32 Channel = 0;
    int32 Course[2] = {0,0};
    int32 Heading = 0, Speed = 195, Altitude = 3000, VerticalSpeed = 1000;
    int32 N1 = 92;
    bool Cws = false;
    double HoldFeet = 0;
    double TargetBank = 0, TargetPitch = 0;
    bool Lit(const FString& Key) const;
    bool Engaged() const { return Channel!=0; }
    void Disengage();
    void Select(const FString& Key,int32 Direction,const FlightState& State,const FDeckComputer& Fmc);
    void Update(const FlightState& State,const FDeckComputer& Fmc,FlightInput& Controls);
    FString LateralLabel() const;
    FString VerticalLabel() const;
};
