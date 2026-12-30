#pragma once
#include "CoreMinimal.h"
#include "Airfields.h"
#include "DeckComputer.h"

// The guided airport circuit is separate from the pilot-selected modes.
struct FDeckGuidance
{
    enum class ELateral { Roll, Heading, Route, Localizer };
    enum class EVertical { Pitch, Hold, VerticalSpeed, LevelChange, Route, Approach, Flare };
    enum class EThrust { Manual, Speed, N1 };
    ELateral Lateral = ELateral::Roll;
    EVertical Vertical = EVertical::Pitch;
    EThrust Thrust = EThrust::Manual;
    bool Director[2] = {false,false};
    bool AutoThrottle = false;
    int32 Channel = 0;          // 1 for A, 2 for B, 3 when both fly an approach to the ground
    // The instrument landing system the radio of the engaged side is tuned to.
    const FRunwayEnd* Beam = nullptr;
    // Waiting for the localizer and for the glide path.
    bool ArmedLateral = false, ArmedVertical = false;
    int32 Course[2] = {0,0};
    int32 Heading = 0, Speed = 195, Altitude = 3000, VerticalSpeed = 1000;
    int32 N1 = 92;
    bool Cws = false;
    double HoldFeet = 0;
    double TargetBank = 0, TargetPitch = 0;
    // After an automatic landing it keeps to the centreline with rudder and nose wheel until the aircraft is slow.
    bool Flying = false;        // it was already engaged a step ago
    bool Rolling = false;
    double Steer = 0;
    bool Lit(const FString& Key) const;
    bool Engaged() const { return Channel!=0; }
    void Disengage();
    void Select(const FString& Key,int32 Direction,const FlightState& State,const FDeckComputer& Fmc);
    void Update(const FlightState& State,const FDeckComputer& Fmc,FlightInput& Controls);
    FString LateralLabel() const;
    FString VerticalLabel() const;
private:
    bool Descending = false;    // on the way down along the route
    double Trim = 0;            // sink found missing on the glide path, ft/min
    double Push = 0;            // thrust found missing over time
};
