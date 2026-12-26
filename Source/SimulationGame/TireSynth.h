#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

// Tyre squeal as stick and slip. Each sliding tyre is an oscillator whose tread blocks grab and let
// go: the pitch wanders with the grip, drops as the slide gets deeper and breaks up at the limit.
// The four are never in tune with each other, and they ring the tread and carcass on the way out.
// Rolling and sliding on grass is a soft rustle with thumps instead.
// Plain C++ without engine types, like EngineSynth.h.
struct FTireSynth
{
    static constexpr float Rate = 48000;
    struct FInput
    {
        float Slide[4] = {};    // share of the grip limit used by each tyre on hard ground; it squeals above about .8
        float Load[4] = {1,1,1,1};  // share of the static load
        float Speed = 0;        // m/s
        float Wet = 0;          // water keeps the rubber from grabbing
        float Grass = 0;        // share of the wheels on soft ground
        float Tear = 0;         // sliding on it, 0..1
        float Gain = 1;
        float Cabin = 0;        // 1 heard through closed windows
    };

    // How loud a tyre squeals, 0..1.
    static float Voice(float Slide,float Load,float Speed,float Wet)
    {
        const float S = std::clamp((Slide-.8f)/1.1f,0.f,1.f);
        return S*S*(3-2*S)*std::clamp(.25f+.75f*Load,0.f,1.4f)*std::clamp((Speed-1.5f)/6,0.f,1.f)*(1-.85f*std::clamp(Wet*1.6f,0.f,1.f));
    }

    void Render(const FInput& In,float* Out,int Count)
    {
        float To[4], Tune[4], Any = 0;
        static constexpr float Own[4] = {842,905,716,767};
        for (int K=0; K<4; ++K)
        {
            To[K] = Voice(In.Slide[K],In.Load[K],In.Speed,In.Wet);
            const float Deep = std::clamp((In.Slide[K]-.8f)/3.2f,0.f,1.f);
            Tune[K] = Own[K]*(1.24f-.42f*Deep)*(1.06f-.06f*In.Load[K])*(.93f+.07f*std::min(1.f,In.Speed/25));
            Any += To[K]+Amp[K];
        }
        const float Roll = In.Grass*std::clamp(In.Speed/22,0.f,1.f), Rip = In.Grass*In.Tear*std::clamp(In.Speed/8,0.f,1.f);
        if (Any+Roll+Rip+Soft+Torn<1e-4f)
        {
            std::fill(Out,Out+Count,0.f);
            for (float& A : Amp) A = 0;
            return;
        }
        for (int I=0; I<Count; ++I)
        {
            Gain += (In.Gain-Gain)*.0012f;
            Cabin += (In.Cabin-Cabin)*.001f;
            const float White = Noise();
            float Sum = 0, Rub = 0;
            for (int K=0; K<4; ++K)
            {
                Amp[K] += (To[K]-Amp[K])*(To[K]>Amp[K] ? .0016f : .00045f);
                if (Amp[K]<1e-4f) continue;
                Pitch[K] += (Tune[K]-Pitch[K])*.0011f;
                // Slow drift of the grip and quick roughness of the road.
                Drift[K] += (Noise()-Drift[K])*.0009f;
                Rough[K] += (Noise()-Rough[K])*.016f;
                Gate[K] += (Noise()-Gate[K])*.0022f;
                const float Hz = Pitch[K]*(1+1.7f*Drift[K]+.32f*Rough[K]);
                Phase[K] += Hz/Rate;
                Phase[K] -= std::floor(Phase[K]);
                // Slow loading and a sudden release; the release softens to keep it free of aliases.
                const float P = Phase[K], Edge = .16f;
                const float Saw = P<1-Edge ? 2*P/(1-Edge)-1 : 1-2*Smooth((P-1+Edge)/Edge);
                // Near the limit the tyre catches again and again; well past it the howl is steady.
                const float Break = std::clamp(.62f+(9.f-5.f*Amp[K])*Gate[K],.05f,1.25f);
                Sum += Saw*Amp[K]*Break;
                Rub += Amp[K]*(.45f+.55f*std::max(0.f,Saw))*(.5f+.5f*Break);
            }
            const float Hot = Rub*White;
            const float Ring = Tread[0].Run(Sum,960,.42f)*1.0f+Tread[1].Run(Sum,1830,.30f)*.8f+Tread[2].Run(Sum+Hot*.4f,2950,.36f)*.55f;
            const float Scrub = Rubber.Run(Hot,1450,1.3f)*.95f;
            float Squeal = Ring*.62f+Sum*.07f+Scrub*.55f;
            Squeal = Squeal/(1+.35f*std::fabs(Squeal));

            // Grass: stalks brushing the tyre, thumps from the uneven ground, tearing when it slides.
            Soft += (Roll-Soft)*.0004f;
            Torn += (Rip-Torn)*.0009f;
            float Field = 0;
            if (Soft+Torn>1e-4f)
            {
                if (Noise()>.99965f) Bump = .6f+.4f*Noise();
                Bump *= .9988f;
                Blade += (Noise()-Blade)*.0035f;
                Field = (Husk += (Stalks.Run(White,1300,1.2f)-Husk)*.20f)*(.42f*Soft+1.0f*Torn)*(1+9*Blade)
                    +Turf.Run(White,115+55*Soft,1.f)*(1.1f*Soft+1.4f*Torn)*(.5f+Bump);
            }
            float S = Squeal*.62f+Field;
            Wall1 += (S-Wall1)*.10f; Wall2 += (Wall1-Wall2)*.16f;
            S += (Wall2*.85f+S*.10f-S)*Cabin;
            Out[I] = S*Gain*.42f;
        }
    }

private:
    struct FBand
    {
        float L = 0, B = 0;
        float Run(float X,float Hz,float Damp)
        {
            const float F = 2*3.14159265f*Hz/Rate;
            L += F*B+1e-20f;
            B += F*(X-L-Damp*B);
            return B*Damp;
        }
    };
    static float Smooth(float X) { return X*X*(3-2*X); }
    float Noise() { Seed = Seed*1664525u+1013904223u; return float((Seed>>9)&0xFFFF)/32768.f-1.f; }
    uint32_t Seed = 0x7E1A5u;
    float Amp[4] = {}, Pitch[4] = {842,905,716,767}, Phase[4] = {0,.3f,.55f,.8f}, Drift[4] = {}, Rough[4] = {}, Gate[4] = {};
    FBand Tread[3], Rubber, Stalks, Turf;
    float Gain = 0, Cabin = 0, Soft = 0, Torn = 0, Bump = 0, Blade = 0, Husk = 0, Wall1 = 0, Wall2 = 0;
};
