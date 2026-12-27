#pragma once

#include "CoreMinimal.h"
#include "Math/RandomStream.h"

// Two CFM56-7B engines heard from the cockpit, beside the aircraft or from the ground.
// Tones follow the real shafts: the fan turns 5175 times a minute at 100 % N1 with 24 blades, the core 14460 at 100 % N2.
class FTurbofanSynth
{
public:
    static constexpr double Rate = 48000;
    static constexpr float FanHz = 5175/60.f, CoreHz = 14460/60.f;
    static constexpr int32 Blades = 24, CoreBlades = 38;

    struct FInput
    {
        float N1[2] = {}, N2[2] = {};       // 0 to 1
        float Airspeed = 0;                 // 0 to 1 at 350 kt
        float Gain = 1, Cabin = 0;          // Cabin 1 on the flight deck
        float Behind = .5f;                 // 0 straight ahead of the intakes, 1 behind the exhausts
        float Distance = 50, Height = 5;    // metres
        float Reverse = 0;
    };

    FTurbofanSynth()
    {
        // One turn of a fan with supersonic tips: every blade sends a shock, no two alike.
        FRandomStream Dice(737);
        float At[Blades+1], Strength[Blades];
        for (int32 I=0; I<Blades; ++I) { At[I] = (I+Dice.FRandRange(-.16f,.16f))/Blades; Strength[I] = Dice.FRandRange(.35f,1.f); }
        At[Blades] = At[0]+1;
        double Mean = 0;
        for (int32 I=0; I<Turn; ++I)
        {
            float P = float(I)/Turn;
            if (P<At[0]) P += 1;
            int32 B = 0;
            while (B<Blades-1 && P>=At[B+1]) ++B;
            Shock[I] = Strength[B]*(1-2*(P-At[B])/(At[B+1]-At[B]));
            Mean += Shock[I]/Turn;
        }
        for (float& S : Shock) S -= float(Mean);
        Shock[Turn] = Shock[0];
        Line.SetNumZeroed(LineSize);
    }

    void Render(const FInput& In,float* Out,int32 Count)
    {
        const float Dt = 1/float(Rate);
        // Sound takes its time to arrive, which bends the note as an aircraft goes past.
        const float Wanted = FMath::Clamp(In.Distance,1.f,440.f)/343*float(Rate);
        if (!Ready || FMath::Abs(Wanted-Delay)>6000) Delay = Wanted;
        const float Slide = (Wanted-Delay)/Count;
        const float Bounce = FMath::Clamp(2*FMath::Max(In.Height,2.f)*1.8f/FMath::Max(In.Distance,8.f)/343*float(Rate),6.f,400.f);
        if (!Ready) { Echo = Bounce; Ready = true; }
        const float Front = 1.12f-.92f*In.Behind, Back = .14f+.92f*In.Behind;
        const float AirCut = Cut(16000/(1+In.Distance/260));
        for (int32 I=0; I<Count; ++I)
        {
            float Fan = 0, Jet = 0, Core = 0;
            if (I%32==0)
            {
                Flutter += (Noise()-Flutter)*.012f;
                Swell += (Noise()-Swell)*.0035f;
            }
            for (int32 E=0; E<2; ++E)
            {
                FShaft& S = Shaft[E];
                S.N1 += (In.N1[E]-S.N1)*.00006f;
                S.N2 += (In.N2[E]-S.N2)*.00006f;
                // The two never turn exactly alike, which gives the slow beat between them.
                const float Skew = E ? 1.0035f : 1.f;
                S.Fan = FMath::Frac(S.Fan+S.N1*FanHz*Skew*Dt);
                S.Core = FMath::Frac(S.Core+S.N2*CoreHz*Skew*Dt);
                const float N = S.N1, White = Noise();
                // Blade passing note and its overtones, unsteady in the turbulent intake air.
                S.Wave += (Noise()-S.Wave)*.0009f;
                const float Unsteady = 1+22*S.Wave;
                const float Whine = Sine(S.Fan*Blades)+.42f*Sine(S.Fan*Blades*2+.21f)+.16f*Sine(S.Fan*Blades*3+.4f);
                Fan += Whine*Unsteady*(.016f*FMath::Min(1.f,N*4)+.075f*N*N)*(1-.35f*Smooth(.85f,1.f,N));
                // Buzz-saw of the shocks at take-off power.
                const float P = S.Fan*Turn;
                const int32 K = FMath::Min(Turn-1,int32(P));
                const float Saw = FMath::Lerp(Shock[K],Shock[K+1],P-K);
                S.Saw += (Saw-S.Saw)*.33f;
                Fan += S.Saw*.62f*Smooth(.78f,.97f,N);
                // Intake hiss.
                S.HissLow += (White-S.HissLow)*.36f;
                S.HissBase += (S.HissLow-S.HissBase)*.12f;
                Fan += (S.HissLow-S.HissBase)*(.02f*FMath::Min(1.f,N*4)+.27f*N*N);
                // Compressor whistle and the hum of the core, most of what is left at idle.
                const float Lit = Smooth(.12f,.5f,S.N2);
                Core += Lit*(.030f*Sine(S.Core*CoreBlades)*(1-.6f*N)+.016f*Sine(S.Core*CoreBlades*.5f+.3f)
                    +.030f*Sine(S.Core)+.022f*Sine(S.Core*2+.1f));
                // Burning is a low rumble.
                Core += Lit*.55f*S.Burn.Band(Noise(),105+70*S.N2,.9f);
                // Jet mixing with the air: grows far faster than thrust, and deepens as it does.
                const float Power = FMath::Pow(FMath::Clamp(N,0.f,1.05f),3.2f);
                const float Low = S.Low.Band(White,70+85*N,.55f), Mid = S.Mid.Band(White,210+260*N,.5f), High = S.High.Band(White,760+700*N,.45f);
                float Roar = 1.55f*Low+1.0f*Mid+.13f*High;
                Roar *= 1+.35f*Flutter*9+.25f*Swell*14;
                Jet += Roar*(.03f*Lit+1.35f*Power)*(1+.55f*In.Reverse*(1+.5f*Sine(S.Fan*.17f)));
            }
            // Crackle: steep pressure peaks at high thrust.
            Jet += .18f*Jet*FMath::Min(2.f,FMath::Abs(Jet));
            float Sum = Front*(Fan+.6f*Core)+Back*Jet+.5f*Core;
            // Journey through the air, with the reflection off the ground a moment later.
            Line[Head] = Sum;
            Delay += Slide;
            Echo += (Bounce-Echo)*.00004f;
            const float Away = Tap(Delay)+.55f*Tap(Delay+Echo);
            Head = (Head+1)&(LineSize-1);
            Far1 += (Away-Far1)*AirCut; Far2 += (Far1-Far2)*AirCut;
            // The flight deck is ahead of the engines, behind thick glass, in its own rush of air.
            Wall1 += (Sum-Wall1)*.030f; Wall2 += (Wall1-Wall2)*.055f;
            const float Gale = In.Airspeed*In.Airspeed;
            const float Slip = Rush.Band(Noise(),420+500*In.Airspeed,.35f)*(1.1f*Gale)+Hiss.Band(Noise(),1900,.4f)*(.35f*Gale+.012f);
            const float Inside = .85f*Wall2+.10f*Wall1+Slip;
            const float Outside = Far2+Slip*.25f*FMath::Clamp(1-In.Distance/120,0.f,1.f);
            Room += (In.Cabin-Room)*.0006f;
            Level += (In.Gain-Level)*.0004f;
            const float X = Level*.55f*FMath::Lerp(Outside,Inside,Room);
            Out[I] = X/FMath::Sqrt(1+X*X);
        }
    }

private:
    static constexpr int32 Turn = 2048, LineSize = 1<<16;
    struct FBand
    {
        float L = 0, B = 0;
        float Band(float X,float Hz,float Q)
        {
            const float F = UE_TWO_PI*Hz/float(Rate);
            L += F*B;
            const float H = X-L-B/Q;
            B += F*H;
            return B/Q;
        }
    };
    struct FShaft { float N1 = 0, N2 = 0, Fan = 0, Core = 0, Wave = 0, Saw = 0, HissLow = 0, HissBase = 0; FBand Burn, Low, Mid, High; };
    FShaft Shaft[2];
    float Shock[Turn+1];
    TArray<float> Line;
    int32 Head = 0;
    uint32 Seed = 0x2F6E2B1;
    bool Ready = false;
    FBand Rush, Hiss;
    float Delay = 0, Echo = 0, Flutter = 0, Swell = 0, Far1 = 0, Far2 = 0, Wall1 = 0, Wall2 = 0, Room = 0, Level = 0;

    float Noise()
    {
        Seed ^= Seed<<13; Seed ^= Seed>>17; Seed ^= Seed<<5;
        return int32(Seed)*4.6566129e-10f;
    }
    static float Sine(float Turns) { return FMath::Sin(UE_TWO_PI*FMath::Frac(Turns)); }
    static float Smooth(float A,float B,float X) { X = FMath::Clamp((X-A)/(B-A),0.f,1.f); return X*X*(3-2*X); }
    static float Cut(float Hz) { return 1-FMath::Exp(-UE_TWO_PI*Hz/float(Rate)); }
    float Tap(float Back) const
    {
        const float P = float(Head)-Back+LineSize;
        const int32 K = int32(P);
        return FMath::Lerp(Line[K&(LineSize-1)],Line[(K+1)&(LineSize-1)],P-K);
    }
};
