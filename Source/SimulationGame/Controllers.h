#pragma once
#include "CoreMinimal.h"
#include "HAL/Runnable.h"
#include "HAL/ThreadSafeBool.h"

// What a wheel, pedals, shifter, yoke, throttle or button box can be made to do.
enum class EControl : uint8
{
    Steer, Throttle, Brake, Clutch, Handbrake, GearUp, GearDown,
    Gate1, Gate2, Gate3, Gate4, Gate5, Gate6, GateR, CarView, Ignition,
    Roll, Pitch, Rudder, Thrust, JetBrake, TrimUp, TrimDown, Release, Flaps, LandingGear, Reverser, SpeedBrake, JetView,
    Count
};

// Everything a device shows at one moment.
struct FDeviceState
{
    static constexpr int32 Axes = 8, Buttons = 144;    // the last sixteen are the directions of four hats
    float Axis[Axes] = {};                             // -1 to 1
    bool Button[Buttons] = {};
};

struct FBinding
{
    enum EKind : int32 { None, Axis, Button };
    FGuid Device;                 // the model, so that another socket does not matter
    int32 Kind = None, Index = 0;
    float Rest = 0, Full = 1;     // axis readings with the control let go and all the way
};

// Reads the devices and drives their motors, on a thread of its own so that neither waits for a frame.
class FControllers : public FRunnable
{
public:
    static FControllers& Get();
    struct FInfo { const TCHAR* Key; const TCHAR* Label; const TCHAR* Ask; bool Centred; bool Jet; FKey Press; };
    static const FInfo& Info(EControl Control);

    // Each frame, before the pawns move. Window owns the devices; without one nothing is opened.
    void Update(class UWorld& World);
    void Look();                  // for devices plugged in since
    void Stop() override;
    void Finish();

    bool Has(EControl Control) const;
    // Pedals and buttons 0 to 1, centred controls -1 to 1: right, back and down with the right foot are positive.
    float Value(EControl Control) const;
    bool Wheel() const { return Has(EControl::Steer); }
    bool Yoke() const { return Has(EControl::Roll) && Has(EControl::Pitch); }
    // The gear of the H shifter: -1 to 6, or nothing without one.
    TOptional<int32> Gate() const;

    // Asks the player for a control: the next one moved or pressed is taken. Several follow one another.
    void Ask(const TArray<EControl>& Wanted);
    bool Asking() const { return Queue.Num()>0; }
    bool Asking(EControl Control) const { return Queue.Num() && Queue[0]==Control; }
    void Skip();
    void Forget(EControl Control);
    FString Describe(EControl Control) const;
    FString Names() const;        // of the connected devices

    // For the motors, right and back positive, 1 is all they have. Must be repeated every frame.
    struct FForce { float Push = 0, Damping = 0, Spring = 0; };
    void Feel(bool Jet,const FForce& Wanted);
    // Which way the motor pushes is not agreed between makers: gives a nudge and watches the wheel.
    void Check();
    FString Checked;

    // A device made of numbers, for the tests.
    struct FPretend { FGuid Model; FDeviceState State; FForce Force; };
    FPretend* Pretend = nullptr;
    void Load();
    void Save() const;
    FBinding Bindings[int32(EControl::Count)];

private:
    virtual uint32 Run() override;
    bool Read(const FBinding& B,float& Out) const;
    struct FSeen { FGuid Model; FString Name; FDeviceState State; bool Driving = false, Flying = false, Motor = false; };
    void Listen(float Dt);
    void Take(EControl Control,const FBinding& New);

    // Shared with the thread.
    mutable FCriticalSection Lock;
    TArray<FSeen> Shared;
    FGuid Pushed;                 // the device that carries the force
    int32 PushedAxis = 0;
    FForce Force;
    double Fresh = 0;
    void* Window = nullptr;
    FThreadSafeBool Halt = false, Again = false;

    TArray<FSeen> Seen;           // this frame's copy
    class FRunnableThread* Thread = nullptr;
    TArray<EControl> Queue;
    TArray<FSeen> Before;         // the readings when a control was asked for
    TArray<FBinding> Used;        // axes already given out in this round: they are on their way back
    int32 Watched = -1, WatchedAxis = 0;
    float Lowest = 0, Highest = 0, Last = 0, Still = 0, Waited = 0;
    bool Held[int32(EControl::Count)] = {};
    float Checking = 0, CheckedFrom = 0;
    bool Loaded = false;
};
