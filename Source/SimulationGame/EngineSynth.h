#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// The RB26DETT heard from its gas flow. Each cylinder sends its own exhaust pulse in the firing
// order 1-5-3-6-2-4 down one of two manifolds (front three, rear three), through that manifold's
// turbo, and the two streams join in one exhaust with a silencer. Intake, valve gear, both turbos,
// the recirculation valve, starter and the listener's position are separate layers.
// Plain C++ without engine types, so it can be rendered and measured outside the game.
struct FEngineSynth
{
    static constexpr float Rate = 48000;
    struct FInput
    {
        float Rpm = 900, Load = 0;      // crankshaft speed; throttle 0..1
        bool Running = true, Cranking = false;
        float Broken = 0;               // crash damage: missed firings
        float Gain = 1;
        float Cabin = 0;                // 1 sitting in this car
        float Shut = 0;                 // 1 listening from inside another car
        float Behind = 1;               // 0 in front of the car, 1 behind it
        float Distance = 7;             // metres to the listener; its change is the Doppler shift
    };
    struct FLayers { float Exhaust = 0, Intake = 0, Valves = 0, Turbo = 0, Vent = 0, Starter = 0; } Layer;
    float Spin = 0;                     // turbo shafts, share of full speed
    float Charge = 0;                   // boost waiting between compressor and throttle

    FEngineSynth()
    {
        Air.assign(16384,0);
        for (auto& D : Delay) D.assign(1024,0);
        Room.assign(8192,0);
        for (int I=0; I<=1024; ++I) Hump[I] = std::pow(std::sin(Pi*I/1024.f),2.f);
        const float Modes[Rings][3] = {{640,9,.8f},{1130,11,1.f},{1840,13,.7f},{2950,14,.5f},{4300,14,.25f}};
        for (int I=0; I<Rings; ++I) { Ring[I].Tune(Modes[I][0],Modes[I][1]); RingGain[I] = Modes[I][2]; }
        Plenum[0].Tune(185,2.2f); Plenum[1].Tune(410,2.6f); Plenum[2].Tune(830,2.4f);
        Drone.Tune(118,1.6f); Boom[0].Tune(78,2.f); Boom[1].Tune(152,2.4f);
    }

    void Render(const FInput& In,float* Out,int Count)
    {
        // Targets that only change between blocks.
        // A car that appears with its engine running has been idling for a while.
        if (Clock==0 && In.Running) { Rpm = RpmLag = In.Rpm; WasRunning = true; }
        if (In.Running && !WasRunning) { Flare = 650; }
        WasRunning = In.Running;
        if (!In.Running && !In.Cranking && Rpm<40 && Loud<1e-4f && Spin<.02f)
        {
            std::fill(Out,Out+Count,0.f);
            return;
        }
        const float Wanted = In.Running ? In.Rpm+Flare : In.Cranking ? 215.f : 0.f;
        const float RpmRate = In.Running ? Pole(.022f) : In.Cranking ? Pole(.06f) : Pole(.28f);
        const float LoadTo = In.Running ? std::clamp(In.Load,0.f,1.f) : 0.f;
        const float Far = std::clamp(In.Distance,0.f,110.f)*Rate/343;
        if (std::fabs(Far-Path)>Rate*.03f+Count*.4f) Path = Far;     // the view jumped
        const float Haze = Pole(1/(2*Pi*(16000/(1+In.Distance/45))));
        const float Wall = Pole(1/(2*Pi*650.f));
        const float PathStep = std::clamp((Far-Path)/Count,-.35f,.35f);
        const float SlowGain = Pole(.02f);

        for (int I=0; I<Count; ++I)
        {
            constexpr float Dt = 1/Rate;
            Gain += (In.Gain-Gain)*SlowGain;
            Cabin += (In.Cabin-Cabin)*SlowGain;
            Shut += (In.Shut-Shut)*SlowGain;
            Behind += (In.Behind-Behind)*SlowGain;
            Flare -= Flare*Dt/.45f;
            RpmLag += (Wanted-RpmLag)*RpmRate;
            // The crank slows against each compression, most at cranking speed.
            Rpm += (RpmLag-Rpm)*RpmRate;
            Load += (LoadTo-Load)*.0009f;
            const float Turn = Rpm/8000;
            const float White = Noise(), Grey = Noise();

            // Fuel cut at the limiter.
            if (Rpm>7900 && Load>.5f) { Limit += Dt; if (Limit>.105f) Limit = 0; } else Limit = 0;
            const bool Cut = Limit>.055f;
            Heat += (Load-Heat)*Dt/1.6f;

            // Combustion is never quite even, so neither is the note.
            Shiver += (White-Shiver)*.0016f;
            Cycle += Rpm/120*Dt*(1+(.07f+.14f*(1-Turn))*Shiver);
            if (Cycle>=1) Cycle -= 1;
            int Slot = std::min(5,int(Cycle*6));
            // Runners differ in length, so the pulses do not arrive perfectly evenly.
            if (Cycle*6-Slot<Lag[Slot]*(.6f+.8f*Turn)+Uneven) Slot = (Slot+5)%6;
            if (Slot!=Fired)
            {
                Fired = Slot;
                Uneven = .014f*(.5f+.5f*Noise());
                Fire(Slot,In,Cut);
            }
            // Blowdown, then the piston pushing the rest out over a third of the cycle.
            const float Drop = 1-Dt/(.0006f+2.6f/std::max(Rpm,150.f));
            const float Rise = 1-Dt/(.00012f+.10f/std::max(Rpm,150.f));
            float Bank[2] = {0,0}, Suck = 0;
            for (int K=0; K<6; ++K)
            {
                Fall[K] *= Drop; Climb[K] *= Rise;
                float X = Cycle-K/6.f; if (X<0) X += 1;
                float Gas = Fall[K]-Climb[K];
                if (X<.34f) Gas += Push[K]*Hump[int(X*(1024/.34f))];
                Bank[K&1] += Gas;
                float Y = X+.42f; if (Y>=1) Y -= 1;
                if (Y<.32f) Suck += Breath[K]*Hump[int(Y*(1024/.32f))];
            }
            Suck *= std::min(1.f,Rpm/400);      // a standing engine draws no air
            // Manifolds of slightly different length with a turbine at the end of each.
            const float SpinTo = std::clamp(Turn*(.16f+1.25f*Load)*(In.Running && !Cut ? 1.f : .4f),0.f,1.f);
            Spin += (SpinTo-Spin)*Dt/(SpinTo>Spin ? .42f : 1.25f);
            const float Vane = .20f+.30f*Load;
            float Gas = 0;
            for (int B=0; B<2; ++B)
            {
                const float Echo = Tap(Delay[B],B ? 83 : 67);
                const float P = Bank[B]-.42f*Echo;
                Delay[B][Clock&1023] = P;
                Turbine[B] += (P-Turbine[B])*Vane;
                Gas += Turbine[B]*(B ? .58f : 1.f);
            }
            // Hot dense pulses steepen on their way and drag turbulence with them.
            const float Mean = (Slow += (Gas-Slow)*.002f, Gas-Slow);
            Gale += (White-Gale)*.33f;
            Draft += (Gale-Draft)*.045f;
            const float Rush = (Gale-Draft)*std::fabs(Gas)*(.42f+.46f*Load);
            float Wave = Mean*(1+(.12f+.42f*Load)*Mean)+Rush;
            Wave = Wave/(1+.22f*std::fabs(Wave));
            // Front pipe and tail pipe reflect at their ends; the silencer sits between them.
            const float Back1 = (Damp1 += (Tap(Delay[2],251)-Damp1)*.30f, Damp1);
            const float P1 = Wave-.46f*Back1;
            Delay[2][Clock&1023] = P1;
            Box1 += (P1-Box1)*(.13f+.20f*Load);
            Box2 += (Box1-Box2)*(.17f+.26f*Load);
            const float Quiet = Box2+.11f*(1+Load)*P1;
            const float Back2 = (Damp2 += (Tap(Delay[3],158)-Damp2)*.42f, Damp2);
            const float P2 = Quiet-.38f*Back2;
            Delay[3][Clock&1023] = P2;
            // An open end passes high notes on better than low ones.
            High += (P2-High)*.016f; Edge += (P2-Edge)*.10f;
            const float Tail = ((P2-High)*1.0f+(P2-Edge)*.9f)*(.85f+.75f*Turn)+Drone.Run(P2)*.22f;

            // Six throttle bodies and one plenum.
            const float Open = .10f+.90f*Load;
            const float Pull = (SlowSuck += (Suck-SlowSuck)*.003f, Suck-SlowSuck);
            Hiss += (Grey-Hiss)*.20f;
            const float Gulp = Pull+Hiss*Suck*1.5f;
            const float Intake = 2.2f*Open*(Plenum[0].Run(Gulp)*1.1f+Plenum[1].Run(Gulp)*1.2f+Plenum[2].Run(Gulp)*.75f);

            // Valve gear and block, struck by every firing and every valve.
            const float Beats = Cycle*12;
            const int Tick = int(Beats);
            float Strike = Knock; Knock = 0;
            if (Tick!=Ticked) { Ticked = Tick; Strike += (.10f+.55f*Turn*Turn)*(1+.35f*Noise())*(Rpm>60); }
            float Metal = 0;
            for (int R=0; R<Rings; ++R) Metal += Ring[R].Run(Strike)*RingGain[R];
            Metal += (White-Gale)*.035f*Turn*Turn;

            // Shaft whistle: slight imbalance once a turn, two shafts never quite in step.
            Wander += (Grey-Wander)*.00012f;
            const float Shaft = 260+2350*Spin;
            Whine[0] = Wrap(Whine[0]+Shaft*(1+.5f*Wander)*Dt);
            Whine[1] = Wrap(Whine[1]+Shaft*(1.017f-.6f*Wander)*Dt);
            const float Song = (Wave1(Whine[0])+.8f*Wave1(Whine[1]))*Spin*Spin*(.35f+.65f*Load);
            const float Blow = Hush.Run(White,1500+3100*Spin,.75f)*Spin*Spin*Spin*(.12f+.88f*Load);
            // Boost piles up behind a closing throttle and goes back to the inlet through the valve.
            Charge += (Spin*Load-Charge)*Dt/(Load*Spin>Charge ? .10f : .30f);
            Settle += (Load-Settle)*Dt/.09f;
            Rest += Dt;
            if (Settle-Load>.28f && Charge>.30f && Rest>.35f) { Vent = Charge; Rest = 0; Charge *= .3f; }
            Vent -= Vent*Dt/.17f;
            Flutter = Wrap(Flutter+(17+13*Vent)*Dt);
            const float Puff = Vent>.003f ? Valve.Run(Grey,1300+2300*Vent,.9f)*Vent*(.75f+.4f*Wave1(Flutter)) : 0.f;

            // Starter motor, slowing against each compression.
            Crank += ((In.Cranking ? 1.f : 0.f)-Crank)*.0012f;
            float Whirr = 0;
            if (Crank>.001f)
            {
                const float Strain = 1-.16f*Hump[int(Wrap(Cycle*6)*1023)];
                Gear = Wrap(Gear+455*Strain*(.4f+.6f*std::min(1.f,Rpm/215))*Dt);
                Whirr = Crank*(Wave1(Gear)*.5f+Wave1(Wrap(Gear*2))*.35f+Wave1(Wrap(Gear*5))*.18f+Gale*.35f)*(1.25f-Strain*.5f);
            }

            // Where the listener is decides the mix.
            const float Exhaust = Tail*1.0f, Turbo = Song*.085f+Blow*.55f, Relief = Puff*2.6f;
            const float Outside = Exhaust*(.42f+.58f*Behind)+Intake*(.50f-.40f*Behind)
                +Metal*(.42f-.32f*Behind)+(Turbo+Relief)*(1.15f-.35f*Behind)+Whirr*(.30f-.14f*Behind);
            float Heard = Outside;
            if (Cabin>.001f)
            {
                // Bulkhead and floor pass low notes; the cabin rings on two of them.
                Floor1 += (Exhaust-Floor1)*.055f; Floor2 += (Floor1-Floor2)*.075f;
                const float Front = Intake*.62f+Metal*.34f+Turbo*.75f+Relief*.80f+Whirr*.22f;
                Dash += (Front-Dash)*.26f;
                const float Inside = Floor2*.95f+Exhaust*.05f+(Boom[0].Run(Floor2)+Boom[1].Run(Floor2))*.32f+Dash*1.05f;
                Heard = Outside+(Inside-Outside)*Cabin;
            }
            Layer = {Exhaust,Intake,Metal,Turbo,Relief,Whirr};

            // Sound takes time to arrive, so a passing car changes pitch by itself.
            Air[Clock&16383] = Heard;
            Path += PathStep;
            const float Whole = std::floor(Path), Part = Path-Whole;
            const uint32_t Late = Clock-uint32_t(Whole);
            float S = Air[Late&16383]*(1-Part)+Air[(Late-1)&16383]*Part;
            Dust += (S-Dust)*Haze;
            S = Dust;
            // A little echo from the ground and what stands around.
            const float Wet = RoomTap(1487)*.34f+RoomTap(2371)*.27f+RoomTap(3911)*.24f+RoomTap(6143)*.19f;
            Murk += (S+Wet*.55f-Murk)*.22f;
            Room[Clock&8191] = Murk;
            S += Wet*.20f*(1-Cabin);
            Pane1 += (S-Pane1)*Wall; Pane2 += (Pane1-Pane2)*Wall;
            S += (Pane2*.8f+S*.04f-S)*Shut;
            S *= Gain;
            // Ears and microphones give way before the loudest peaks do.
            S = .27f*S/(1+.42f*std::fabs(S));
            Loud += (std::fabs(S)-Loud)*.0004f;
            Out[I] = S;
            ++Clock;
        }
    }

private:
    static constexpr float Pi = 3.14159265f;
    static constexpr int Rings = 5;
    static float Pole(float Seconds) { return 1-std::exp(-1/(std::max(Seconds,1e-6f)*Rate)); }
    static float Wrap(float X) { return X-std::floor(X); }
    static float Wave1(float Turns)     // sine of a phase in whole turns, close enough by parabola
    {
        const float X = 2*Turns-1, Y = 4*X*(1-std::fabs(X));
        return -(.225f*(Y*std::fabs(Y)-Y)+Y);
    }
    struct FRing                        // band pass with unit gain at its peak
    {
        float A = 0, B1 = 0, B2 = 0, X1 = 0, X2 = 0, Y1 = 0, Y2 = 0;
        void Tune(float Hz,float Q)
        {
            const float W = 2*Pi*Hz/Rate, Alpha = std::sin(W)/(2*Q), Norm = 1/(1+Alpha);
            A = Alpha*Norm; B1 = 2*std::cos(W)*Norm; B2 = -(1-Alpha)*Norm;
        }
        float Run(float X)
        {
            const float Y = A*(X-X2)+B1*Y1+B2*Y2+1e-20f;
            X2 = X1; X1 = X; Y2 = Y1; Y1 = Y;
            return Y;
        }
    };
    struct FSweep                       // band pass whose pitch may move
    {
        float L = 0, B = 0;
        float Run(float X,float Hz,float Damp)
        {
            const float F = std::min(1.2f,2*Pi*Hz/Rate);
            L += F*B;
            B += F*(X-L-Damp*B);
            return B*Damp;
        }
    };
    float Tap(const std::vector<float>& D,uint32_t Back) const { return D[(Clock-Back)&1023]; }
    float RoomTap(uint32_t Back) const { return Room[(Clock-Back)&8191]; }
    float Noise() { Seed = Seed*1664525u+1013904223u; return float((Seed>>9)&0xFFFF)/32768.f-1.f; }

    void Fire(int K,const FInput& In,bool Cut)
    {
        // No two cylinders are quite alike, and no two firings either, least of all at idle.
        static constexpr float Own[6] = {1.00f,.95f,1.04f,.97f,1.02f,.93f};
        const float Slowly = std::clamp((2200-Rpm)/1400,0.f,1.f);
        const float Vary = 1+Noise()*(.045f+.12f*Slowly*(1-Load));
        const float Turn = Rpm/8000;
        float Burn = (.20f+.10f*Turn)+(.60f+.38f*Spin)*Load;
        bool Lit = In.Running && !Cut;
        if (In.Broken>.02f && Noise()*.5f+.5f<In.Broken*.4f) Lit = false;
        if (!Lit) Burn = In.Cranking ? .10f : .05f*std::min(1.f,Rpm/700);
        // Unburnt fuel lights in the hot pipe after a long pull.
        if (In.Running && Load<.08f && Rpm>3000 && Heat>.35f && Noise()>.88f) Burn += Heat*(.5f+.5f*std::fabs(Noise()));
        const float A = Burn*Own[K]*Vary*2.1f;
        Fall[K] += A; Climb[K] += A;
        Push[K] = A*.30f;
        Breath[K] = (.35f+.65f*Turn)*Own[5-K]*(1+.05f*Noise())*(Rpm>60);
        Knock = (.10f+.30f*Turn+.45f*Burn)*Vary;
    }

    static constexpr float Lag[6] = {.030f,.075f,.012f,.052f,.090f,.022f};
    std::vector<float> Air, Room, Delay[4];
    float Hump[1025];
    float Fall[6] = {}, Climb[6] = {}, Push[6] = {}, Breath[6] = {};
    FRing Ring[Rings], Plenum[3], Drone, Boom[2];
    FSweep Hush, Valve;
    float RingGain[Rings];
    uint32_t Seed = 0x26DE77u, Clock = 0;
    int Fired = -1, Ticked = -1;
    bool WasRunning = false;
    float Rpm = 0, RpmLag = 0, Load = 0, Flare = 0, Limit = 0, Heat = 0, Cycle = 0, Knock = 0, Loud = 0;
    float Turbine[2] = {}, Slow = 0, Gale = 0, Draft = 0, Damp1 = 0, Damp2 = 0, Box1 = 0, Box2 = 0, High = 0, Edge = 0;
    float SlowSuck = 0, Hiss = 0, Wander = 0, Whine[2] = {0,.37f}, Settle = 0, Rest = 1, Vent = 0, Flutter = 0, Shiver = 0, Uneven = 0, Crank = 0, Gear = 0;
    float Floor1 = 0, Floor2 = 0, Dash = 0, Dust = 0, Murk = 0, Pane1 = 0, Pane2 = 0;
    float Gain = 0, Cabin = 0, Shut = 0, Behind = 1, Path = 0;
};
