#pragma once
#include "SynthParts.h"

// The flight deck: warnings, chimes, switches, cooling fans, rain on the windshield and its wipers, radio static and
// station identifiers in Morse.
struct FDeckSynth
{
    struct FInput
    {
        bool Bell = false, Horn = false, Power = false, Shaker = false, Clack = false;
        int Chimes = 0, Clicks = 0;
        float Hiss = 0, Rain = 0, Air = 0, Wipe = 0, Breath = 0;   // Air in m/s, Wipe as in FRideSynth, Breath 1 through a mask, 2 a steady flow
        uint64_t Code = 0; int Units = 0;               // Morse, a tenth of a second per bit from the lowest
        float Gain = 1;
    };
    FDeckSynth()
    {
        Body[Gong].Tune({{742,.55f,.5f},{1187,.50f,1.f},{1796,.38f,.75f},{2544,.28f,.55f},{3421,.20f,.40f},{4730,.13f,.25f}});
        Body[Toggle].Tune({{980,.016f,.7f},{1710,.014f,1.f},{2620,.011f,.9f},{3940,.008f,.6f},{5600,.006f,.35f},{310,.025f,.45f}});
        Body[Panel].Tune({{146,.05f,1.f},{287,.04f,.7f},{520,.025f,.4f}});
        Pane.Tune({{430,.022f,.8f},{760,.018f,1.f},{1250,.013f,.8f},{2100,.009f,.5f},{3300,.006f,.3f},{190,.03f,.6f}});
    }
    void Render(const FInput& In,float* Out,int Count)
    {
        if (!Known) { Known = true; HeardChimes = In.Chimes; HeardClicks = In.Clicks; }
        if (In.Chimes!=HeardChimes) { HeardChimes = In.Chimes; ChimeAge = 0; }
        if (In.Clicks!=HeardClicks)
        {
            HeardClicks = In.Clicks;
            // The bat goes over centre, then lands.
            const float Firm = Dice.Range(.8f,1.15f);
            Blows.Add(Toggle,0,.35f*Firm,.30f); Blows.Add(Toggle,Dice.Range(.009f,.016f),Firm,.16f); Blows.Add(Panel,.012f,.25f*Firm,1.2f);
        }
        for (int I=0; I<Count; ++I)
        {
            using namespace Synth;
            constexpr float Step = 1/Rate;
            Level += (In.Gain-Level)*.001f;
            Fans += ((In.Power ? 1.f : 0.f)-Fans)*.000012f;
            Rain += (In.Rain-Rain)*.0002f;
            Wipe += (In.Wipe-Wipe)*.003f;
            Horn += ((In.Horn ? 1.f : 0.f)-Horn)*.004f;
            const float W = Dice.Next();
            float S = 0;
            // A clapper on a steel bell, thirteen times a second.
            if (In.Bell) { Clap -= Step; if (Clap<=0) { Clap = .077f*Dice.Range(.96f,1.04f); Blows.Add(Gong,0,Dice.Range(.8f,1.f),.22f); } } else Clap = 0;
            // The stick shaker: an unbalanced motor rattling the column.
            if (In.Shaker) { Rattle -= Step; if (Rattle<=0) { Rattle = .043f*Dice.Range(.95f,1.05f); Blows.Add(Panel,0,Dice.Range(1.5f,1.9f),1.1f); Blows.Add(Toggle,.004f,Dice.Range(.4f,.6f),.2f); } } else Rattle = 0;
            // The overspeed clacker: a hard tongue seven times a second.
            if (In.Clack) { Tongue -= Step; if (Tongue<=0) { Tongue = .143f; Blows.Add(Toggle,0,2.6f,.10f); Blows.Add(Panel,.002f,1.1f,.5f); Blows.Add(Toggle,.028f,1.7f,.10f); } } else Tongue = 0;
            Blows.Step(Dice);
            S += Body[Gong].Run(Blows.Push[Gong])*.105f+Body[Toggle].Run(Blows.Push[Toggle])*.115f+Body[Panel].Run(Blows.Push[Panel])*.10f;
            // The gear horn is steady and nasal.
            if (Horn>.001f)
            {
                const float P = Turn(P1,292);
                const float Reed = P<.42f ? 1.f : -.72f;
                S += Horn*(H1.Run(Reed,880,.5f)*.17f+H2.Run(Reed,300,.8f)*.11f+H3.Run(Reed,1750,.6f)*.07f);
            }
            if (ChimeAge<3)
            {
                const float E = std::min(1.f,ChimeAge*350);
                S += .115f*E*(Sine(Turn(P2,493.9f))*std::exp(-ChimeAge*2.6f)+.34f*Sine(Turn(P3,987.4f))*std::exp(-ChimeAge*4.2f)
                    +.16f*Sine(Turn(P4,1483.f))*std::exp(-ChimeAge*7)+.05f*Sine(Turn(P5,2690.f))*std::exp(-ChimeAge*15));
                ChimeAge += Step;
            }
            // Fans behind the panels and the faint 400 Hz of the supply.
            if (Fans>.001f)
            {
                const float Spin = 183*(.3f+.7f*Fans);
                S += Fans*(F1.Run(W,380,1.4f)*.050f+F2.Run(W,1100,1.4f)*.018f+F3.Run(W,3200,1.4f)*.003f
                    +.0016f*Sine(Turn(P6,Spin))+.0007f*Sine(Turn(P7,400))+.0005f*Sine(Turn(P8,Spin*7)));
            }
            if (Rain>.002f) S += Pane.Run((420+60*std::min(In.Air,70.f))*Rain)*(.036f+.0009f*std::min(In.Air,80.f))+Rain*Smooth(20,75,In.Air)*R1.Run(W,1500,1.3f)*.030f;
            if (Wipe>.002f)
                S += Wipe*(.012f*Sine(Turn(P9,118))+.007f*Sine(Turn(P10,118*5.02f))+R2.Run(W,820,.8f)*.030f);
            // Oxygen: the regulator hisses as the pilot breathes in, and the valve clacks as they breathe out.
            if (In.Breath>0 || Draw>.001f)
            {
                Lung = In.Breath>0 ? Lung+Step/3.6f : 0; Lung -= int(Lung);
                const float Want = In.Breath>1.5f ? 1.2f : In.Breath>0 ? (Lung<.40f ? std::sin(3.14159f*Lung/.40f) : 0.f) : 0.f;
                const float Out_ = In.Breath>0 && In.Breath<1.5f && Lung>.46f && Lung<.86f ? std::sin(3.14159f*(Lung-.46f)/.40f) : 0.f;
                Draw += (Want-Draw)*.002f; Blow += (Out_-Blow)*.002f;
                S += Draw*(B1.Run(W,2900,1.6f)*.055f+B2.Run(W,1250,1.2f)*.030f)+Blow*(B3.Run(W,520,1.f)*.055f+B2.Run(W,1250,1.2f)*.012f);
            }
            if (In.Units>0)
            {
                Beat += Step;
                const float All = (In.Units+20)*.1f;
                if (Beat>=All) Beat -= All;
                const int Unit = int(Beat*10);
                Key += ((Unit<In.Units && Unit<64 && (In.Code>>Unit)&1 ? 1.f : 0.f)-Key)*.006f;
                S += .040f*Key*Sine(Turn(P11,1020));
            }
            else Key = 0;
            // Static comes through a small speaker.
            S += In.Hiss*(V1.Run(W,1300,1.1f)*.060f+V2.Run(W,2600,1.1f)*.030f);
            Out[I] = .9f*Limit(S*Level*1.1f);
        }
    }
private:
    enum EBody { Gong, Toggle, Panel, Bodies };
    bool Known = false;
    int HeardChimes = 0, HeardClicks = 0;
    Synth::FNoise Dice{0x2468ACE1u};
    Synth::TBlows<24,Bodies> Blows;
    Synth::TBody<6> Body[Bodies];
    Synth::FDrumming Pane;
    Synth::FBand H1, H2, H3, F1, F2, F3, R1, R2, V1, V2, B1, B2, B3;
    float Level = 0, Fans = 0, Rain = 0, Wipe = 0, Horn = 0, Clap = 0, Rattle = 0, Tongue = 0, ChimeAge = 10, Beat = 0, Key = 0, Lung = 0, Draw = 0, Blow = 0;
    float P1 = 0, P2 = 0, P3 = 0, P4 = 0, P5 = 0, P6 = 0, P7 = 0, P8 = 0, P9 = 0, P10 = 0, P11 = 0;
};
