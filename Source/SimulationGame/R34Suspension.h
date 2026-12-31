#pragma once

#include "CoreMinimal.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "TireModel.h"
#include "BrakeModel.h"
#include "AeroModel.h"
#include "R34Suspension.generated.h"

// BNR34 multilink suspension. Each corner is a sprung chassis, an unsprung hub and a
// tire spring against the road. Rates are wheel rates in SI units, estimated for a
// road-going V-spec rather than measured from a car.
struct FR34Corner
{
    float Travel = 0;      // cm from design ride height, jounce positive
    float Velocity = 0;    // m/s, jounce positive
    float Spring = 0;      // N through spring, damper, stops and bar
    float TireLoad = 0;    // N
    float Camber = 0;      // degrees relative to the body, negative leans the top inboard
    float Toe = 0;         // degrees, toe-in positive
    float Give = 0;        // degrees the bushes let the wheel steer, right positive
    float Shift = 0;       // cm the bushes let the hub move forward
    bool Contact = false;
};

struct FR34Tire
{
    Tire::FState State;
    float Load = 0;          // N
    float Friction = 0;      // peak coefficient available
    float SlipRatio = 0;
    float SlipAngle = 0;     // degrees
    bool Abs = false;
};

// What the air around the car is doing, from the game thread.
struct FR34Air
{
    FVector Wind = FVector::ZeroVector;  // world, m/s
    float Density = 1.2f;                // kg/m3
    float Wake = 0;                      // 0 clean air to 1 close behind a car
    int32 Wing = 1;
};

// What a crash has done to the hardware. All ones and zeros on a healthy car.
struct FR34Damage
{
    float Toe[4] = {}, Camber[4] = {};   // degrees on top of the kinematics
    float Weak[4] = {};                  // share of spring and damper lost
    float Rub[4] = {};                   // N m of bodywork and bent hub against the wheel
    float Gas[4] = {1,1,1,1};            // share of the tyre's gas left
    bool Broken[4] = {};                 // half shaft and links gone
    float Drag = 1, Front = 1, Rear = 1; // aerodynamic shares
};

// What the workshop can change. Shares of the standard part, or as noted.
struct FR34Setup
{
    static constexpr float StandardBalance = 2100.f/3300.f;
    int32 Compound = Tire::Street;       // goes on with the next set of tyres
    float Pressure[2] = {Tire::ColdPressure,Tire::ColdPressure};   // bar cold, front and rear
    float Spring[2] = {1,1}, Damper[2] = {1,1}, Bar[2] = {1,1};
    float BrakeFront = StandardBalance;  // share of the braking done by the front wheels
    bool operator==(const FR34Setup&) const = default;
};

// What use has done to the tyres and brake pads, without their heat.
struct FR34Wear
{
    float Depth[4][3], Graining[4] = {}, Blister[4] = {}, FlatSpot[4] = {}, Pads[4];
    FR34Wear()
    {
        for (int32 I=0; I<4; ++I) { for (float& D : Depth[I]) D = Tire::NewDepth; Pads[I] = Brake::NewPad; }
    }
    friend FArchive& operator<<(FArchive& Ar,FR34Wear& W)
    {
        for (int32 I=0; I<4; ++I)
        {
            for (float& D : W.Depth[I]) Ar << D;
            Ar << W.Graining[I] << W.Blister[I] << W.FlatSpot[I] << W.Pads[I];
        }
        return Ar;
    }
};

struct FR34Telemetry
{
    FCriticalSection Lock;
    FR34Corner Corners[4];
    FR34Tire Tires[4];
    Brake::FState Brakes[4];
    // Written by the game thread.
    Tire::FEnvironment Environment;
    float FrontRightLeak = 1;
    Tire::FGround Ground[4];
    float Rough[4] = {};   // unevenness against a good public road
    FR34Damage Damage;
    float Shock[4] = {};   // N s spent above the overload of a corner, until read
    FR34Air Air;
    Aero::FForces Aero;
    FR34Setup Setup;
    bool ResetTires = true;
    TOptional<FR34Wear> Worn;   // goes on with the next reset, instead of new parts
    // From a steering wheel on the desk: the angle of the road wheels, degrees, used instead of the steering input.
    bool Column = false;
    float ColumnAngle = 0;
    float Rack = 0;        // N m the road wheels put on the steering, right positive
};

namespace R34Suspension
{
    constexpr float Jounce = 8.f, Droop = 10.f, TraceRaise = 14.f;  // cm
    constexpr float HubMass = 44.f;                                 // kg per corner
    constexpr float Overload = 22000.f;                             // N a corner carries without harm
    constexpr float TireRate = 275000.f, TireDamping = 700.f;       // N/m, Ns/m
    constexpr float StaticTireDeflection = 1.45f;                   // cm, for the art ride height

    float SpringRate(bool Front);
    float DamperForce(bool Front, float Velocity, float SprungMass);
    // Spring, packer and top-out force pushing the wheel away from the body.
    float ElasticForce(bool Front, float TravelMetres, float StaticForce, float Stiffer=1);
    float Camber(bool Front, float Travel);
    float Toe(bool Front, float Travel);
    // Rubber bushes in the arms, with the tyre's forces in N at the hub. Under side force the front wheels
    // steer a little out of the bend and the rear ones into it; braking pulls the rear wheels to toe-in.
    float SteerGive(bool Front, float Fx, float Fy, float Side);
    float CamberGive(float Fy, float Side);
}

UCLASS()
class UR34Movement : public UChaosWheeledVehicleMovementComponent
{
    GENERATED_BODY()
public:
    UR34Movement(const FObjectInitializer& Init);
    virtual TUniquePtr<Chaos::FSimpleWheeledVehicle> CreatePhysicsVehicle() override;
    FR34Corner Corner(int32 Wheel) const;
    FR34Tire TireState(int32 Wheel) const;
    Brake::FState BrakeState(int32 Wheel) const;
    void SetGround(const Tire::FGround (&Ground)[4],const float (&Rough)[4]);
    void SetTireEnvironment(const Tire::FEnvironment& Environment,float FrontRightLeak);
    void SetAirEnvironment(const FR34Air& Air);
    void SetDamage(const FR34Damage& Damage);
    // Impulse beyond what a corner carries without harm since the last call, N s.
    float TakeShock(int32 Wheel);
    Aero::FForces AeroState() const;
    void SetSetup(const FR34Setup& Setup);
    // New tyres, pads and fluid at ambient temperature.
    void FitNewTires();
    void FitWorn(const FR34Wear& Wear);
    FR34Wear Wear() const;
    // The road wheels follow a real steering wheel at once; the pedals too.
    void SetColumn(TOptional<float> Angle);
    float RackTorque() const;

private:
    TSharedRef<FR34Telemetry, ESPMode::ThreadSafe> Telemetry = MakeShared<FR34Telemetry, ESPMode::ThreadSafe>();
};
