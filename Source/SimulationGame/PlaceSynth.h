#pragma once
#include "SynthParts.h"

// Sounds that belong to a spot in the landscape: water lapping at a shore, and an apron at work.
struct FPlaceSynth
{
    enum EKind { Shore, Apron };
    struct FInput
    {
        int Kind = Shore;
        float Wind = 2;                 // m/s; the lake answers it
        float Shut = 0, Gain = 0, Distance = 10;
    };
    FPlaceSynth()
    {
        Clank.Tune({{640,.09f,.7f},{1130,.07f,1.f},{1870,.05f,.7f},{2960,.03f,.5f},{240,.10f,.6f}});
    }
    void Reseed(uint32_t Seed) { Dice.Seed = Seed|1; }
    void Render(const FInput& In,float* Out,int Count)
    {
        using namespace Synth;
        if (In.Gain<1e-4f && Level<1e-4f) { std::fill(Out,Out+Count,0.f); return; }
        for (int I=0; I<Count; ++I)
        {
            Level += (In.Gain-Level)*.0003f;
            Shut += (In.Shut-Shut)*.001f;
            float S = In.Kind==Apron ? Work() : Lap(In.Wind);
            S = Haze.Run(S,16000/(1+In.Distance/45));
            S += (D2.Run(D1.Run(S,600),600)*.6f-S)*Shut;
            Out[I] = .9f*Limit(S*Level);
        }
    }
private:
    // Small waves arrive a few at a time, break over the stones and run back, with air caught under them.
    float Lap(float Wind)
    {
        using namespace Synth;
        const float Sea = std::clamp(.35f+Wind/9,.35f,1.5f);
        float Wash = 0, Pour = 0;
        for (auto& W : Waves)
        {
            if ((W.T += 1/Rate)>W.Long)
            {
                W.T = -Dice.Range(.1f,2.2f)/Sea; W.Long = Dice.Range(1.1f,2.4f); W.Big = Dice.Range(.35f,1.f);
            }
            if (W.T<0) continue;
            const float U = W.T/W.Long, Hit = U<.18f ? Smooth(0,.18f,U) : std::exp(-(U-.18f)*5.5f);
            Wash += W.Big*Hit; Pour += W.Big*Smooth(.15f,.45f,U)*(1-Smooth(.5f,1.f,U));
        }
        const float N = Dice.Next(), N2 = Dice.Next();
        Slosh += (Dice.Next()-Slosh)*.003f;
        const float Rough = std::max(.2f,1+7*Slosh);
        float S = Wash*Rough*(A.Run(N,420,.9f)*.20f+B.Run(N,1100,1.2f)*.11f+C.Run(N2,2900,1.3f)*.045f)+Pour*(E.Run(N2,1700,1.1f)*.045f+F.Run(N,4600,1.3f)*.018f);
        // Each bubble rings at the pitch its size gives it and rises as it comes up.
        if (Dice.Unit()<(1.5f+26*Wash)/Rate)
            for (auto& Q : Bubbles) if (Q.Loud<1e-3f) { Q.Loud = Dice.Range(.25f,1.f)*(.3f+Wash); Q.Hz = 380+1300*Dice.Unit()*Dice.Unit(); Q.Fade = std::exp(-Q.Hz*.075f/Rate); Q.Phase = 0; break; }
        for (auto& Q : Bubbles) if (Q.Loud>=1e-3f) { S += Q.Loud*Sine(Turn(Q.Phase,Q.Hz))*.045f; Q.Loud *= Q.Fade; Q.Hz *= 1.000012f; }
        return S*Sea*1.7f;
    }
    // Ground power and an idling auxiliary unit, a truck backing up now and then, and somebody dropping something.
    float Work()
    {
        using namespace Synth;
        const float N = Dice.Next(), N2 = Dice.Next();
        Slosh += (Dice.Next()-Slosh)*.0002f;
        const float Hum = .5f*Sine(Turn(P1,100))+.35f*Sine(Turn(P2,400))+.16f*Sine(Turn(P3,1200))+.10f*Sine(Turn(P4,3180+60*Slosh));
        float S = Hum*.028f+(A.Run(N,230,1.f)*.10f+B.Run(N2,900,1.1f)*.06f+C.Run(N,3200,1.3f)*.030f)*(1+6*Slosh);
        if ((Wait -= 1/Rate)<0) { Wait = Dice.Range(16.f,46.f); Beeps = Dice.Range(4.f,9.f); }
        if (Beeps>0)
        {
            Beeps -= 1/Rate;
            const float On = std::fmod(Beeps,1.f)>.5f ? 1.f : 0.f;
            Beep += (On-Beep)*.004f;
            const float T = Sine(Turn(P5,1245));
            S += Beep*(T+.3f*T*T*T)*.045f;
        }
        else Beep *= .99f;
        if (Dice.Unit()<.09f/Rate) { Blows.Add(0,0,Dice.Range(.2f,1.f),.5f); Blows.Add(0,Dice.Range(.08f,.22f),.35f,.7f); }
        Blows.Step(Dice);
        return S+Clank.Run(Blows.Push[0])*.10f;
    }
    Synth::FNoise Dice{0x5AFE1A4Eu};
    struct FWave { float T = 0, Long = 0, Big = 1; } Waves[3];
    struct FBubble { float Loud = 0, Hz = 500, Fade = .999f, Phase = 0; } Bubbles[8];
    Synth::FBand A, B, C, E, F;
    Synth::FSoft Haze, D1, D2;
    Synth::TBody<5> Clank;
    Synth::TBlows<6,1> Blows;
    float Level = 0, Shut = 0, Slosh = 0, Wait = 7, Beeps = 0, Beep = 0, P1 = 0, P2 = 0, P3 = 0, P4 = 0, P5 = 0;
};
