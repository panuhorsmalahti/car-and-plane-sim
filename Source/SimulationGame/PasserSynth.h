#pragma once
#include "SynthParts.h"

// An ordinary car or van going by: four cylinders through a quiet exhaust, tyres on the road and water thrown up.
// Above about 40 km/h the tyres are louder than the engine.
struct FPasserSynth
{
    struct FInput
    {
        float Speed = 0;            // m/s
        float Load = .3f;           // 1 pulling away
        float Wet = 0, Shut = 0;    // water on the road; the listener is behind glass
        float Distance = 30, Gain = 0;
        float Kind = 0;             // 0..1, tells cars apart
        bool Van = false;
    };
    void Render(const FInput& In,float* Out,int Count)
    {
        if (In.Gain<1e-4f && Level<1e-4f) { std::fill(Out,Out+Count,0.f); return; }
        const float V = std::max(0.f,In.Speed);
        // Five gears: revs climb to about 2600 and fall back.
        static constexpr float PerRev[5] = {2.0f,3.7f,5.5f,7.6f,9.6f};
        int Gear = 0;
        while (Gear<4 && V/PerRev[Gear]*1000/60*3.6f>38+8*In.Load+3*Gear) ++Gear;
        const float Idle = 780+110*In.Kind;
        const float RevsTo = std::max(Idle,V*3.6f/(PerRev[Gear]*3.6f)*1000*.9f);
        const float Rolling = std::pow(V/22,1.6f), Splash = Synth::Smooth(.05f,.7f,In.Wet)*std::pow(V/20,1.4f);
        for (int I=0; I<Count; ++I)
        {
            Level += (In.Gain-Level)*.0006f;
            Shut += (In.Shut-Shut)*.001f;
            Revs += (RevsTo-Revs)*.00011f;
            Load += (In.Load-Load)*.0002f;
            Road += (Rolling-Road)*.0003f;
            Spray += (Splash-Spray)*.0003f;
            const float W1 = Dice.Next(), W2 = Dice.Next();
            Drift += (Dice.Next()-Drift)*.0004f;
            Patch += (Dice.Next()-Patch)*.0003f;
            // A pulse for each cylinder, none quite like the last.
            const float Before = Fire;
            Synth::Turn(Fire,Revs/30*(1+.6f*Drift));
            if (Fire<Before) { Cylinder = (Cylinder+1)&3; Kick = (1+.14f*Dice.Next())*(Cylinder&1 ? .86f : 1.f); }
            const float Wide = .30f+.12f*Load;
            float Gas = Fire<Wide ? std::pow(std::sin(3.14159265f*Fire/Wide),1.6f)*Kick : 0.f;
            Mean += (Gas-Mean)*.0011f;
            Gas = (Gas-Mean)*(.30f+.85f*Load);
            const float Pipe = E1.Run(Gas,(In.Van ? 74 : 96)+10*In.Kind,.7f)*1.1f+E2.Run(Gas,235+50*In.Kind,.8f)*.8f+E3.Run(Gas+W1*Gas*.6f,620,1.f)*.35f;
            // Diesel vans knock.
            const float Block = E4.Run((W2*.5f+.5f)*Gas,1900,.9f)*(In.Van ? .55f : .16f)+W1*.006f;
            const float Coarse = std::max(.4f,1+15*Patch);
            const float Tyre = R1.Run(W1,330,1.1f)*.7f+R2.Run(W1,860+90*In.Kind,.9f)*1.2f+R3.Run(W2,1800,1.1f)*.5f+R4.Run(W2,4300,1.3f)*.08f;
            const float Water = M4.Run(S1.Run(W2,2700,1.2f)*1.1f+S2.Run(W1,5200,1.2f)*.7f,6500);
            float S = (Pipe+Block)*.27f+Road*M3.Run(Tyre,2600)*Coarse*.55f+Spray*Water*.42f;
            S = Away.Run(S,In.Distance,2.f/Count);
            const float Dull = M2.Run(M1.Run(S,700),700);
            S += (Dull*.85f+S*.03f-S)*Shut;
            Out[I] = .9f*Synth::Limit(S*Level);
        }
    }
private:
    Synth::FNoise Dice{0x77A11CE5u};
    Synth::FBand E1, E2, E3, E4, R1, R2, R3, R4, S1, S2;
    Synth::FSoft M1, M2, M3, M4;
    Synth::FPath Away;
    int Cylinder = 0;
    float Level = 0, Shut = 0, Revs = 800, Load = 0, Road = 0, Spray = 0, Drift = 0, Patch = 0, Fire = 0, Kick = 1, Mean = 0;
};
