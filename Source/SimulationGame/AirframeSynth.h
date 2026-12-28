#pragma once
#include <algorithm>
#include <cmath>

// Noises of an airframe: flap drive, landing gear and its locks, and the wheels meeting the runway.
class FAirframeSynth
{
public:
    static constexpr float Rate = 48000;
    struct FInput
    {
        float Flaps = 0;        // 1 while the flaps run
        float Gear = 0;         // 1 while the legs move
        float Roll = 0;         // speed on the ground, m/s
        float Wind = 0;         // air rushing past the open wells and legs, 0..1
        float Slip[3] = {};     // left main, right main, nose: how far the tread lags behind the runway, 0..1
        int Locks = 0;          // counts up at every lock or door that shuts
        int Bumps = 0;          // counts up at every bogie that touches down
        float Bump = 0;         // how hard the last one was, 0..1
        float Cabin = 0;        // 1 heard on the flight deck
        float Gain = 1;
    };

    void Render(const FInput& In,float* Out,int Count)
    {
        if (!Known) { Known = true; HeardLocks = In.Locks; HeardBumps = In.Bumps; }
        if (In.Locks!=HeardLocks) { HeardLocks = In.Locks; LockAge = 0; }
        if (In.Bumps!=HeardBumps) { HeardBumps = In.Bumps; BumpAge = 0; Hard = In.Bump; }
        for (int I=0; I<Count; ++I)
        {
            constexpr float Step = 1/Rate;
            Gain += (In.Gain-Gain)*.0006f;
            Cabin += (In.Cabin-Cabin)*.0006f;
            // The motors take a moment to run up and down; their pitch follows.
            Flap += (In.Flaps-Flap)*(In.Flaps>Flap ? .00009f : .00016f);
            Gear += (In.Gear-Gear)*.0001f;
            Rush += (In.Wind-Rush)*.00005f;
            Taxi += (In.Roll-Taxi)*.0002f;
            const float White = Noise();

            // Hydraulic motor and the long drive shaft: a whine, its gears, and a slow beat between the wings.
            const float Pitch = 150+265*Flap;
            const float Beat = 1+.22f*std::sin(Turn(BeatPhase,3.1f));
            float Whine = std::sin(Turn(P1,Pitch))+.55f*std::sin(Turn(P2,Pitch*2.01f))+.32f*std::sin(Turn(P3,Pitch*5.03f))+.16f*std::sin(Turn(P4,Pitch*11));
            Whine = (Whine*.075f*Beat+Shaft.Run(White,Pitch*3.2f,.35f)*.05f)*Flap*Flap;

            // Pumps under load and the legs' rumble in the wind.
            const float Pump = (std::sin(Turn(P5,96+34*Gear))+.6f*std::sin(Turn(P6,(96+34*Gear)*3.02f)))*.05f*Gear*Gear;
            Low += (White-Low)*.012f;
            Lower += (Low-Lower)*.02f;
            const float Rumble = (Low-Lower)*1.15f*Rush;

            // Tyres and struts on the concrete, and the nose wheel over every joint of the slabs.
            float Ground = 0;
            if (Taxi>.2f)
            {
                const float Fast = std::pow(std::min(Taxi,85.f)/70,1.2f);
                Slab += Taxi/7.5f*Step;
                if (Slab>=1) { Slab -= 1; SlabAge = 0; }
                SlabAge += Step;
                const float Joint = std::exp(-SlabAge*34)*std::sin(6.2832f*(46+18*std::exp(-SlabAge*40))*SlabAge)*(.05f+.16f*Fast);
                Ground = (Truck[0].Run(White,58,.8f)*.75f+Truck[1].Run(White,125,.9f)*.35f)*.30f*Fast+Joint;
            }

            // Up and down locks: a hard knock with a metallic ring.
            float Knock = 0;
            if (LockAge<.7f)
            {
                Knock = std::exp(-LockAge*16)*std::sin(6.2832f*(58+26*std::exp(-LockAge*30))*LockAge)*.62f
                    +std::exp(-LockAge*38)*Latch.Run(White,640,.2f)*.22f+std::exp(-LockAge*24)*std::sin(6.2832f*417*LockAge)*.05f;
                LockAge += Step;
            }

            // Tyres dragged up to speed: a short bark that falls in pitch as the wheels catch up.
            float Bark = 0;
            for (int K=0; K<3; ++K)
            {
                Slip[K] += (std::clamp(In.Slip[K],0.f,1.f)-Slip[K])*(In.Slip[K]>Slip[K] ? .02f : .0012f);
                if (Slip[K]<.004f) continue;
                Wander[K] += (White-Wander[K])*.004f;
                const float Hz = (K==2 ? 1010.f : K ? 742.f : 705.f)*(.72f+.45f*Slip[K])*(1+1.3f*Wander[K]);
                Tread[K] += Hz*Step; Tread[K] -= std::floor(Tread[K]);
                const float Saw = Tread[K]<.8f ? Tread[K]*2.5f-1 : 1-(Tread[K]-.8f)*10;
                Bark += (Saw*.55f+White*.6f)*std::sqrt(Slip[K])*(K==2 ? .5f : 1.f);
            }
            Bark = Rubber[0].Run(Bark,1180,.5f)*.26f+Rubber[1].Run(Bark,2350,.42f)*.17f+Rubber[2].Run(Bark,480,.6f)*.12f;

            // The thud of the legs taking the weight.
            float Thud = 0;
            if (BumpAge<.9f)
            {
                Thud = Hard*(std::exp(-BumpAge*9)*std::sin(6.2832f*(31+22*std::exp(-BumpAge*22))*BumpAge)*.85f+std::exp(-BumpAge*26)*Low*2.2f);
                BumpAge += Step;
            }

            // On the flight deck the tyres are far below and behind the floor; the thud comes through it.
            Floor += (Bark-Floor)*.075f;
            const float Outside = Whine*1.25f+Pump+Rumble*.8f+Knock*.6f+Bark+Thud*.35f+Ground*.25f;
            const float Inside = Whine*.62f+Pump*.9f+Rumble+Knock+Floor*.62f+Thud+Ground;
            const float S = (Outside+(Inside-Outside)*Cabin)*Gain;
            Out[I] = std::tanh(S*1.1f)*.9f;
        }
    }

private:
    struct FBand
    {
        float L = 0, B = 0;
        float Run(float X,float Hz,float Damp)
        {
            const float F = 2*3.14159265f*Hz/Rate;
            L += F*B;
            const float H = X-L-Damp*B;
            B += F*H;
            return B;
        }
    };
    static float Turn(float& Phase,float Hz)
    {
        Phase += Hz/Rate;
        Phase -= std::floor(Phase);
        return Phase*6.2831853f;
    }
    float Noise() { Seed = Seed*1664525u+1013904223u; return float((Seed>>9)&0xFFFF)/32768.f-1.f; }

    unsigned Seed = 0x51f15eedu;
    bool Known = false;
    int HeardLocks = 0, HeardBumps = 0;
    float LockAge = 9, BumpAge = 9, Hard = 0, Gain = 0, Cabin = 0, Flap = 0, Gear = 0, Rush = 0, Low = 0, Lower = 0, Floor = 0;
    float P1 = 0, P2 = 0, P3 = 0, P4 = 0, P5 = 0, P6 = 0, BeatPhase = 0;
    float Slip[3] = {}, Tread[3] = {}, Wander[3] = {};
    float Taxi = 0, Slab = 0, SlabAge = 9;
    FBand Shaft, Latch, Rubber[3], Truck[2];
};
