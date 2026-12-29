#pragma once
#include "SynthParts.h"

// What is heard standing in the world, in stereo: rain on the ground, wind in the leaves, birds on a fair day and the
// listener's own steps.
struct FOutdoorSynth
{
    enum EGround { Hard, Lawn, Boards };
    struct FInput
    {
        float Rain = 0, Wind = 0;       // 0..1, m/s
        float Trees = .5f, Birds = 0;   // how much there is of either
        float City = 0, Gulls = 0;      // streets in the distance; share of the birds that are gulls
        float Roof = 0, Shut = 0;       // under a roof; behind the glass of a vehicle
        float Wet = 0, Gain = 1;
        int Steps = 0, Ground = Hard; float Weight = .5f;   // of the last step
        int Squeaks = 0, Clunks = 0;    // light switch and garage door
        float Door = 0;                 // speed of a sliding or rolling door, 0..1
    };
    FOutdoorSynth()
    {
        Body[Heel].Tune({{122,.045f,1.f},{265,.030f,.7f},{610,.018f,.45f},{1450,.011f,.30f},{2900,.006f,.18f}});
        Body[Earth].Tune({{74,.060f,1.f},{138,.045f,.7f},{260,.028f,.3f}});
        Body[Plop].Tune({{1250,.012f,.6f},{2100,.010f,1.f},{3300,.007f,.8f},{4900,.005f,.5f}});
        Body[Switch].Tune({{1150,.018f,.7f},{2050,.014f,1.f},{3400,.010f,.7f},{420,.03f,.5f}});
        Drum.Tune({{150,.07f,1.f},{270,.055f,.9f},{455,.04f,.7f},{820,.028f,.5f},{1500,.016f,.3f}});
    }
    // Left and right in turn.
    void Render(const FInput& In,float* Out,int Frames)
    {
        using namespace Synth;
        if (!Known) { Known = true; Trod = In.Steps; Flicked = In.Squeaks; Clunked = In.Clunks; }
        if (In.Steps!=Trod)
        {
            Trod = In.Steps;
            const float F = In.Weight*Dice.Range(.82f,1.15f);
            Side = -Side;
            // Heel, then the sole a moment later.
            if (In.Ground==Lawn) { Blows.Add(Earth,0,.8f*F,9,.8f); Swish = .8f*F; SwishHz = Dice.Range(1300.f,1900.f); }
            else
            {
                Blows.Add(Heel,0,F,In.Ground==Boards ? 2.2f : 1.1f,.5f); Blows.Add(Earth,0,(In.Ground==Boards ? .9f : .45f)*F,7);
                Blows.Add(Heel,Dice.Range(.055f,.085f),.38f*F,1.8f,.9f);
                Swish = .28f*F; SwishHz = Dice.Range(2600.f,3600.f);
            }
            Slop = std::max(Slop,F*Smooth(.15f,.8f,In.Wet)*(1-In.Roof));
        }
        if (In.Squeaks!=Flicked) { Flicked = In.Squeaks; Blows.Add(Switch,0,.30f,.3f); Blows.Add(Switch,.014f,.8f,.18f); }
        if (In.Clunks!=Clunked) { Clunked = In.Clunks; Blows.Add(Earth,0,1.6f,11,.8f); Blows.Add(Switch,.01f,.6f,1.2f); Blows.Add(Switch,.05f,.35f,1.f); }
        for (int I=0; I<Frames; ++I)
        {
            constexpr float Step = 1/Rate;
            Level += (In.Gain-Level)*.0004f;
            Rain += (In.Rain-Rain)*.00008f;
            Roof += (In.Roof-Roof)*.0002f;
            Shut += (In.Shut-Shut)*.0008f;
            Rolling += (In.Door-Rolling)*.0006f;
            Gust += (Dice.Next()-Gust)*.00004f; Puff += (Dice.Next()-Puff)*.0005f;
            const float Blow = std::max(.15f,1+38*Gust+5*Puff);
            AirTo += (std::pow(std::min(In.Wind,16.f)/5,1.5f)-AirTo)*.00006f;
            const float WL = Dice.Next(), WR = Dice.Next();
            float L = 0, R = 0;
            if (Rain>.002f)
            {
                // Far drops melt into a hiss, near ones are heard singly.
                const float Heavy = std::pow(Rain,.8f);
                L += Heavy*(A[0].Run(WL,900,1.4f)*.032f+A[1].Run(WL,3000,1.4f)*.050f+A[2].Run(WL,6800,1.3f)*.040f);
                R += Heavy*(A[3].Run(WR,900,1.4f)*.032f+A[4].Run(WR,3000,1.4f)*.050f+A[5].Run(WR,6800,1.3f)*.040f);
                if (Dice.Unit()<95*Rain/Rate) { Blows.Add(Plop,0,.05f+.5f*std::pow(Dice.Unit(),5.f),Dice.Range(.12f,.5f),1); Lean = Dice.Unit(); }
            }
            L = Mist[0].Run(L,7500)*1.25f; R = Mist[1].Run(R,7500)*1.25f;
            const float Low = AirTo*Blow*.055f, Leaf = AirTo*Blow*Blow*In.Trees*.036f;
            L += Low*G[0].Run(WL,190+30*Blow,1.2f)+Leaf*(G[1].Run(WL,2100,1.2f)+.35f*G[2].Run(WL,4300,1.3f));
            R += Low*G[3].Run(WR,205+30*Blow,1.2f)+Leaf*(G[4].Run(WR,2300,1.2f)+.35f*G[5].Run(WR,4600,1.3f));
            Town += (In.City-Town)*.00005f;
            if (Town>.002f) Streets(WL,WR,L,R);
            Sing(In.Birds*(1-Rain),In.Gulls,L,R);
            // Indoors the weather comes through the walls and drums on the roof.
            if (Roof>.001f)
            {
                const float Beat = Rain>.002f ? Drum.Run(900*Rain)*.045f : 0.f;
                L += (T[0].Run(L,520)*.55f+Beat-L)*Roof; R += (T[1].Run(R,520)*.55f+Beat-R)*Roof;
            }
            Blows.Step(Dice);
            const float Drip = Body[Plop].Run(Blows.Push[Plop])*.055f*(1-Roof);
            L += Drip*(1-.7f*Lean); R += Drip*(.3f+.7f*Lean);
            Swish *= .99972f; Slop *= .99965f;
            const float Foot = Body[Heel].Run(Blows.Push[Heel])*.19f+Body[Earth].Run(Blows.Push[Earth])*.21f+Body[Switch].Run(Blows.Push[Switch])*.07f
                +Swish*S1.Run(WL,SwishHz,.9f)*.10f+Slop*(S2.Run(WR,1500,1.f)*.09f+S3.Run(WL,4200,1.f)*.05f);
            // A door rolling on its track: slats rattle past while the motor hums.
            float Track = 0;
            if (Rolling>.002f)
                Track = Rolling*(.010f*Sine(Turn(P1,100))+.006f*Sine(Turn(P2,317))+D1.Run(WL,260,1.f)*.030f
                    +D2.Run(WR,1500,1.f)*.030f*std::pow(.5f+.5f*Sine(Turn(P3,8.5f*Rolling)),6.f));
            // Hard walls close by answer back.
            const float Echo = Hall.Run(Foot+Track,Roof);
            L += (Dull[0].Run(L,480)*.55f-L)*Shut; R += (Dull[1].Run(R,480)*.55f-R)*Shut;
            L += (Foot*(1-.18f*Side)+Track+Echo)*(1-Shut); R += (Foot*(1+.18f*Side)+Track+Echo)*(1-Shut);
            Out[2*I] = .9f*Limit(L*Level); Out[2*I+1] = .9f*Limit(R*Level);
        }
    }
private:
    enum EBody { Heel, Earth, Plop, Switch, Bodies };
    struct FHall                        // a few early reflections
    {
        float Line[4096] = {};
        uint32_t Head = 0;
        Synth::FSoft Damp;
        float Run(float X,float Share)
        {
            auto Tap = [this](uint32_t Back) { return Line[(Head-Back)&4095]; };
            const float Wet = Tap(991)*.42f+Tap(1733)*.34f+Tap(2657)*.28f+Tap(3571)*.24f;
            Line[Head&4095] = Damp.Run(X+Wet*.55f,3200);
            ++Head;
            return Wet*Share*.5f;
        }
    };
    // Great tit, chaffinch, sparrow and a blackbird's slow whistle, near and far.
    struct FBird { float T = -1, Wait = 2, Pan = .5f, Near = .5f, Pitch = 1, Phase = 0; int Kind = 0; Synth::FSoft Air; };
    // A city at a distance is a low murmur in which single cars and trams cannot be told apart, only their coming and going.
    void Streets(float WL,float WR,float& L,float& R)
    {
        using namespace Synth;
        const float Hum = Town*.050f;
        float Pass[2] = {};
        for (auto& C : Cars)
        {
            if ((C.T += 1/Rate)>C.Long) { C.T = -Dice.Range(0.f,5.f); C.Long = Dice.Range(5.f,11.f); C.Pan = Dice.Unit(); C.Big = Dice.Range(.3f,1.f); }
            if (C.T<0) continue;
            const float Near = std::sin(3.14159265f*C.T/C.Long), Loud = C.Big*Near*Near*Near, Pan = C.Pan+(.5f-C.Pan)*2*C.T/C.Long;
            Pass[0] += Loud*(1-.7f*Pan); Pass[1] += Loud*(.3f+.7f*Pan);
        }
        L += Hum*(H[0].Run(WL,95,1.2f)*1.5f+H[1].Run(WL,260,1.3f)+H[2].Run(WL,780,1.2f)*.35f*(1+3*Pass[0]))+Town*Pass[0]*H[3].Run(WL,620,1.f)*.026f;
        R += Hum*(H[4].Run(WR,102,1.2f)*1.5f+H[5].Run(WR,245,1.3f)+H[6].Run(WR,820,1.2f)*.35f*(1+3*Pass[1]))+Town*Pass[1]*H[7].Run(WR,660,1.f)*.026f;
    }
    void Sing(float Share,float Gulls,float& L,float& R)
    {
        using namespace Synth;
        for (auto& B : Flock)
        {
            if (B.T<0)
            {
                B.Wait -= 1/Rate;
                if (B.Wait>0 || Share<.03f) continue;
                B.T = 0; B.Kind = Dice.Unit()<Gulls ? 4 : int(Dice.Unit()*3.999f); B.Pan = Dice.Unit(); B.Near = Dice.Range(.12f,1.f); B.Pitch = Dice.Range(.94f,1.06f);
            }
            float Hz = 0, E = 0, Long = 1;
            auto Hill = [](float X) { return X<=0 || X>=1 ? 0.f : std::sin(3.14159265f*X); };
            if (B.Kind==0)              // tea-cher tea-cher
            {
                Long = 1.9f; const float P = B.T/.38f, X = P-std::floor(P); const bool High = X<.42f;
                const float U = High ? X/.42f : (X-.47f)/.45f;
                Hz = High ? 4350-120*U : 3420+60*U; E = Hill(U)*.8f;
            }
            else if (B.Kind==1)         // a run that quickens and falls, with a flourish
            {
                Long = 2.3f; const float X = B.T/Long;
                if (X<.78f) { const float P = 7*B.T+3.2f*B.T*B.T, U = P-std::floor(P); Hz = 4900-1900*X+700*(1-U)*(1-U); E = Hill(U/.75f)*(.35f+.65f*X); }
                else { const float U = (X-.78f)/.22f; Hz = 2700+2100*std::sin(3.14159265f*U*1.4f); E = Hill(U)*.9f; }
            }
            else if (B.Kind==2)         // chirps
            {
                Long = 1.6f; const float P = B.T/.32f, U = (P-std::floor(P))/.28f;
                Hz = 3300+1700*std::sin(3.14159265f*std::min(1.f,U*1.1f)); E = Hill(U)*.6f;
            }
            else if (B.Kind==4)         // a gull: a long call, then shorter and shorter
            {
                Long = 3.4f; const float X = B.T/Long, P = X<.2f ? X/.2f : 1+std::pow((X-.2f)/.8f,.8f)*7, U = P-std::floor(P);
                Hz = 1120+430*std::sin(3.14159265f*std::min(1.f,U*1.25f))-240*X; E = Hill(U/.82f)*(1-.55f*X);
            }
            else                        // mellow phrases
            {
                Long = 2.6f; static constexpr float Note[8] = {1950,2280,1760,2050,2420,1880,2160,1690};
                const float P = B.T/.33f; const int K = std::min(7,int(P)); const float U = P-K;
                Hz = Note[K]+90*std::sin(Tau*U); E = Hill(U/.86f)*.75f;
            }
            const float Tone = Sine(Turn(B.Phase,Hz*B.Pitch));
            // Gulls are hoarse: folding the wave adds the harmonics.
            const float S = B.Air.Run((B.Kind==4 ? .55f*std::sin(3.4f*Tone+.5f) : Tone)*E*E,2500+9000*B.Near)*B.Near*B.Near*Share*.075f;
            L += S*std::sqrt(1-B.Pan); R += S*std::sqrt(B.Pan);
            B.T += 1/Rate;
            if (B.T>Long) { B.T = -1; B.Wait = Dice.Range(1.5f,11.f); }
        }
    }
    bool Known = false;
    int Trod = 0, Flicked = 0, Clunked = 0;
    Synth::FNoise Dice{0x0D00D1E5u};
    Synth::TBlows<48,Bodies> Blows;
    Synth::TBody<5> Body[Bodies];
    Synth::FDrumming Drum;
    Synth::FBand A[6], G[6], S1, S2, S3, D1, D2;
    Synth::FSoft T[2], Dull[2], Mist[2];
    FHall Hall;
    struct FCar { float T = 0, Long = 0, Pan = .5f, Big = .5f; } Cars[3];
    Synth::FBand H[8];
    float Town = 0;
    FBird Flock[4];
    float Level = 0, Rain = 0, Roof = 0, Shut = 0, Rolling = 0, Gust = 0, Puff = 0, AirTo = 0, Lean = .5f;
    float Swish = 0, SwishHz = 2000, Slop = 0, Side = 1, P1 = 0, P2 = 0, P3 = 0;
};
