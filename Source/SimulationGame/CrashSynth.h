#pragma once
#include "SynthParts.h"

// A car body being hit: the frame's thump, sheet metal buckling in many small cracks, breaking plastic, glass and bits
// dropping on the road, and metal dragged along something hard.
struct FCrashSynth
{
    struct FInput { float Hit = 0, Glass = 0, Scrape = 0, Cabin = 0, Gain = 1; };     // Hit and Glass are heard once
    FCrashSynth()
    {
        Body[Frame].Tune({{43,.20f,1.4f},{67,.17f,1.2f},{98,.13f,.9f},{151,.09f,.6f},{228,.06f,.35f},{70,.12f,.4f}});
        // Damped by paint, sealant and trim: panels clank, they do not sing.
        Body[Sheet].Tune({{173,.16f,.8f},{251,.14f,1.f},{338,.13f,.9f},{467,.12f,.9f},{612,.10f,.8f},{803,.09f,.7f},{1040,.08f,.6f},{1377,.06f,.5f},{1810,.05f,.4f},{2390,.04f,.32f},{3150,.03f,.24f},{4200,.02f,.16f}});
        Body[Plastic].Tune({{720,.018f,.7f},{1240,.016f,1.f},{1980,.013f,.9f},{3100,.010f,.7f},{4700,.007f,.5f},{6500,.005f,.3f}});
        Body[Shard].Tune({{3120,.07f,.6f},{4015,.08f,.9f},{4890,.07f,1.f},{5730,.06f,.9f},{6980,.05f,.7f},{2430,.05f,.35f},{3560,.09f,.5f},{6340,.06f,.6f}});
        Body[Bit].Tune({{2710,.10f,.5f},{3790,.12f,.8f},{4480,.11f,.8f},{5310,.10f,.7f},{6620,.08f,.6f},{7400,.06f,.4f}},1.07f);
    }
    void Render(const FInput& In,float* Out,int Count)
    {
        if (In.Hit>0) Strike(In.Hit);
        if (In.Glass>0) Shatter(In.Glass);
        if (In.Scrape<.002f && Drag<.002f && !Blows.Busy && Burst+Fizz<1e-4f && Quiet>Synth::Rate*.5f) { std::fill(Out,Out+Count,0.f); return; }
        for (int I=0; I<Count; ++I)
        {
            Blows.Step(Dice);
            Quiet = Blows.Busy || Drag>.002f ? 0.f : Quiet+1;
            Cabin += (In.Cabin-Cabin)*.002f;
            Drag += (In.Scrape-Drag)*.0012f;
            const float W = Dice.Next();
            Burst *= .99955f; Fizz *= .99965f;
            // Scraping catches and lets go; each catch rattles the panel.
            Catch += (Dice.Next()-Catch)*.006f;
            const float Grab = std::max(0.f,.35f+9*Catch);
            const float Rub = Drag>.002f ? Drag*(D1.Run(W,1450,1.f)*.50f+D2.Run(W,3400,1.1f)*.26f)*Grab : 0.f;
            const float Metal = Body[Sheet].Run(Blows.Push[Sheet]+Rub*.055f);
            const float Low = Body[Frame].Run(Blows.Push[Frame]+Rub*.02f);
            const float Crack = Body[Plastic].Run(Blows.Push[Plastic]);
            const float Glass = Body[Shard].Run(Blows.Push[Shard])+Body[Bit].Run(Blows.Push[Bit])+Fizz*D3.Run(W,6200,.9f)*.8f;
            const float Air = Burst*(B1.Run(W,420,1.2f)*1.2f+B2.Run(W,1500,1.2f)*.7f);
            const float Outside = Low*.75f+Metal*.62f+Crack*.40f+Glass*.34f+Air*.9f+Rub*.55f;
            // Belted in, the thump comes through the seat and the bright parts through the bulkhead.
            const float Inside = Low*1.25f+Mute.Run(Metal*.8f+Crack*.4f+Air+Rub*.6f,1700)+Glass*.26f;
            Out[I] = .93f*Synth::Limit((Outside+(Inside-Outside)*Cabin)*In.Gain*1.05f);
        }
    }
private:
    enum EBody { Frame, Sheet, Plastic, Shard, Bit, Bodies };
    void Strike(float S)
    {
        S = std::min(S,1.4f);
        Burst = std::max(Burst,S*.8f);
        Blows.Add(Frame,0,1.1f*S,9,.7f);
        Blows.Add(Frame,.045f,.55f*S,14,.7f);
        // The harder the blow, the longer it folds.
        const float Long = .05f+.38f*S;
        const int Folds = 6+int(34*S);
        for (int K=0; K<Folds; ++K)
        {
            const float U = Dice.Unit(), T = Long*U*U;
            const float Force = S*(.10f+.75f*std::pow(Dice.Unit(),3.f))*(1-.75f*U);
            Blows.Add(Sheet,T,Force,Dice.Range(.35f,2.6f),.9f);
        }
        if (S>.25f) for (int K=0; K<5+int(9*S); ++K) Blows.Add(Plastic,Long*.8f*Dice.Unit(),S*Dice.Range(.15f,.7f),Dice.Range(.10f,.35f),1);
        // Trim and splinters settling on the road.
        if (S>.45f) for (int K=0; K<8; ++K) Blows.Add(K&1 ? Plastic : Bit,Dice.Range(.35f,1.5f),S*Dice.Range(.04f,.16f),Dice.Range(.10f,.3f),.5f);
    }
    void Shatter(float S)
    {
        Fizz = std::max(Fizz,S);
        for (int K=0; K<70; ++K)
        {
            const float U = Dice.Unit();
            Blows.Add(K%2 ? Shard : Bit,K<26 ? .05f*U : .05f+1.15f*U*U,S*Dice.Range(.10f,.55f)*(K<26 ? 1.f : .5f*(1-.6f*U)),Dice.Range(.06f,.16f),.6f);
        }
    }
    Synth::FNoise Dice{0xC4A54u};
    Synth::TBlows<160,Bodies> Blows;
    Synth::TBody<12> Body[Bodies];
    Synth::FBand D1, D2, D3, B1, B2;
    Synth::FSoft Mute;
    float Drag = 0, Catch = 0, Burst = 0, Fizz = 0, Cabin = 0, Quiet = 1e6f;
};
