#pragma once

// Plain data across the Unreal / JSBSim module boundary. SI position, aviation instruments.
struct FlightInput
{
    int engineOn[2] = {1,1};        // fuel and spark
    int crank[2] = {1,1};           // air to the starter
    double northWindMps = 0, eastWindMps = 0, downWindMps = 0, wetness = 0;
    double slick = 0;     // share of the braking that snow and ice take away
    double temperatureC = 15, seaLevelHpa = 1013.25, humidityPct = 0;
    double groundM = 0;             // height of the ground below, over the field
    double payloadKg = 10000;       // passengers, bags and freight
    double throttle = 0, pitch = 0, roll = 0, yaw = 0, trim = 0;
    double flaps = 0.25, gear = 1, brake = 1, spoilers = 0, reverse = 0;
};
struct FlightState
{
    double north = 0, east = 0, height = 0;
    double pitch = 0, bank = 0, heading = 0;
    double knots = 0, groundKnots = 0, climbFpm = 0;
    double n1Left = 0, n1Right = 0, fuelKg = 0, gear = 1, flaps = 0;
    double densityKgM3 = 0;
    int running[2] = {};
    double n2[2] = {}, thrustLbs[2] = {};
    int onGround = 1;
    double trueKnots = 0, track = 0, totalAirC = 0;
    double exhaustC[2] = {}, oilPsi[2] = {}, oilC[2] = {}, flowKgHour[2] = {};
    double aboveGround = 0;         // metres, as height is over the field
    double load = 1, lift = 0;      // g felt on the floor; lift over weight
    double massKg = 62400;
};
struct FlightModel;
#ifdef SIMFLIGHT_BUILD
#define SIM_API extern "C" __declspec(dllexport)
#else
#define SIM_API extern "C" __declspec(dllimport)
#endif
SIM_API FlightModel* FlightStart(const char* root, int cold = 0, double north = 0, double east = 0, double heading = 0, double groundM = 0);
SIM_API int FlightStep(FlightModel* model, const FlightInput* controls, FlightState* state);
SIM_API void FlightStop(FlightModel* model);
inline constexpr double FlightDelta = 1.0/120.0;
