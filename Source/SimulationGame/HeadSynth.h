#pragma once
#include "SynthParts.h"

// Two ears on a round head, for headphones: a sound to one side reaches the far ear later and duller, and the folds of
// the outer ear colour it by its height and by whether it is in front or behind.
// After Brown and Duda, "A structural model for binaural sound synthesis" (1998), with the ear's echoes toned down.
struct FHeadSynth
{
    // The way to the source seen from the listener, any length: ahead, right, up. Focus 0 is a sound all around.
    struct FInput { float Ahead = 1, Right = 0, Up = 0, Focus = 1; };

    // Mono in, left and right in turn out.
    void Render(const FInput& In,const float* X,float* Out,int Frames)
    {
        constexpr int Step = 32;
        for (int From=0; From<Frames; From+=Step)
        {
            const int Count = std::min(Step,Frames-From);
            Aim(In,float(From+Count)/Frames);
            for (int I=0; I<Count; ++I)
            {
                Line[Head&(Size-1)] = X[From+I];
                for (int E=0; E<2; ++E) Out[2*(From+I)+E] = Ear[E].Run(*this);
                ++Head;
            }
        }
        Known = true;
    }

private:
    static constexpr int Size = 256;
    static constexpr float Radius = .0875f, Sound = 343;
    struct FEar
    {
        float Late = 0, LateTo = 0;         // samples
        float B0 = 1, B1 = 0, A1 = 0;       // head shadow
        float Was = 0, Y = 0, Fold[5] = {}, Taps[64] = {};
        float Share = 0, Dim = 0, Behind = 0;
        uint32_t At = 0;
        float Run(const FHeadSynth& H)
        {
            Late += (LateTo-Late)*.004f;
            const float Whole = std::floor(Late), Part = Late-Whole;
            const uint32_t Back = H.Head-uint32_t(Whole);
            const float X = H.Line[Back&(Size-1)]*(1-Part)+H.Line[(Back-1)&(Size-1)]*Part;
            Y = B0*X+B1*Was-A1*Y+1e-20f; Was = X;
            Taps[At&63] = Y;
            float S = Y;
            static constexpr float Echo[5] = {.30f,-.42f,.30f,-.15f,.15f};
            if (Share>.001f) for (int K=0; K<5; ++K)
            {
                const float F = std::floor(Fold[K]), P = Fold[K]-F;
                S += Share*Echo[K]*(Taps[(At-uint32_t(F))&63]*(1-P)+Taps[(At-uint32_t(F)-1)&63]*P);
            }
            ++At;
            // The ear is a cup that opens forward.
            Dim += (S-Dim)*.30f;
            return (S+(Dim-S)*Behind)*.8f;
        }
    };
    void Aim(const FInput& In,float Along)
    {
        const float Long = std::sqrt(In.Ahead*In.Ahead+In.Right*In.Right+In.Up*In.Up);
        float To[4] = {1,0,0,Long>1e-6f ? std::clamp(In.Focus,0.f,1.f) : 0.f};
        if (Long>1e-6f) { To[0] = In.Ahead/Long; To[1] = In.Right/Long; To[2] = In.Up/Long; }
        for (int K=0; K<4; ++K) Way[K] = Known ? Way[K]+(To[K]-Way[K])*Along : To[K];
        const float Focus = Way[3], Up = std::asin(std::clamp(Way[2],-1.f,1.f));
        for (int E=0; E<2; ++E)
        {
            // Angle between the source and the axis of this ear.
            const float C = std::clamp((E ? 1.f : -1.f)*Way[1],-1.f,1.f), Angle = std::acos(C);
            constexpr float Half = 1.5707963f;
            const float Path = Angle<Half ? 1-C : 1+Angle-Half;
            FEar& Side = Ear[E];
            Side.LateTo = 1+Radius/Sound*Synth::Rate*(1+(Path-1)*Focus);
            if (!Known) Side.Late = Side.LateTo;
            // High notes gain up to 6 dB on the near side and lose 20 dB in the shadow, darkest 150 degrees round.
            const float High = 1+(1.05f+.95f*std::cos(Angle/2.618f*3.14159265f)-1)*Focus;
            const float W = 2*Sound/Radius, K = 2*Synth::Rate;
            Side.B0 = (W+High*K)/(W+K); Side.B1 = (W-High*K)/(W+K); Side.A1 = (W-K)/(W+K);
            static constexpr float A[5] = {1,5,5,5,5}, B[5] = {2,4,7,11,13}, D[5] = {1,.5f,.5f,.5f,.5f};
            const float Round = std::atan2(Way[1]*(E ? 1 : -1),std::fabs(Way[0])+1e-6f);
            for (int N=0; N<5; ++N)
                Side.Fold[N] = std::clamp((A[N]*std::cos(Round/2)*std::sin(D[N]*(Half-Up))+B[N])*1.09f,1.f,60.f);
            Side.Share = Focus*(.65f+.35f*C);
            Side.Behind = Focus*.75f*Synth::Smooth(.2f,-.9f,Way[0]);
        }
    }
    float Line[Size] = {}, Way[4] = {1,0,0,0};
    uint32_t Head = 0;
    bool Known = false;
    FEar Ear[2];
};
