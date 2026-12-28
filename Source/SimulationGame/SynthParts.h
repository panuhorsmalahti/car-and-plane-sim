#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>

// Building blocks shared by the sound models: noise, a band filter, bodies that ring when struck, and the blows.
// Plain C++ without engine types, like the models themselves.
namespace Synth
{
constexpr float Rate = 48000, Tau = 6.2831853f;

struct FNoise
{
    uint32_t Seed;
    float Next() { Seed ^= Seed<<13; Seed ^= Seed>>17; Seed ^= Seed<<5; return float(int32_t(Seed))*4.6566129e-10f; }
    float Unit() { return Next()*.5f+.5f; }
    float Range(float A,float B) { return A+(B-A)*Unit(); }
};

struct FBand                    // band pass with unit gain at its centre; Damp is 1/Q
{
    float L = 0, B = 0;
    float Run(float X,float Hz,float Damp)
    {
        const float F = 2*std::sin(3.14159265f*std::min(Hz,7500.f)/Rate);
        L += F*B+1e-20f;
        B += F*(X-L-Damp*B);
        return B*Damp;
    }
};

struct FSoft                    // one pole low pass
{
    float Y = 0;
    float Run(float X,float Hz) { return Y += (X-Y)*(1-std::exp(-Tau*Hz/Rate)); }
    float Slew(float X,float K) { return Y += (X-Y)*K; }
};

// A solid thing: each mode is a pitch, the seconds until it has died away by 60 dB, and its share.
struct FModeOf { float Hz, Seconds, Share; };
template<int N> struct TBody
{
    float A[N] = {}, B[N] = {}, G[N] = {}, Y1[N] = {}, Y2[N] = {};
    void Tune(std::initializer_list<FModeOf> Modes,float Pitch=1,float Last=1)
    {
        int I = 0;
        for (const auto& M : Modes)
        {
            if (I>=N) break;
            const float W = Tau*M.Hz*Pitch/Rate, R = std::pow(10.f,-3/(M.Seconds*Last*Rate));
            A[I] = 2*R*std::cos(W); B[I] = -R*R; G[I] = M.Share*std::sin(W);
            ++I;
        }
    }
    float Run(float X)
    {
        float Sum = 0;
        for (int I=0; I<N; ++I)
        {
            const float Y = G[I]*X+A[I]*Y1[I]+B[I]*Y2[I]+1e-20f;
            Y2[I] = Y1[I]; Y1[I] = Y;
            Sum += Y;
        }
        return Sum;
    }
};

// Blows waiting to land, each on one of several bodies. A hard thing touches for a shorter time and sounds brighter.
template<int Room,int Bodies> struct TBlows
{
    struct FBlow { float Wait = -1, Force = 0; int Length = 0, Done = 0, On = 0; float Grit = 0; };
    FBlow All[Room];
    float Push[Bodies] = {};
    bool Busy = false;
    void Add(int On,float Wait,float Force,float Milliseconds,float Grit=.3f)
    {
        FBlow* Spot = &All[0];
        for (auto& B : All) { if (B.Force==0) { Spot = &B; break; } if (B.Force<Spot->Force) Spot = &B; }
        *Spot = {Wait*Rate,std::max(1e-6f,Force),std::max(3,int(Milliseconds*Rate/1000)),0,On,Grit};
        Busy = true;
    }
    void Step(FNoise& Noise)
    {
        for (float& P : Push) P = 0;
        if (!Busy) return;
        Busy = false;
        for (auto& B : All)
        {
            if (B.Force==0) continue;
            Busy = true;
            if (B.Wait>0) { B.Wait -= 1; continue; }
            const float T = (B.Done+.5f)/B.Length, Bell = 4*T*(1-T);
            Push[B.On] += B.Force*Bell*(1+B.Grit*2*Noise.Next())*1.5f/B.Length;
            if (++B.Done>=B.Length) B.Force = 0;
        }
    }
};

// Rain on something with a skin: thousands of small drops and a few big ones.
struct FDrumming
{
    // Trim and sealant kill the ring at once: each drop is a tap, not a note.
    TBody<6> Skin;
    FBand Tap;
    void Tune(std::initializer_list<FModeOf> Modes) { Skin.Tune(Modes,1,.3f); }
    FNoise Noise{0x9E3779B9u};
    float Hold = 0, Left = 0, Size = 0;
    float Run(float PerSecond)
    {
        if (Noise.Unit()<PerSecond/Rate)
        {
            const float U = Noise.Unit();
            Size = .12f+.35f*U+.95f*U*U*U*U*U*U*U*U;
            Left = 14+22*Noise.Unit(); Hold = Left;
        }
        float X = 0;
        if (Left>0) { const float T = Left/Hold; X = Size*std::sin(Tau*T)*(1+.6f*Noise.Next())*3.4f/Hold; Left -= 1; }
        return 1.5f*Skin.Run(X)+2.2f*Tap.Run(X,2300,1.6f);
    }
};

inline float Smooth(float A,float B,float X) { X = std::clamp((X-A)/(B-A),0.f,1.f); return X*X*(3-2*X); }
inline float Limit(float X) { return X/std::sqrt(1+X*X); }
inline float Turn(float& Phase,float Hz) { Phase += Hz/Rate; Phase -= std::floor(Phase); return Phase; }
inline float Sine(float Turns) { return std::sin(Tau*Turns); }

// The way from the source to the ear: sound takes its time, which bends the pitch of anything moving, and loses its edge.
struct FPath
{
    static constexpr int Size = 1<<14;
    float Line[Size] = {};
    uint32_t Head = 0;
    float Back = -1;
    FSoft Haze;
    float Run(float X,float Metres,float Step)
    {
        const float Far = std::clamp(Metres,0.f,110.f)*Rate/343;
        if (Back<0 || std::fabs(Far-Back)>Rate*.05f) Back = Far;
        Back += std::clamp((Far-Back)*Step,-.35f,.35f);
        Line[Head&(Size-1)] = X;
        const float Whole = std::floor(Back), Part = Back-Whole;
        const uint32_t At = Head-uint32_t(Whole);
        ++Head;
        return Haze.Run(Line[At&(Size-1)]*(1-Part)+Line[(At-1)&(Size-1)]*Part,16000/(1+Metres/45));
    }
};
}
