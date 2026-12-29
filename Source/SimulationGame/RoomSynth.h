#pragma once
#include "SynthParts.h"

// What a space adds to a sound: the first echoes off the nearest walls, which tell its size, and the tail that rings on.
struct FRoomSynth
{
    struct FInput
    {
        float Size = 10;            // usual way between walls, m
        float Seconds = 1;          // until the tail has died away by 60 dB
        float Bright = 5000;        // Hz the walls still throw back
        float Early = 0, Tail = 0;  // how much of each comes back
    };
    // Stereo in and out, left and right in turn.
    void Render(const FInput& In,const float* X,float* Out,int Frames)
    {
        using namespace Synth;
        float GainTo[Lines];
        for (int K=0; K<Lines; ++K) GainTo[K] = std::pow(10.f,-3*Long[K]/(Rate*std::max(.05f,In.Seconds)));
        // The same energy whether the tail is short or long.
        const float Even = std::sqrt(std::max(.02f,1-GainTo[3]*GainTo[3]));
        const float Soft = 1-std::exp(-Tau*std::min(In.Bright,16000.f)/Rate);
        const float SizeTo = std::clamp(In.Size,.8f,45.f);
        if (Size<=0) Size = SizeTo;
        for (int I=0; I<Frames; ++I)
        {
            Early += (In.Early-Early)*.0001f; Tail += (In.Tail*Even-Tail)*.0001f;
            Size += (SizeTo-Size)*.00004f;
            const float L = X[2*I], R = X[2*I+1];
            Near[0][Head&(Room-1)] = L; Near[1][Head&(Room-1)] = R;
            float E[2] = {};
            if (Early>1e-5f)
            {
                static constexpr float When[2][5] = {{.61f,1.07f,1.73f,2.31f,3.05f},{.74f,1.21f,1.58f,2.53f,2.87f}};
                static constexpr float Share[5] = {.62f,.50f,-.38f,.30f,-.22f};
                const float Metre = Rate/343*Size;
                for (int S=0; S<2; ++S) for (int K=0; K<5; ++K)
                {
                    const float Back = 40+When[S][K]*Metre, F = std::floor(Back), P = Back-F;
                    const float* From = Near[K&1 ? 1-S : S];
                    const uint32_t At = Head-uint32_t(F);
                    E[S] += Share[K]*(From[At&(Room-1)]*(1-P)+From[(At-1)&(Room-1)]*P);
                }
                for (int S=0; S<2; ++S) E[S] = Wall[S] += (E[S]-Wall[S])*Soft;
            }
            // Smear the sound before the tail, so that a clap does not come back as separate ticks.
            float M = .5f*(L+R)+(Early>0 ? .2f*(E[0]+E[1]) : 0);
            for (int K=0; K<4; ++K)
            {
                const uint32_t At = Head-uint32_t(Smear[K]);
                const float D = Fuzz[K][At&1023], G = K<2 ? .72f : .6f;
                const float V = M-G*D;
                Fuzz[K][Head&1023] = V; M = D+G*V;
            }
            Turn(Drift,.31f);
            const float Sway = 6*Sine(Drift);
            float Y[Lines], Sum = 0;
            for (int K=0; K<Lines; ++K)
            {
                const float Back = Long[K]+(K&1 ? Sway : -Sway), F = std::floor(Back), P = Back-F;
                const uint32_t At = Head-uint32_t(F);
                const float D = Line[K][At&(Depth-1)]*(1-P)+Line[K][(At-1)&(Depth-1)]*P;
                Damp[K] += (D-Damp[K])*Soft;
                Gain[K] += (GainTo[K]-Gain[K])*.0002f;
                Y[K] = Damp[K]*Gain[K];
                Sum += Y[K];
            }
            Sum *= 2.f/Lines;
            for (int K=0; K<Lines; ++K) Line[K][Head&(Depth-1)] = Y[K]-Sum+(K&1 ? -M : M)*.5f+1e-20f;
            const float TL = Y[0]-Y[2]+Y[4]-Y[6], TR = Y[1]-Y[3]+Y[5]-Y[7];
            Out[2*I] = Early*E[0]+Tail*TL; Out[2*I+1] = Early*E[1]+Tail*TR;
            ++Head;
        }
    }
private:
    static constexpr int Lines = 8, Depth = 4096, Room = 1<<15;
    static constexpr float Long[Lines] = {1153,1399,1667,1913,2203,2459,2741,3037};
    static constexpr int Smear[4] = {142,107,379,277};
    float Line[Lines][Depth] = {}, Near[2][Room] = {}, Fuzz[4][1024] = {}, Damp[Lines] = {}, Gain[Lines] = {}, Wall[2] = {};
    uint32_t Head = 0;
    float Early = 0, Tail = 0, Size = 0, Drift = 0;
};
