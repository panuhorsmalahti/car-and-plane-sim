#include "CameraFeel.h"
#include "SimSettings.h"
#include "GameFramework/PlayerController.h"

void FCameraFeel::Reset()
{
    Last = Pull = Lean = Sway = Offset = FVector::ZeroVector;
    Turn = FRotator::ZeroRotator;
    Into = 0;
    Widen = Shake = Thump = Tap = Low = High = 0;
    Fresh = true;
}

void FCameraFeel::Advance(const FMotion& Motion,float Dt)
{
    if (Dt<=0) return;
    Dt = FMath::Min(Dt,.1f);
    const auto& Wanted = FSimSettings::Get();
    const double Speed = Motion.Velocity.Size();
    // Being set down somewhere else is not acceleration.
    FVector Push = Fresh ? FVector::ZeroVector : (Motion.Velocity-Last)/Dt;
    if (Push.Size()>400) Push = FVector::ZeroVector;
    Last = Motion.Velocity;
    Fresh = false;
    // Velocity is measured in axes that turn with the vehicle.
    Push.Y += Motion.Velocity.X*FMath::DegreesToRadians(Motion.TurnRate);
    Pull += (Push.GetClampedToMaxSize(25)-Pull)*FMath::Min(1.f,Dt*9);

    // A head on a neck: pushed the other way, held by a damped spring. Four steps keep it steady at low frame rates.
    const FVector Hang(-.22*Pull.X,-.26*Pull.Y,-.16*Pull.Z);
    for (int32 I=0; I<4; ++I)
    {
        const double H = Dt/4;
        Sway += ((Hang-Lean)*110-Sway*15)*H;
        Lean += Sway*H;
    }
    Lean = Lean.GetClampedToMaxSize(6);

    // Eyes go where the road goes.
    const double Curve = Speed>2 ? FMath::Clamp(Motion.TurnRate*(Motion.Inside ? .42 : .26),-17.,17.) : 0;
    Into = FMath::FInterpTo(Into,Curve,double(Dt),3.2);

    // Shaking: smooth noise, its strength squared so that small knocks stay small.
    Shake = FMath::Max(0.f,Shake-Dt*(1.1f+Shake*1.6f));
    Clock += Dt;
    const float Rough = FMath::Clamp(Motion.Rough,0.f,1.f);
    const double Hard = (FMath::Square(double(Shake))+Rough*.045)*Wanted.ViewShake;
    auto Noise = [this](double Rate,double Seed) { return double(FMath::PerlinNoise1D(float(FMath::Fmod(Clock*Rate,4096.)+Seed))); };
    const FVector Tremble(Noise(17,3.1),Noise(19,71.7),Noise(23,151.3)*1.4);

    const double Scale = Motion.Inside ? 1 : Motion.Behind ? 5 : .4;
    Offset = Lean*Wanted.ViewShake*Scale*(Motion.Inside ? .8 : 1.)+Tremble*Hard*(Motion.Inside ? 5 : 22);
    Turn = FRotator(Lean.X*.10*Wanted.ViewShake+Noise(15,9.7)*Hard*3.2,Into*Wanted.ViewTurn+Noise(13,37.3)*Hard*2.4,
        (Motion.Inside ? Lean.Y*.22 : -Into*.10*Wanted.ViewTurn)*Wanted.ViewShake+Noise(11,97.9)*Hard*3.6);
    // The view opens with speed: nothing in town, all of it near 230 km/h.
    const double Fast = FMath::SmoothStep(12.,64.,Speed);
    Widen = FMath::FInterpTo(Widen,float(Fast*(Motion.Inside ? 6 : 15)*Wanted.ViewSpeed),Dt,2.5f);

    Thump = FMath::Max(0.f,Thump-Dt*3.4f);
    Tap = FMath::Max(0.f,Tap-Dt*7.f);
    Low = FMath::Clamp(Thump*1.1f+Rough*.22f+Motion.Slide*.12f,0.f,1.f);
    High = FMath::Clamp(Motion.Slide*.55f+Tap+Rough*.16f+Thump*.4f,0.f,1.f);
}

void FCameraFeel::Rumble(APlayerController* PC,bool On)
{
    if (!PC || !PC->IsLocalController()) return;
    const float Strength = On ? FSimSettings::Get().Rumble : 0.f;
    const float Wanted[2] = {Low*Strength,High*Strength};
    for (int32 I=0; I<2; ++I)
    {
        const bool Heavy = I==0;
        if (Wanted[I]>.02f)
            // Runs out by itself soon after the last frame that asked for it.
            Motors[I] = PC->PlayDynamicForceFeedback(Wanted[I],.12f,Heavy,!Heavy,Heavy,!Heavy,
                Motors[I] ? EDynamicForceFeedbackAction::Update : EDynamicForceFeedbackAction::Start,Motors[I]);
        else if (Motors[I])
        {
            PC->PlayDynamicForceFeedback(0,0,Heavy,!Heavy,Heavy,!Heavy,EDynamicForceFeedbackAction::Stop,Motors[I]);
            Motors[I] = 0;
        }
    }
}
