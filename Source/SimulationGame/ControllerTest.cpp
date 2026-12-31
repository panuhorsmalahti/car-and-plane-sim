#if WITH_DEV_AUTOMATION_TESTS
#include "Controllers.h"
#include "Airliner.h"
#include "R34Suspension.h"
#include "SimSettings.h"
#include "Skyline.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"

// A wheel, pedals and a shifter made of numbers, in the car of ?Drive; a yoke in the aircraft of ?Fly?Depart.
class FControllerSequence : public IAutomationLatentCommand
{
public:
    explicit FControllerSequence(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual ~FControllerSequence() override
    {
        
        FControllers::Get().Pretend = nullptr;
        for (auto& B : FControllers::Get().Bindings) B = {};
    }
    virtual bool Update() override
    {
        UWorld* World = GEngine->GetWorldContexts()[0].World();
        for (const auto& C : GEngine->GetWorldContexts()) if (C.WorldType==EWorldType::Game) World = C.World();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        auto* Car = PC ? Cast<ASkyline>(PC->GetPawn()) : nullptr;
        auto* Jet = PC ? Cast<AAirliner>(PC->GetPawn()) : nullptr;
        const double Now = World ? World->GetTimeSeconds() : 0;
        if ((!Car && !Jet) || Now<4) { if (FPlatformTime::Seconds()-Born<120) return false; Test.AddError(TEXT("Launch Entry?Drive or ?Fly?Depart")); return true; }
        return Car ? Drive(*Car,Now) : Fly(*Jet,Now);
    }

private:
    FControllers& Desk = FControllers::Get();
    FAutomationTestBase& Test;
    FControllers::FPretend Made{FGuid(1,2,3,4)};
    double Born = FPlatformTime::Seconds(), Since = 0;
    int32 Step = 0, Frames = 0;
    double Whirl = 0;
    float Centre = 0, Bend = 0, Fast = 0, Kept[4] = {};
    float& Axis(int32 I) { return Made.State.Axis[I]; }
    void Next(double Now) { ++Step; Since = Now; Frames = 0; }

    void Bind(EControl Control,int32 Index,float Rest,float Full,int32 Kind=FBinding::Axis)
    {
        auto& B = Desk.Bindings[int32(Control)];
        B.Device = Made.Model; B.Kind = Kind; B.Index = Index; B.Rest = Rest; B.Full = Full;
    }

    // What the settings menu does when it asks for a pedal that reads nothing until it is moved, and rests at the top.
    bool Teach(double Now)
    {
        // Sixtieths of a second, whatever the frame rate.
        const bool First = Frames==0;
        if (First) Since = Now;
        Frames = 1+int32((Now-Since)*60);
        if (First) { Desk.Pretend = &Made; Desk.Ask({EControl::Steer,EControl::Throttle,EControl::Brake,EControl::GearUp,EControl::Clutch}); return false; }
        Axis(0) = Frames>8 && Frames<14 ? .5f : 0;
        const float T = float(Frames-20)/60;
        if (T>0 && T<3) Axis(1) = T<.8f ? 1-2.4f*T : T<1.2f ? -1 : FMath::Min(1.f,-1+3*(T-1.2f));
        const float U = float(Frames-210)/60;
        if (U>0 && U<3) Axis(5) = U<.8f ? 1-2.4f*U : U<1.2f ? -1 : FMath::Min(1.f,-1+3*(U-1.2f));
        Made.State.Button[4] = Frames>400 && Frames<406;
        const float V = float(Frames-420)/60;
        if (V>0 && V<3) Axis(6) = V<.8f ? 1-2.4f*V : V<1.2f ? -1 : FMath::Min(1.f,-1+3*(V-1.2f));
        if (Frames<640) return false;
        auto Is = [&](const TCHAR* What,EControl C,int32 Kind,int32 Index,float Rest,float Full)
        {
            const auto& B = Desk.Bindings[int32(C)];
            Test.TestTrue(FString::Printf(TEXT("%s is learnt (kind %d, %d, %.2f to %.2f)"),What,B.Kind,B.Index,B.Rest,B.Full),
                B.Kind==Kind && B.Index==Index && (Kind==FBinding::Button || (FMath::Abs(B.Rest-Rest)<.1f && FMath::Abs(B.Full-Full)<.1f)));
        };
        Is(TEXT("Steering"),EControl::Steer,FBinding::Axis,0,0,1);
        Is(TEXT("Throttle"),EControl::Throttle,FBinding::Axis,1,1,-1);
        Is(TEXT("Brake"),EControl::Brake,FBinding::Axis,5,1,-1);
        Is(TEXT("The paddle"),EControl::GearUp,FBinding::Button,4,0,1);
        Is(TEXT("Clutch"),EControl::Clutch,FBinding::Axis,6,1,-1);
        Test.TestFalse(TEXT("Nothing more is asked"),Desk.Asking());
        Test.TestTrue(TEXT("Pedals at rest do nothing"),Desk.Value(EControl::Throttle)==0 && Desk.Value(EControl::Brake)==0);
        Desk.Bindings[int32(EControl::Clutch)] = {};
        Next(Now);
        return false;
    }

    bool Drive(ASkyline& Car,double Now)
    {
        const UWorld* World = Car.GetWorld();
        const double T = Now-Since;
        const float Speed = Car.Drive->GetForwardSpeed()*.036f;
        const auto* Movement = CastChecked<UR34Movement>(Car.Drive);
        if (Step==0) return Teach(Now);
        ++Frames;
        switch (Step)
        {
        case 1:
            // Standing still, the road wheels follow the rim degree for degree.
            FSimSettings::Get().WheelTurn = 900;
            Axis(0) = .5f;
            if (T<1) return false;
            Test.TestTrue(FString::Printf(TEXT("225 degrees at the rim turn the road wheels %.1f and %.1f degrees"),Car.Drive->Wheels[0]->GetSteerAngle(),Car.Drive->Wheels[1]->GetSteerAngle()),
                FMath::Abs((Car.Drive->Wheels[0]->GetSteerAngle()+Car.Drive->Wheels[1]->GetSteerAngle())/2-225/14.5f)<1.6f);
            Axis(0) = 0; Axis(1) = -1;
            Next(Now);
            return false;
        case 2:
            // The paddle presses the key; it must not repeat while held.
            if (Speed>32 && Fast<=0) Fast = float(Now);
            Made.State.Button[4] = Fast>0 && Now-Fast<.5;
            if (T>12) { Test.AddError(TEXT("It never got going")); return true; }
            if (Speed<62) return false;
            Test.TestTrue(FString::Printf(TEXT("One pull is one gear (%d)"),Car.SelectedGear()),Car.SelectedGear()==2);
            Axis(1) = .1f;
            Next(Now);
            return false;
        case 3:
            Centre = FMath::Max(Centre,FMath::Abs(Made.Force.Push));
            if (T<.6) return false;
            Centre = 0;
            Next(Now);
            return false;
        case 4:
            Centre += Made.Force.Push;
            if (T<.8) return false;
            Centre /= Frames;
            Axis(0) = .11f;
            Next(Now);
            return false;
        case 5:
            if (T>.7) { Bend += Made.Force.Push; Kept[0] += Movement->TireState(0).SlipAngle; Kept[1] += 1; }
            if (T<1.6) return false;
            Bend /= Kept[1]; Kept[0] /= Kept[1];
            Test.AddInfo(FString::Printf(TEXT("At %.0f km/h the rim pushes %+.2f straight on and %+.2f at 50 degrees to the right, front slip %.1f degrees"),Speed,Centre,Bend,Kept[0]));
            Test.TestTrue(TEXT("Straight on the wheel is quiet"),FMath::Abs(Centre)<.06f);
            Test.TestTrue(TEXT("In a bend it pulls back to the middle"),Bend<-.12f && Bend>-.98f);
            Next(Now);
            Whirl = 0;
            return false;
        case 6:
        {
            // Let go: a rim of ordinary weight on an ordinary motor swings back and settles instead of shaking.
            const double Dt = World->GetDeltaSeconds();
            for (int32 I=0; I<8; ++I)
            {
                Whirl += (6*Made.Force.Push-(.12+.8*Made.Force.Damping)*Whirl)/.045*Dt/8;
                Axis(0) = FMath::Clamp(Axis(0)+float(FMath::RadiansToDegrees(Whirl)/450*Dt/8),-1.f,1.f);
            }
            if (T>1.8) Fast = FMath::Max(Fast,FMath::Abs(Axis(0)*450));
            else Fast = 0;
            if (T<3) return false;
            Test.TestTrue(FString::Printf(TEXT("Let go, the rim comes back and rests (%.1f degrees)"),Fast),Fast<6);
            // Far too much lock: the tyres slide, their trail is gone and the rim goes light.
            Axis(0) = .62f;
            Kept[1] = Kept[2] = Kept[3] = 0;
            Next(Now);
            return false;
        }
        case 7:
            if (T>.35) { Kept[2] += Movement->RackTorque(); Kept[3] += FMath::Abs(Movement->TireState(1).SlipAngle); Kept[1] += 1; }
            if (T<.9) return false;
            Test.AddInfo(FString::Printf(TEXT("Sliding at %.0f degrees of slip the rack has %.0f N m"),Kept[3]/Kept[1],Kept[2]/Kept[1]));
            Axis(0) = 0; Axis(1) = 1; Axis(5) = -1;
            Next(Now);
            return false;
        case 8:
            if (Speed>1 && T<6) return false;
            Test.TestTrue(TEXT("The brake pedal stops it"),Speed<=1);
            // The H shifter with a clutch pedal, standing still.
            for (int32 I=0; I<6; ++I) Bind(EControl(int32(EControl::Gate1)+I),20+I,0,1,FBinding::Button);
            Bind(EControl::GateR,26,0,1,FBinding::Button);
            Bind(EControl::Clutch,6,1,-1);
            Axis(5) = 1; Axis(6) = -1;
            Next(Now);
            return false;
        case 9:
            if (T>.3) { Made.State.Button[20] = false; Made.State.Button[26] = true; }
            if (T<.6) return false;
            Test.TestTrue(TEXT("The pedal opens the clutch"),Car.IsClutchHeld() && Car.Drive->GetCurrentGear()==0);
            Axis(6) = 1;
            Next(Now);
            return false;
        case 10:
            if (T<1) return false;
            Test.TestTrue(FString::Printf(TEXT("The lever in R gives reverse (%d)"),Car.Drive->GetCurrentGear()),Car.Drive->GetCurrentGear()==-1);
            Made.State.Button[26] = false;
            Next(Now);
            return false;
        case 11:
            if (T<.6) return false;
            Test.TestTrue(TEXT("Out of gear is neutral"),Car.Drive->GetTargetGear()==0);
            // The ends of the rack: turned past them, the motor pushes back.
            FSimSettings::Get().WheelTurn = 1080;
            Axis(0) = -.95f;
            Next(Now);
            return false;
        default:
            if (T<.5) return false;
            Test.TestTrue(FString::Printf(TEXT("The end of the rack is felt (%+.2f)"),Made.Force.Push),Made.Force.Push>.9f);
            FSimSettings::Get().WheelTurn = 900;
            return true;
        }
    }

    bool Fly(AAirliner& Jet,double Now)
    {
        const auto& S = Jet.State;
        if (Step==0)
        {
            Desk.Pretend = &Made;
            Bind(EControl::Roll,0,0,1); Bind(EControl::Pitch,1,0,1); Bind(EControl::Rudder,5,0,1); Bind(EControl::Thrust,6,1,-1);
            Bind(EControl::TrimUp,1,0,1,FBinding::Button);
            Axis(6) = 1;
            if (++Frames<10) return false;
            Axis(6) = -1;
            Next(Now);
        }
        const double T = Now-Since;
        ++Frames;
        switch (Step)
        {
        case 1:
            if (T>90) { Test.AddError(TEXT("It never took off")); return true; }
            // Held straight with the pedals, rotated with the yoke.
            Axis(5) = float(FMath::Clamp(-(S.east-Jet.Base().East)*.05-FRotator::NormalizeAxis(S.heading-Jet.Base().Track)*.2,-1.,1.));
            Axis(1) = S.knots>140 ? S.pitch<9 ? .55f : .1f : 0;
            if (S.aboveGround<60) return false;
            Test.TestTrue(TEXT("The thrust lever gave full power"),Jet.Controls.throttle>.97);
            Test.TestTrue(TEXT("It took off with the yoke"),S.climbFpm>300);
            Axis(5) = Axis(1) = 0;
            Next(Now);
            return false;
        case 2:
            // Hands off: it stays where it was pointed.
            if (T<1) { Kept[0] = float(S.pitch); return false; }
            if (T<9) return false;
            Test.TestTrue(FString::Printf(TEXT("Let go, the nose stays where it was (%.1f, then %.1f)"),Kept[0],S.pitch),FMath::Abs(S.pitch-Kept[0])<2.5 && FMath::Abs(S.bank)<4);
            Axis(0) = .45f;
            Next(Now);
            return false;
        case 3:
            if (S.bank<22 && T<8) return false;
            Test.TestTrue(FString::Printf(TEXT("The yoke banks it (%.0f degrees after %.1f s)"),S.bank,T),S.bank>=22 && T>1);
            Axis(0) = 0;
            Next(Now);
            return false;
        case 4:
            if (T<5) return false;
            Test.TestTrue(FString::Printf(TEXT("The bank stays (%.0f)"),S.bank),S.bank>15 && S.bank<36);
            Jet.Guidance.Select(TEXT("CMD A"),0,S,Jet.Computer);
            Next(Now);
            return false;
        case 5:
            Axis(0) = T>2 ? -.2f : 0;
            if (T<4) return false;
            Test.TestTrue(TEXT("A touch leaves the autopilot in"),Jet.Guidance.Engaged());
            Axis(0) = -.9f;
            Next(Now);
            return false;
        default:
            if (T<1) return false;
            Test.TestFalse(TEXT("A firm pull takes it out"),Jet.Guidance.Engaged());
            Test.TestTrue(FString::Printf(TEXT("The column is stiff in the air (%.2f)"),Made.Force.Spring),Made.Force.Spring>.2f);
            return true;
        }
    }
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FControllerTest,"Simulation.Controls.Devices",EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FControllerTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FControllerSequence(*this));
    return true;
}
#endif
