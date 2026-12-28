#pragma once
#include "SynthParts.h"

// Everything a moving car says apart from its engine and squealing tyres: tread on asphalt, wind round the body, water
// in the arches, rain on the roof, wipers, gear lever, handbrake, doors and the flasher relay.
// Road noise grows with about the 1.6th power of speed and wind with nearly the third, so wind wins above 110 km/h.
struct FRideSynth
{
    struct FInput
    {
        float Speed = 0, Air = 0;       // over the ground and through the air, m/s
        float Wet = 0, Grass = 0;       // water on the road; share of the wheels off it
        float Touch = 1;                // share of the wheels on the ground
        float Rain = 0;                 // drops reaching the body
        float Wipe = 0;                 // speed of the blades, 0..1 at mid stroke
        float Cabin = 0, Shut = 0;      // in this car; in another
        float Distance = 6, Gain = 1;
        float Bump = 0;                 // a wheel hitting something, 0..1; heard once
        int Turns = 0, Shifts = 0, Tugs = 0, Drops = 0, Opens = 0, Slams = 0, Ticks = 0, Tocks = 0, Knobs = 0;
    };

    FRideSynth()
    {
        Roof.Tune({{205,.055f,.9f},{390,.045f,1.f},{640,.032f,.8f},{1080,.022f,.6f},{1900,.014f,.4f},{3300,.008f,.25f}});
        Screen.Tune({{950,.014f,.5f},{1700,.012f,1.f},{2600,.010f,.9f},{3900,.007f,.6f},{5600,.005f,.35f},{310,.03f,.25f}});
        Screen.Noise.Seed = 0x1234567u;
        Body[Relay].Tune({{1850,.018f,.7f},{2900,.013f,1.f},{4300,.010f,.7f},{6100,.007f,.35f},{620,.02f,.35f}});
        Body[Lever].Tune({{118,.07f,1.1f},{265,.05f,.8f},{610,.03f,.55f},{1350,.018f,.40f},{2700,.010f,.25f}});
        Body[Ratchet].Tune({{890,.020f,.6f},{1630,.017f,1.f},{2540,.013f,.8f},{3900,.009f,.5f},{330,.03f,.4f}});
        Body[Door].Tune({{62,.13f,1.5f},{104,.10f,1.1f},{171,.07f,.7f},{420,.04f,.3f},{980,.02f,.16f}});
        Body[Latch].Tune({{760,.035f,.7f},{1420,.028f,.9f},{2350,.020f,.7f},{3650,.012f,.4f},{240,.05f,.5f}});
        Body[Axle].Tune({{47,.11f,1.2f},{83,.09f,1.f},{148,.06f,.6f},{312,.035f,.25f},{760,.016f,.10f}});
    }

    void Render(const FInput& In,float* Out,int Count)
    {
        Listen(In);
        const float Quiet = In.Gain<1e-4f ? 0.f : 1.f;
        if (!Quiet && Level<1e-4f) { std::fill(Out,Out+Count,0.f); return; }
        const float V = std::max(0.f,In.Speed), Tar = In.Touch*(1-In.Grass);
        const float RoadTo = Tar*std::pow(V/28,1.6f), WindTo = std::pow(std::max(0.f,In.Air)/28,2.7f);
        const float SprayTo = Tar*Synth::Smooth(.05f,.7f,In.Wet)*std::pow(V/20,1.4f);
        // Hollow notes of the tyres rise a little as the tread meets the road faster.
        const float Tread = 640+7.5f*std::min(V,60.f);
        for (int I=0; I<Count; ++I)
        {
            Level += (In.Gain-Level)*.0012f;
            Cabin += (In.Cabin-Cabin)*.001f;
            Shut += (In.Shut-Shut)*.001f;
            Road += (RoadTo-Road)*.0005f;
            Wind += (WindTo-Wind)*.0003f;
            Spray += (SprayTo-Spray)*.0005f;
            Rain += (In.Rain-Rain)*.0002f;
            Wipe += (In.Wipe-Wipe)*.003f;
            Blows.Step(Dice);
            const float W1 = Dice.Next(), W2 = Dice.Next();
            // The surface is never the same twice: patches, seams and coarse chippings pass underneath.
            Patch += (Dice.Next()-Patch)*.00022f; Seam += (Dice.Next()-Seam)*.0022f;
            const float Coarse = std::max(.35f,1+17*Patch+3.2f*Seam);
            const float Wheel = 1+.05f*Synth::Sine(Synth::Turn(Round,V/2.02f));
            Gust += (Dice.Next()-Gust)*.00006f; Flap += (Dice.Next()-Flap)*.0012f;
            const float Blow = std::max(.3f,1+26*Gust+3*Flap);

            const float Hum = R1.Run(W1,Tread*.42f,1.1f)*.75f+R2.Run(W1,Tread,.9f)*1.25f+R3.Run(W1,Tread*2.1f,1.1f)*.45f;
            const float Sizzle = M9.Run(S1.Run(W2,2700,1.2f)*1.1f+S2.Run(W1,5200,1.2f)*.7f,6500);
            float Outside = Road*M3.Run(Hum,2600)*Coarse*Wheel*.56f+Spray*Sizzle*(1+2*Seam)*.40f+Wind*O1.Run(W2,520,1.4f)*.16f*Blow;
            float Inside = 0;
            const float Lash = Blows.Push[Door]!=0 || Blows.Busy ? 1.f : 0.f;
            Ring = Lash>0 ? 1.f : Ring*.9999f;
            float Struck[Bodies] = {};
            if (Ring>.01f) for (int B=0; B<Bodies; ++B) Struck[B] = Body[B].Run(Blows.Push[B]);
            Outside += (Struck[Door]+Struck[Latch]*.6f)*.55f+Struck[Axle]*.5f;
            if (Rain>.002f) Outside += Roof.Run(420*Rain)*.04f;
            if (Cabin>.001f)
            {
                // The shell passes little above 400 Hz. Suspension, floor and the air in the tyres each add their own note.
                const float Floor = C1.Run(W1,44,.8f)*1.15f+C2.Run(W1,92,.8f)*1.05f+C3.Run(W1,212,.16f)*1.0f+C4.Run(W2,340,1.2f)*.62f+C5.Run(W2,820,1.3f)*.20f;
                const float Rush = A1.Run(W2,310,1.3f)*.95f+A2.Run(W1,900,1.3f)*.52f+A3.Run(W2,2300,1.2f)*.20f+A4.Run(W1,5200,1.2f)*.055f;
                const float Arch = N1.Run(W1,1250,1.2f)*(1+6*Seam)*.42f+N2.Run(W2,2900,1.2f)*.13f+N3.Run(W1,260,1.f)*.35f;
                Inside = Road*M5.Run(M4.Run(Floor,380),700)*Coarse*Wheel*.62f+Wind*M7.Run(M6.Run(Rush,1100),2600)*Blow*.27f+Spray*M8.Run(Arch,2800)*.17f;
                if (Rain>.002f) Inside += Roof.Run(520*Rain)*.075f+Screen.Run((260+34*std::min(In.Air,45.f))*Rain)*.045f;
                // Wiper motor under the scuttle and rubber drawn over wet glass.
                if (Wipe>.002f)
                    Inside += Wipe*(.0065f*Synth::Sine(Synth::Turn(P1,82+20*Wipe))+.0035f*Synth::Sine(Synth::Turn(P2,(82+20*Wipe)*7.03f))
                        +G1.Run(W2,1150+350*Wipe,.7f)*.016f*(1+4*Seam)+G2.Run(W1,420,1.f)*.014f);
                Inside += Struck[Relay]*.055f+Struck[Lever]*.20f+Struck[Ratchet]*.085f+Struck[Door]*.55f+Struck[Latch]*.30f+Struck[Axle]*.85f;
            }
            float S = Away.Run(Outside,In.Distance,2.f/Count);
            const float Dull = M2.Run(M1.Run(S,650),650);
            S += (Dull*.8f+S*.03f-S)*Shut;
            S += (Inside-S)*Cabin;
            Out[I] = .9f*Synth::Limit(S*Level*1.1f);
        }
    }

private:
    enum EBody { Relay, Lever, Ratchet, Door, Latch, Axle, Bodies };
    void Listen(const FInput& In)
    {
        auto New = [this](int What,int Now) { const bool Fresh = Known && Now!=Heard[What]; Heard[What] = Now; return Fresh; };
        if (New(0,In.Ticks)) Blows.Add(Relay,0,Dice.Range(.9f,1.1f),.12f);
        if (New(1,In.Tocks)) { Blows.Add(Relay,0,Dice.Range(.6f,.75f),.16f); }
        if (New(2,In.Turns)) { Blows.Add(Lever,0,.10f,6); Blows.Add(Lever,.012f,.05f,2); }
        if (New(3,In.Shifts))
        {
            // Out of one gate, across, into the next.
            Blows.Add(Lever,0,.30f,2.2f); Blows.Add(Ratchet,.002f,.10f,.4f);
            Blows.Add(Lever,Dice.Range(.10f,.13f),.85f,3.f); Blows.Add(Ratchet,.118f,.22f,.35f);
        }
        if (New(4,In.Tugs)) for (int K=0; K<6; ++K) { const float T = .02f+.036f*K+.0012f*K*K; Blows.Add(Ratchet,T+.004f*Dice.Next(),.55f+.07f*K,.25f); Blows.Add(Lever,T,.05f,2); }
        if (New(5,In.Drops)) { Blows.Add(Ratchet,0,.35f,.3f); Blows.Add(Lever,.13f,.75f,4); Blows.Add(Ratchet,.135f,.30f,.5f); }
        if (New(6,In.Opens)) { Blows.Add(Latch,0,.55f,.5f); Blows.Add(Latch,.028f,.85f,.8f); Blows.Add(Door,.03f,.10f,9); }
        if (New(7,In.Slams)) { Blows.Add(Door,0,1.f,7,.6f); Blows.Add(Latch,.006f,.75f,.9f); Blows.Add(Latch,.021f,.45f,.6f); Blows.Add(Door,.034f,.25f,9); }
        if (New(8,In.Knobs)) { Blows.Add(Relay,0,.8f,.35f); Blows.Add(Lever,.001f,.05f,1.5f); }
        if (In.Bump>.01f) { Blows.Add(Axle,0,In.Bump*.9f,7,.5f); Blows.Add(Axle,.07f,In.Bump*.35f,9,.5f); }
        Known = true;
    }
    bool Known = false;
    int Heard[9] = {};
    Synth::FNoise Dice{0x5EED1234u};
    Synth::TBlows<32,Bodies> Blows;
    Synth::TBody<5> Body[Bodies];
    Synth::FDrumming Roof, Screen;
    Synth::FBand R1, R2, R3, R4, S1, S2, O1, C1, C2, C3, C4, C5, A1, A2, A3, A4, N1, N2, N3, G1, G2;
    Synth::FSoft M1, M2, M3, M4, M5, M6, M7, M8, M9;
    Synth::FPath Away;
    float Level = 0, Cabin = 0, Shut = 0, Road = 0, Wind = 0, Spray = 0, Rain = 0, Wipe = 0, Ring = 0;
    float Patch = 0, Seam = 0, Gust = 0, Flap = 0, Round = 0, P1 = 0, P2 = 0;
};
