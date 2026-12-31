#include "Controllers.h"
#include "Airliner.h"
#include "SimGameMode.h"
#include "SimSettings.h"
#include "Skyline.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/RunnableThread.h"
#include "InputKeyEventArgs.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CoreDelegates.h"
#include "Misc/ScopeLock.h"
#include "Widgets/SWindow.h"

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#include "Windows/HideWindowsPlatformTypes.h"
#pragma comment(lib,"dinput8.lib")
#pragma comment(lib,"dxguid.lib")
#endif

namespace
{
    const TCHAR* ControlSection = TEXT("/Script/SimulationGame.Controllers");
    const FControllers::FInfo ControlInfo[] =
    {
        {TEXT("Steer"),TEXT("Steering"),TEXT("Turn it to the right"),true,false,EKeys::Invalid},
        {TEXT("Throttle"),TEXT("Throttle"),TEXT("Press it down, then let go"),false,false,EKeys::Invalid},
        {TEXT("Brake"),TEXT("Brake"),TEXT("Press it down, then let go"),false,false,EKeys::Invalid},
        {TEXT("Clutch"),TEXT("Clutch"),TEXT("Press it down, then let go"),false,false,EKeys::Invalid},
        {TEXT("Handbrake"),TEXT("Handbrake"),TEXT("Pull or press it, then let go"),false,false,EKeys::Invalid},
        {TEXT("GearUp"),TEXT("Gear up"),TEXT("Press the paddle or button"),false,false,EKeys::E},
        {TEXT("GearDown"),TEXT("Gear down"),TEXT("Press the paddle or button"),false,false,EKeys::Q},
        {TEXT("Gate1"),TEXT("H shifter, gears 1 to 6 and R"),TEXT("Put the lever in 1"),false,false,EKeys::Invalid},
        {TEXT("Gate2"),TEXT(""),TEXT("Put the lever in 2"),false,false,EKeys::Invalid},
        {TEXT("Gate3"),TEXT(""),TEXT("Put the lever in 3"),false,false,EKeys::Invalid},
        {TEXT("Gate4"),TEXT(""),TEXT("Put the lever in 4"),false,false,EKeys::Invalid},
        {TEXT("Gate5"),TEXT(""),TEXT("Put the lever in 5"),false,false,EKeys::Invalid},
        {TEXT("Gate6"),TEXT(""),TEXT("Put the lever in 6"),false,false,EKeys::Invalid},
        {TEXT("GateR"),TEXT(""),TEXT("Put the lever in R"),false,false,EKeys::Invalid},
        {TEXT("CarView"),TEXT("Change view"),TEXT("Press a button"),false,false,EKeys::C},
        {TEXT("Ignition"),TEXT("Ignition"),TEXT("Press a button"),false,false,EKeys::I},
        {TEXT("Roll"),TEXT("Roll"),TEXT("Turn or lean it to the right"),true,true,EKeys::Invalid},
        {TEXT("Pitch"),TEXT("Pitch"),TEXT("Pull it back"),true,true,EKeys::Invalid},
        {TEXT("Rudder"),TEXT("Rudder"),TEXT("Push the right pedal or twist right"),true,true,EKeys::Invalid},
        {TEXT("Thrust"),TEXT("Thrust levers"),TEXT("Move from idle to full, then back"),false,true,EKeys::Invalid},
        {TEXT("JetBrake"),TEXT("Wheel brakes"),TEXT("Press it down, then let go"),false,true,EKeys::Invalid},
        {TEXT("TrimUp"),TEXT("Trim nose up"),TEXT("Press a button"),false,true,EKeys::Invalid},
        {TEXT("TrimDown"),TEXT("Trim nose down"),TEXT("Press a button"),false,true,EKeys::Invalid},
        {TEXT("Release"),TEXT("Autopilot off"),TEXT("Press a button"),false,true,EKeys::Invalid},
        {TEXT("Flaps"),TEXT("Next flap setting"),TEXT("Press a button"),false,true,EKeys::F},
        {TEXT("LandingGear"),TEXT("Landing gear"),TEXT("Press a button"),false,true,EKeys::G},
        {TEXT("Reverser"),TEXT("Reverse thrust"),TEXT("Press a button"),false,true,EKeys::V},
        {TEXT("SpeedBrake"),TEXT("Speed brake"),TEXT("Press a button"),false,true,EKeys::B},
        {TEXT("JetView"),TEXT("Change view"),TEXT("Press a button"),false,true,EKeys::C},
    };
    static_assert(UE_ARRAY_COUNT(ControlInfo)==int32(EControl::Count));
    const TCHAR* AxisNames[] = {TEXT("X axis"),TEXT("Y axis"),TEXT("Z axis"),TEXT("X rotation"),TEXT("Y rotation"),TEXT("Z rotation"),TEXT("Slider 1"),TEXT("Slider 2")};
}

FControllers& FControllers::Get()
{
    static FControllers Only;
    return Only;
}

const FControllers::FInfo& FControllers::Info(EControl Control) { return ControlInfo[int32(Control)]; }

bool FControllers::Read(const FBinding& B,float& Out) const
{
    Out = 0;
    if (B.Kind==FBinding::None) return false;
    for (const auto& D : Seen)
    {
        if (D.Model!=B.Device) continue;
        if (B.Kind==FBinding::Axis && B.Index<FDeviceState::Axes) Out = D.State.Axis[B.Index];
        else if (B.Index<FDeviceState::Buttons) Out = D.State.Button[B.Index] ? 1.f : 0.f;
        return true;
    }
    return false;
}

bool FControllers::Has(EControl Control) const
{
    float Raw;
    return Read(Bindings[int32(Control)],Raw);
}

float FControllers::Value(EControl Control) const
{
    const FBinding& B = Bindings[int32(Control)];
    float Raw;
    if (!Read(B,Raw)) return 0;
    if (B.Kind==FBinding::Button) return Raw;
    const float Along = (Raw-B.Rest)/(FMath::Abs(B.Full-B.Rest)<.05f ? 1.f : B.Full-B.Rest);
    if (Info(Control).Centred) return FMath::Clamp(Along,-1.f,1.f);
    // A pedal is hardly ever quite at its stops.
    return FMath::Clamp((Along-.02f)/.95f,0.f,1.f);
}

TOptional<int32> FControllers::Gate() const
{
    if (!Has(EControl::Gate1) || !Has(EControl::Gate2)) return {};
    for (int32 I=0; I<6; ++I) if (Value(EControl(int32(EControl::Gate1)+I))>.5f) return I+1;
    return Value(EControl::GateR)>.5f ? -1 : 0;
}

void FControllers::Ask(const TArray<EControl>& Wanted)
{
    Queue = Wanted;
    Used.Reset();
    Before.Reset();
}

void FControllers::Skip()
{
    if (Queue.Num()) Queue.RemoveAt(0);
    Before.Reset();
    if (Queue.IsEmpty()) Save();
}

void FControllers::Forget(EControl Control)
{
    Bindings[int32(Control)] = {};
    if (Control==EControl::Gate1) for (int32 I=int32(EControl::Gate1); I<=int32(EControl::GateR); ++I) Bindings[I] = {};
    Save();
}

void FControllers::Take(EControl Control,const FBinding& New)
{
    Bindings[int32(Control)] = New;
    if (New.Kind==FBinding::Axis) Used.Add(New);
    // One lever cannot do two things in the same vehicle.
    for (int32 I=0; I<int32(EControl::Count); ++I)
        if (auto& Other = Bindings[I]; I!=int32(Control) && Info(EControl(I)).Jet==Info(Control).Jet && Other.Kind==New.Kind && Other.Index==New.Index && Other.Device==New.Device) Other = {};
    Queue.RemoveAt(0);
    Before.Reset();
    Held[int32(Control)] = true;   // what has just been pressed to be chosen does nothing yet
    if (Queue.IsEmpty()) Save();
}

void FControllers::Listen(float Dt)
{
    if (Queue.IsEmpty()) return;
    const EControl Control = Queue[0];
    const bool Centred = Info(Control).Centred;
    if (Before.Num()!=Seen.Num())
    {
        Before = Seen;
        Watched = -1;
        return;
    }
    if (!Centred)
        for (int32 D=0; D<Seen.Num(); ++D)
            for (int32 I=0; I<FDeviceState::Buttons; ++I)
            {
                if (Seen[D].State.Button[I] && !Before[D].State.Button[I])
                {
                    FBinding B;
                    B.Device = Seen[D].Model; B.Kind = FBinding::Button; B.Index = I;
                    Take(Control,B);
                    return;
                }
                Before[D].State.Button[I] = Seen[D].State.Button[I];
            }
    if (Watched<0)
    {
        for (int32 D=0; D<Seen.Num(); ++D)
            for (int32 I=0; I<FDeviceState::Axes; ++I)
                if (const float Now = Seen[D].State.Axis[I], Was = Before[D].State.Axis[I]; FMath::Abs(Now-Was)>.3f &&
                    !Used.ContainsByPredicate([&](const FBinding& B) { return B.Device==Seen[D].Model && B.Index==I; }))
                {
                    Watched = D; WatchedAxis = I;
                    Lowest = FMath::Min(Now,Was); Highest = FMath::Max(Now,Was); Last = Now; Still = Waited = 0;
                    if (Centred)
                    {
                        FBinding B;
                        B.Device = Seen[D].Model; B.Kind = FBinding::Axis; B.Index = I; B.Rest = 0; B.Full = Now>Was ? 1.f : -1.f;
                        Take(Control,B);
                    }
                    return;
                }
        return;
    }
    // A pedal: from where it rests to where it was pressed. Some read the middle of their travel until they are first moved.
    const float Now = Seen[Watched].State.Axis[WatchedAxis], Was = Before[Watched].State.Axis[WatchedAxis];
    Still = FMath::Abs(Now-Last)<.015f ? Still+Dt : 0;
    Last = Now;
    Waited += Dt;
    Lowest = FMath::Min(Lowest,Now); Highest = FMath::Max(Highest,Now);
    const bool Unread = FMath::Abs(Was)<.03f && Highest-Lowest>1.1f;
    const float Farthest = Highest-Now>Now-Lowest ? Highest : Lowest;
    const bool Back = Unread ? Still>.7f && Waited>1 && FMath::Abs(Farthest-Now)>1.1f : FMath::Abs(Now-Was)<.15f && Still>.15f;
    if (!Back && !(Still>2.5f && !Unread)) return;
    FBinding B;
    B.Device = Seen[Watched].Model; B.Kind = FBinding::Axis; B.Index = WatchedAxis;
    B.Rest = Unread ? Now : Was;
    B.Full = Highest-B.Rest>B.Rest-Lowest ? Highest : Lowest;
    Take(Control,B);
}

FString FControllers::Describe(EControl Control) const
{
    if (Queue.Num() && (Queue[0]==Control || (Control==EControl::Gate1 && Queue[0]>EControl::Gate1 && Queue[0]<=EControl::GateR))) return Info(Queue[0]).Ask;
    const FBinding& B = Bindings[int32(Control)];
    if (B.Kind==FBinding::None) return TEXT("Not set");
    if (!Has(Control)) return TEXT("Not connected");
    if (Control==EControl::Gate1) { const auto G = Gate(); return !G ? FString(TEXT("Incomplete")) : *G<0 ? FString(TEXT("R")) : *G ? FString::FromInt(*G) : FString(TEXT("Neutral")); }
    const float Now = Value(Control);
    static const TCHAR* Ways[] = {TEXT("up"),TEXT("right"),TEXT("down"),TEXT("left")};
    if (B.Kind==FBinding::Button)
        return (B.Index<128 ? FString::Printf(TEXT("Button %d"),B.Index+1) : FString::Printf(TEXT("Hat %d, %s"),(B.Index-128)/4+1,
            Ways[(B.Index-128)%4]))+(Now>.5f ? TEXT("   pressed") : TEXT(""));
    return FString::Printf(TEXT("%s   %+.0f %%"),AxisNames[B.Index],Now*100);
}

FString FControllers::Names() const
{
    FString All;
    for (const auto& D : Seen) All += (All.IsEmpty() ? TEXT("") : TEXT(", "))+D.Name;
    return All.IsEmpty() ? FString(TEXT("None found")) : All;
}

void FControllers::Feel(bool Jet,const FForce& Wanted)
{
    const FBinding& B = Bindings[int32(Jet ? EControl::Roll : EControl::Steer)];
    FForce F = Wanted;
    if (FSimSettings::Get().ForceFlip) F.Push = -F.Push;
    if (Checking>0) F = {.28f,0,0};
    F.Push = FMath::Clamp(F.Push,-1.f,1.f);
    if (Pretend) Pretend->Force = F;
    FScopeLock Guard(&Lock);
    Pushed = B.Kind==FBinding::Axis ? B.Device : FGuid();
    PushedAxis = B.Index;
    Force = F;
    Fresh = FPlatformTime::Seconds();
}

void FControllers::Check()
{
    if (!Has(EControl::Steer)) { Checked = TEXT("No steering wheel set"); return; }
    CheckedFrom = Value(EControl::Steer);
    Checking = .35f;
    Checked = TEXT("Hands off...");
}

void FControllers::Update(UWorld& World)
{
    if (!Loaded) { Loaded = true; Load(); }
    auto* PC = World.GetFirstPlayerController();
    if (Pretend) Seen = {{Pretend->Model,TEXT("Pretend"),Pretend->State,true,true,true}};
    else
    {
        // Tests and recordings must not depend on what is plugged in.
        if (!Thread && !GIsAutomationTesting && !FApp::IsUnattended() && FApp::CanEverRender() && World.GetGameViewport() && World.GetGameViewport()->GetWindow().IsValid())
        {
            Window = World.GetGameViewport()->GetWindow()->GetNativeWindow()->GetOSWindowHandle();
            if (Window)
            {
                Thread = FRunnableThread::Create(this,TEXT("Controllers"),0,TPri_AboveNormal);
                FCoreDelegates::OnEnginePreExit.AddLambda([] { Get().Finish(); });
            }
        }
        FScopeLock Guard(&Lock);
        Seen = Shared;
    }
    const float Dt = float(FMath::Min(FApp::GetDeltaTime(),.1));
    // A wheel or stick needs no setting up to steer.
    for (const auto& D : Seen)
    {
        auto Give = [&](EControl Control,int32 Index,float Full)
        {
            if (auto& B = Bindings[int32(Control)]; B.Kind==FBinding::None) { B.Device = D.Model; B.Kind = FBinding::Axis; B.Index = Index; B.Rest = 0; B.Full = Full; }
        };
        if (Pretend) continue;
        if (D.Driving) Give(EControl::Steer,0,1);
        if (D.Flying) { Give(EControl::Roll,0,1); Give(EControl::Pitch,1,1); }
    }
    Listen(Dt);
    if (Checking>0)
    {
        Feel(false,{});
        Checking -= Dt;
        if (Checking<=0)
        {
            const float Went = Value(EControl::Steer)-CheckedFrom;
            Checked = FMath::Abs(Went)<.004f ? TEXT("The wheel did not move") : Went>0 ? TEXT("Direction is right") : TEXT("Direction turned round");
            FSimSettings::Get().ForceFlip = Went<-.004f;
            FSimSettings::Get().Save();
        }
    }
    // Buttons press the keys of the keyboard, so that they do whatever those do.
    if (!PC || !PC->PlayerInput) return;
    const bool Car = Cast<ASkyline>(PC->GetPawn())!=nullptr, Jet = Cast<AAirliner>(PC->GetPawn())!=nullptr;
    for (int32 I=0; I<int32(EControl::Count); ++I)
    {
        const auto& What = ControlInfo[I];
        if (!What.Press.IsValid()) continue;
        const bool Down = Value(EControl(I))>.5f;
        if (Down==Held[I]) continue;
        Held[I] = Down;
        if ((What.Jet ? !Jet : !Car) && Down) continue;
        PC->InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),What.Press,Down ? IE_Pressed : IE_Released,Down ? 1.f : 0.f,false,0));
    }
}

void FControllers::Load()
{
    if (GIsAutomationTesting) return;
    for (int32 I=0; I<int32(EControl::Count); ++I)
    {
        FString Line;
        if (!GConfig->GetString(ControlSection,ControlInfo[I].Key,Line,GGameUserSettingsIni)) continue;
        TArray<FString> Part;
        Line.ParseIntoArray(Part,TEXT(" "));
        FBinding B;
        if (Part.Num()!=5 || !FGuid::Parse(Part[0],B.Device)) continue;
        B.Kind = FCString::Atoi(*Part[1]); B.Index = FMath::Clamp(FCString::Atoi(*Part[2]),0,FDeviceState::Buttons-1);
        B.Rest = FCString::Atof(*Part[3]); B.Full = FCString::Atof(*Part[4]);
        if (B.Kind==FBinding::Axis) B.Index = FMath::Min(B.Index,FDeviceState::Axes-1);
        Bindings[I] = B;
    }
}

void FControllers::Save() const
{
    if (GIsAutomationTesting) return;
    for (int32 I=0; I<int32(EControl::Count); ++I)
    {
        const FBinding& B = Bindings[I];
        if (B.Kind==FBinding::None) GConfig->RemoveKey(ControlSection,ControlInfo[I].Key,GGameUserSettingsIni);
        else GConfig->SetString(ControlSection,ControlInfo[I].Key,*FString::Printf(TEXT("%s %d %d %.4f %.4f"),*B.Device.ToString(),B.Kind,B.Index,B.Rest,B.Full),GGameUserSettingsIni);
    }
    GConfig->Flush(false,GGameUserSettingsIni);
}

void FControllers::Look() { Again = true; }

void FControllers::Stop() { Halt = true; }

void FControllers::Finish()
{
    if (!Thread) return;
    Thread->Kill(true);
    delete Thread;
    Thread = nullptr;
}

#if PLATFORM_WINDOWS
namespace
{
    // One opened device with its motor.
    struct FDirectDevice
    {
        IDirectInputDevice8W* Device = nullptr;
        IDirectInputEffect* Push = nullptr;
        IDirectInputEffect* Damper = nullptr;
        IDirectInputEffect* Spring = nullptr;
        FGuid Model;
        FString Name;
        bool Driving = false, Flying = false, Motor = false, Tried = false;
        FDeviceState State;
        LONG SentPush = 0, SentDamper = 0, SentSpring = 0;

        void Close()
        {
            for (auto** Effect : {&Push,&Damper,&Spring}) if (*Effect) { (*Effect)->Stop(); (*Effect)->Release(); *Effect = nullptr; }
            if (Device) { Device->Unacquire(); Device->Release(); Device = nullptr; }
        }
        IDirectInputEffect* Make(const GUID& Kind,DWORD Size,void* Values,DWORD Axis)
        {
            LONG Direction = 1;
            DIEFFECT E = {};
            E.dwSize = sizeof(DIEFFECT);
            E.dwFlags = DIEFF_CARTESIAN | DIEFF_OBJECTOFFSETS;
            E.dwDuration = INFINITE;
            E.dwGain = DI_FFNOMINALMAX;
            E.dwTriggerButton = DIEB_NOTRIGGER;
            E.cAxes = 1;
            E.rgdwAxes = &Axis;
            E.rglDirection = &Direction;
            E.cbTypeSpecificParams = Size;
            E.lpvTypeSpecificParams = Values;
            IDirectInputEffect* Out = nullptr;
            if (FAILED(Device->CreateEffect(Kind,&E,&Out,nullptr))) return nullptr;
            Out->Start(1,0);
            return Out;
        }
        void Send(IDirectInputEffect* Effect,DWORD Size,void* Values)
        {
            if (!Effect) return;
            DIEFFECT E = {};
            E.dwSize = sizeof(DIEFFECT);
            E.cbTypeSpecificParams = Size;
            E.lpvTypeSpecificParams = Values;
            const HRESULT Said = Effect->SetParameters(&E,DIEP_TYPESPECIFICPARAMS);
            if (Said==DIERR_INPUTLOST || Said==DIERR_NOTEXCLUSIVEACQUIRED) { Device->Acquire(); Effect->Start(1,0); }
        }
        static DICONDITION Condition(LONG Strength)
        {
            DICONDITION C = {};
            C.lPositiveCoefficient = C.lNegativeCoefficient = Strength;
            C.dwPositiveSaturation = C.dwNegativeSaturation = DI_FFNOMINALMAX;
            return C;
        }
        void Force(const FControllers::FForce& F)
        {
            if (!Motor) return;
            if (!Tried)
            {
                Tried = true;
                DICONSTANTFORCE None = {};
                DICONDITION Free = Condition(0);
                Push = Make(GUID_ConstantForce,sizeof(None),&None,DIJOFS_X);
                Damper = Make(GUID_Damper,sizeof(Free),&Free,DIJOFS_X);
                Spring = Make(GUID_Spring,sizeof(Free),&Free,DIJOFS_X);
            }
            // The direction of a force here is where it comes from.
            if (const LONG Wanted = -FMath::RoundToInt32(F.Push*DI_FFNOMINALMAX); FMath::Abs(Wanted-SentPush)>=20 || (!Wanted && SentPush))
            {
                DICONSTANTFORCE Value = {Wanted};
                Send(Push,sizeof(Value),&Value);
                SentPush = Wanted;
            }
            if (const LONG Wanted = FMath::RoundToInt32(FMath::Clamp(F.Damping,0.f,1.f)*DI_FFNOMINALMAX); FMath::Abs(Wanted-SentDamper)>=100)
            {
                DICONDITION Value = Condition(Wanted);
                Send(Damper,sizeof(Value),&Value);
                SentDamper = Wanted;
            }
            if (const LONG Wanted = FMath::RoundToInt32(FMath::Clamp(F.Spring,0.f,1.f)*DI_FFNOMINALMAX); FMath::Abs(Wanted-SentSpring)>=100)
            {
                DICONDITION Value = Condition(Wanted);
                Send(Spring,sizeof(Value),&Value);
                SentSpring = Wanted;
            }
        }
        bool Poll()
        {
            DIJOYSTATE2 S = {};
            if (FAILED(Device->Poll())) { Device->Acquire(); Device->Poll(); }
            if (FAILED(Device->GetDeviceState(sizeof(S),&S))) return false;
            const LONG Raw[] = {S.lX,S.lY,S.lZ,S.lRx,S.lRy,S.lRz,S.rglSlider[0],S.rglSlider[1]};
            for (int32 I=0; I<FDeviceState::Axes; ++I) State.Axis[I] = FMath::Clamp(Raw[I]/10000.f,-1.f,1.f);
            for (int32 I=0; I<128; ++I) State.Button[I] = (S.rgbButtons[I] & 0x80)!=0;
            for (int32 I=0; I<4; ++I)
            {
                const bool Off = LOWORD(S.rgdwPOV[I])==0xFFFF;
                for (int32 K=0; K<4; ++K)
                {
                    const int32 Away = FMath::Abs((int32(S.rgdwPOV[I])-K*9000+54000)%36000-18000);
                    State.Button[128+I*4+K] = !Off && Away<=4500;
                }
            }
            return true;
        }
    };

    struct FDirectFound { GUID Instance; FGuid Model; FString Name; DWORD Kind; };
    BOOL CALLBACK FoundDevice(const DIDEVICEINSTANCEW* Item,void* Into)
    {
        static_assert(sizeof(GUID)==sizeof(FGuid));
        FDirectFound F{Item->guidInstance,{},Item->tszProductName,Item->dwDevType};
        FMemory::Memcpy(&F.Model,&Item->guidProduct,sizeof(FGuid));
        // Pads that speak the console protocol already work through the engine.
        const bool Pad = GET_DIDEVICE_TYPE(F.Kind)==DI8DEVTYPE_GAMEPAD && (F.Name.Contains(TEXT("xbox")) || F.Name.Contains(TEXT("Controller (")));
        if (!Pad) static_cast<TArray<FDirectFound>*>(Into)->Add(F);
        return DIENUM_CONTINUE;
    }
}
#endif

uint32 FControllers::Run()
{
#if PLATFORM_WINDOWS
    IDirectInput8W* Input = nullptr;
    if (FAILED(DirectInput8Create(GetModuleHandleW(nullptr),DIRECTINPUT_VERSION,IID_IDirectInput8W,reinterpret_cast<void**>(&Input),nullptr))) return 1;
    TArray<FDirectDevice> Devices;
    TArray<GUID> Known;
    Again = true;
    while (!Halt)
    {
        if (Again)
        {
            Again = false;
            TArray<FDirectFound> Found;
            Input->EnumDevices(DI8DEVCLASS_GAMECTRL,FoundDevice,&Found,DIEDFL_ATTACHEDONLY);
            for (int32 I=Devices.Num()-1; I>=0; --I)
                if (!Found.ContainsByPredicate([&](const FDirectFound& F) { return F.Instance==Known[I]; })) { Devices[I].Close(); Devices.RemoveAt(I); Known.RemoveAt(I); }
            for (const auto& F : Found)
            {
                if (Known.Contains(F.Instance)) continue;
                FDirectDevice D;
                if (FAILED(Input->CreateDevice(F.Instance,&D.Device,nullptr))) continue;
                D.Model = F.Model;
                D.Name = F.Name;
                const DWORD Kind = GET_DIDEVICE_TYPE(F.Kind);
                D.Driving = Kind==DI8DEVTYPE_DRIVING;
                D.Flying = Kind==DI8DEVTYPE_FLIGHT || Kind==DI8DEVTYPE_JOYSTICK;
                D.Device->SetDataFormat(&c_dfDIJoystick2);
                // The motors only listen to a single master.
                DIDEVCAPS Caps = {};
                Caps.dwSize = sizeof(Caps);
                D.Device->GetCapabilities(&Caps);
                D.Motor = (Caps.dwFlags & DIDC_FORCEFEEDBACK)!=0;
                if (!D.Motor || FAILED(D.Device->SetCooperativeLevel(HWND(Window),DISCL_EXCLUSIVE | DISCL_BACKGROUND)))
                {
                    D.Motor = false;
                    D.Device->SetCooperativeLevel(HWND(Window),DISCL_NONEXCLUSIVE | DISCL_BACKGROUND);
                }
                DIPROPRANGE Range = {};
                Range.diph.dwSize = sizeof(Range);
                Range.diph.dwHeaderSize = sizeof(DIPROPHEADER);
                Range.diph.dwHow = DIPH_DEVICE;
                Range.lMin = -10000; Range.lMax = 10000;
                D.Device->SetProperty(DIPROP_RANGE,&Range.diph);
                DIPROPDWORD Number = {};
                Number.diph.dwSize = sizeof(Number);
                Number.diph.dwHeaderSize = sizeof(DIPROPHEADER);
                Number.diph.dwHow = DIPH_DEVICE;
                D.Device->SetProperty(DIPROP_DEADZONE,&Number.diph);
                // The game centres the wheel itself.
                if (D.Motor) { Number.dwData = DIPROPAUTOCENTER_OFF; D.Device->SetProperty(DIPROP_AUTOCENTER,&Number.diph); }
                D.Device->Acquire();
                Devices.Add(MoveTemp(D));
                Known.Add(F.Instance);
                UE_LOG(LogTemp,Display,TEXT("Controller: %s%s"),*F.Name,Devices.Last().Motor ? TEXT(", with force") : TEXT(""));
            }
            UE_LOG(LogTemp,Display,TEXT("Controllers looked for, %d found"),Devices.Num());
        }
        TArray<FSeen> Now;
        for (auto& D : Devices)
        {
            if (!D.Poll()) { Again = true; continue; }
            Now.Add({D.Model,D.Name,D.State,D.Driving,D.Flying,D.Motor});
        }
        FForce Wanted;
        FGuid To;
        {
            FScopeLock Guard(&Lock);
            Shared = MoveTemp(Now);
            // A paused, hidden or stuck game lets go of the wheel.
            if (FPlatformTime::Seconds()-Fresh<.3 && GetForegroundWindow()==HWND(Window)) { Wanted = Force; To = Pushed; }
        }
        for (auto& D : Devices) D.Force(D.Model==To ? Wanted : FForce());
        FPlatformProcess::Sleep(Again ? .5f : Devices.Num() ? .003f : .1f);
    }
    for (auto& D : Devices) { D.Force(FForce()); D.Close(); }
    Input->Release();
#endif
    return 0;
}
