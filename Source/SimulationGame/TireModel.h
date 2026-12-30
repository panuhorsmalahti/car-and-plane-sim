#pragma once

#include "CoreMinimal.h"

// Road-sport tyre (245/40 R18) in SI units: Pacejka-shaped combined slip with load
// sensitivity and relaxation length, a lumped thermal model (three tread zones,
// carcass, inflation gas), pressure, tread wear, graining, blistering, flat spots
// and wet running. Coefficients are estimates for this class of tyre, not test data.
namespace Tire
{
    constexpr float NominalLoad = 4000.f;          // N
    constexpr float ColdPressure = 2.3f;           // bar gauge at 20 C
    constexpr float HotPressure = 2.5f;            // best grip
    constexpr float NewDepth = 8.f;                // mm
    constexpr float PeakFriction = 1.20f;
    constexpr float PeakSlipRatio = .11f;

    // What the tyre is made of. Grip is against the road tyre; it works between Warm and Hot, in C at the tread.
    struct FCompound { const TCHAR* Name; float Grip, Warm, Hot, Wear, Water; };
    enum ECompound { Street, Soft, Medium, Hard, Wet, Compounds };
    inline const FCompound& Kind(int32 Compound)
    {
        static const FCompound All[] = {
            {TEXT("Road"),1.f,75,95,1.f,1.f},
            {TEXT("Soft"),1.10f,80,112,3.2f,1.30f},
            {TEXT("Medium"),1.07f,84,118,2.f,1.25f},
            {TEXT("Hard"),1.04f,88,126,1.2f,1.20f},
            {TEXT("Wet"),1.f,45,72,1.7f,.45f}};
        return All[FMath::Clamp(Compound,0,int32(Compounds)-1)];
    }

    struct FState
    {
        int32 Compound = Street;
        float Fill = 1;                            // gas put in, against the standard cold pressure
        float Tread[3] = {20,20,20};               // inner, middle, outer surface, C
        float Carcass = 20, Gas = 20;
        float Depth[3] = {NewDepth,NewDepth,NewDepth};
        float Graining = 0, Blister = 0, FlatSpot = 0, FlatAngle = 0;
        float DeflectX = 0, DeflectY = 0;          // contact patch carcass deflection, m
        float Leak = 1;                            // fraction of the original gas left
    };

    // Winter: the car wears studded winter tyres, whose compound stays soft in the cold.
    struct FEnvironment { float Air = 20, Road = 25, Water = 0, Soft = 0; bool Winter = false; float Use = 1; };     // Use multiplies the wear

    // What one wheel stands on, each from 0 to 1.
    struct FGround
    {
        float Water = 0, Pool = 0;     // a film, and standing water some 8 mm deep
        float Soft = 0;                // grass
        float Snow = 0, Ice = 0;       // share of the patch on packed snow and on ice
        float Cold = 0;                // degrees below freezing
        bool Winter = false;
        // How much of it gives way before the rubber does.
        float Loose() const { return FMath::Max(Soft,Snow); }
    };

    struct FForce { float X = 0, Y = 0, Trail = 0, SlipPower = 0; };

    inline float PressureBar(const FState& S)
    {
        return FMath::Max(0.f,(ColdPressure+1.013f)*S.Leak*S.Fill*(S.Gas+273.15f)/293.15f-1.013f);
    }
    inline float Depth(const FState& S) { return (S.Depth[0]+S.Depth[1]+S.Depth[2])/3.f; }
    inline float SurfaceTemp(const FState& S) { return (S.Tread[0]+S.Tread[1]+S.Tread[2])/3.f; }

    // Rubber is glassy when cold and greasy when overheated.
    inline float ThermalGrip(float T,bool Winter=false,float Warm=75,float TooHot=95)
    {
        // Winter rubber works from freezing, and turns greasy sooner.
        const float Cold = FMath::Clamp(((Winter ? 25.f : Warm)-T)/60.f,0.f,1.25f);
        const float Hot = FMath::Clamp((T-(Winter ? 60.f : TooHot))/85.f,0.f,1.f);
        return 1.f-.14f*FMath::Pow(Cold,1.5f)-.32f*Hot;
    }

    inline float AquaplaneSpeed(const FState& S)
    {
        // Horne's full-film speed, lowered as the grooves wear away.
        return 6.36f*FMath::Sqrt(FMath::Max(20.f,PressureBar(S)*100.f))/3.6f*(.7f+.3f*Depth(S)/NewDepth);
    }

    // Peak friction coefficient for the present condition of the tyre.
    inline float Friction(const FState& S,float Load,float Speed,const FGround& G)
    {
        const float Water = FMath::Max(G.Water,G.Pool);
        // In winter everyone is on studded tyres.
        const FCompound& Rubber = Kind(G.Winter ? int32(Street) : S.Compound);
        float Mu = PeakFriction*Rubber.Grip*FMath::Clamp(1.f-.10f*(Load/NominalLoad-1.f),.75f,1.08f);
        Mu *= ThermalGrip(.75f*SurfaceTemp(S)+.25f*S.Carcass,G.Winter,Rubber.Warm,Rubber.Hot)*(G.Winter ? .86f : 1.f);     // soft, open tread blocks
        const float Pressure = PressureBar(S);
        Mu *= FMath::Clamp(1.f-.05f*FMath::Square(Pressure-HotPressure),.6f,1.f);
        Mu *= (1.f-.08f*S.Graining)*(1.f-.12f*S.Blister);
        // Slicked rubber is fine in the dry until the belts show.
        const float Tread = Depth(S);
        if (Tread<1.f) Mu *= FMath::Lerp(.72f,1.f,FMath::Max(0.f,Tread));
        const float Grooves = FMath::Clamp((Tread-1.6f)/(NewDepth-1.6f),0.f,1.f);
        Mu *= 1.f-FMath::Min(.8f,Water*Rubber.Water*(.27f+.15f*(1.f-Grooves)));
        const float Full = AquaplaneSpeed(S);
        const float Film = FMath::SmoothStep(.75f*Full,1.25f*Full,Speed);
        // A film alone lifts the tyre only in part. Standing water does it fully.
        Mu *= 1.f-.75f*FMath::Min(1.f,Rubber.Water*FMath::Max(.4f*Water*Water*Water,G.Pool))*Film;
        const float Blocks = .8f+.2f*FMath::Min(Tread/NewDepth,1.f);
        // Grass shears off under a road tread long before the rubber gives way, and wet grass sooner.
        Mu = FMath::Lerp(Mu,FMath::Min(Mu,(.47f-.19f*Water)*Blocks),G.Soft);
        // Packed snow holds a winter tread at about .35. Ice is worst just below freezing, where it melts under the tyre.
        Mu = FMath::Lerp(Mu,FMath::Min(Mu,(G.Winter ? .36f : .22f)*Blocks),G.Snow);
        return FMath::Lerp(Mu,FMath::Min(Mu,(G.Winter ? .15f : .07f)+.006f*FMath::Clamp(G.Cold,0.f,15.f)),G.Ice*(1-.6f*G.Snow));
    }
    inline float Friction(const FState& S,float Load,float Speed,float Water)
    {
        FGround G; G.Water = G.Pool = Water;
        return Friction(S,Load,Speed,G);
    }

    // Magic Formula shape with its peak at a normalised slip of one.
    inline float Curve(float Slip,float C)
    {
        const float B = FMath::Tan(UE_PI/(2.f*C));
        return FMath::Sin(C*FMath::Atan(B*Slip));
    }

    inline float PeakSlipAngle(float Load)
    {
        return FMath::DegreesToRadians(6.6f*(.8f+.2f*Load/NominalLoad));
    }

    // Steady forces for a slip ratio and the tangent of the slip angle.
    inline void SteadyForce(float Mu,float Load,float Ratio,float TanAlpha,float& X,float& Y)
    {
        const float Sx = Ratio/PeakSlipRatio, Sy = TanAlpha/FMath::Tan(PeakSlipAngle(Load));
        const float S = FMath::Sqrt(Sx*Sx+Sy*Sy);
        if (S<1.e-6f) { X = Y = 0; return; }
        X = Mu*Load*Curve(S,1.6f)*Sx/S;
        Y = -Mu*Load*Curve(S,1.3f)*Sy/S;
    }

    // Force on the car in the wheel's frame. Vx and Vy are the hub's road velocity,
    // Spin the tread speed; Damping settles the patch near a standstill.
    inline FForce Contact(FState& S,float Load,float Vx,float Vy,float Spin,const FGround& G,float Dt,float Damping)
    {
        FForce Out;
        if (Load<1.f)
        {
            S.DeflectX = S.DeflectY = 0;
            return Out;
        }
        const float Speed = FMath::Abs(Vx);
        const float LongLength = .12f;
        const float LatLength = FMath::Clamp(.40f*Load/NominalLoad,.12f,.55f);
        const float SlipX = Spin-Vx;
        S.DeflectX = (S.DeflectX+SlipX*Dt)/(1.f+Speed*Dt/LongLength);
        S.DeflectY = (S.DeflectY+Vy*Dt)/(1.f+Speed*Dt/LatLength);
        S.DeflectX = FMath::Clamp(S.DeflectX,-3.f*LongLength,3.f*LongLength);
        S.DeflectY = FMath::Clamp(S.DeflectY,-1.5f*LatLength,1.5f*LatLength);
        const float Mu = Friction(S,Load,FMath::Sqrt(Vx*Vx+Vy*Vy),G);
        // The ground gives as well, so the peak comes at a larger slip.
        const float Give = 1.f/(1.f+.8f*G.Loose());
        SteadyForce(Mu,Load,Give*S.DeflectX/LongLength,Give*S.DeflectY/LatLength,Out.X,Out.Y);
        const float Slow = FMath::Clamp(1.f-Speed/2.f,0.f,1.f);
        Out.X += Damping*Slow*SlipX;
        Out.Y -= Damping*Slow*Vy;
        const float Limit = Mu*Load*1.02f;
        const float Total = FMath::Sqrt(Out.X*Out.X+Out.Y*Out.Y);
        if (Total>Limit) { Out.X *= Limit/Total; Out.Y *= Limit/Total; }
        // Pneumatic trail collapses as the patch starts to slide.
        const float Used = FMath::Abs(S.DeflectY/LatLength)/FMath::Tan(PeakSlipAngle(Load));
        Out.Trail = .035f*FMath::Max(0.f,1.f-Used/1.6f);
        Out.SlipPower = FMath::Abs(Out.X*SlipX)+FMath::Abs(Out.Y*Vy);
        return Out;
    }

    inline FForce Contact(FState& S,float Load,float Vx,float Vy,float Spin,float Water,float Dt,float Damping)
    {
        FGround G; G.Water = G.Pool = Water;
        return Contact(S,Load,Vx,Vy,Spin,G,Dt,Damping);
    }

    // Force to push standing water aside, N.
    inline float Ploughing(float Pool,float Speed) { return .45f*1000*.245f*.008f*Pool*Speed*Speed*FMath::Min(1.f,25/FMath::Max(1.f,Speed)); }

    inline float RollingResistance(const FState& S)
    {
        return .011f*FMath::Clamp(HotPressure/FMath::Max(.3f,PressureBar(S)),.9f,5.f);
    }

    // Heat and damage over a step. Side is -1 for a left wheel, +1 for a right one;
    // camber is to the road in degrees, negative leaning the top inboard.
    inline void Heat(FState& S,const FEnvironment& Env,float Load,float Speed,float SlipPower,float LateralForce,
        float Side,float Camber,float Spin,float BrakeTemp,float Dt)
    {
        const bool Down = Load>1.f;
        SlipPower *= 1.f-.8f*Env.Soft;   // most of the work goes into the turf
        const float Pressure = PressureBar(S);
        // How the load and the sliding work spread across the tread.
        const float Corner = Down ? FMath::Clamp(Side*LateralForce/(Load*PeakFriction),-1.f,1.f) : 0.f;
        const float Lean = FMath::Clamp(-Camber*.045f,-.2f,.25f);
        float Share[3] = {
            1.f+Lean+.45f*FMath::Max(0.f,Corner),
            1.f+FMath::Clamp((Pressure-HotPressure)*.22f,-.4f,.4f),
            1.f-Lean+.45f*FMath::Max(0.f,-Corner)};
        const float Sum = Share[0]+Share[1]+Share[2];
        for (float& Value : Share) Value /= Sum;

        const float Flex = Down ? RollingResistance(S)*Load*Speed : 0.f;
        const float AirSurface = .17f*(9.f+2.2f*FMath::Pow(Speed,.8f));
        const float RoadContact = Down ? 4.f*(1.f+9.f*Env.Water) : 0.f;
        float ToCarcass = 0;
        for (int32 I=0; I<3; ++I)
        {
            const float Inward = 24.f*(S.Tread[I]-S.Carcass);
            float Power = .55f*SlipPower*Share[I]-Inward-AirSurface*(S.Tread[I]-Env.Air)*(1.f+2.5f*Env.Water)
                -(Down ? RoadContact*Share[I]*3.f*(S.Tread[I]-Env.Road) : 0.f);
            Power += 12.f*(S.Tread[(I+1)%3]+S.Tread[(I+2)%3]-2.f*S.Tread[I]);
            S.Tread[I] += Power*Dt/1100.f;
            ToCarcass += Inward;
        }
        const float ToGas = 30.f*(S.Carcass-S.Gas);
        S.Carcass += (ToCarcass+Flex-ToGas-(5.f+.5f*Speed)*(S.Carcass-Env.Air))*Dt/10500.f;
        // Brake heat soaks through the wheel into the inflation gas.
        S.Gas += (ToGas+1.4f*(BrakeTemp-S.Gas)-(3.f+.35f*Speed)*(S.Gas-Env.Air))*Dt/3500.f;

        // Tread wear follows sliding energy and climbs steeply when overheated.
        for (int32 I=0; I<3; ++I)
        {
            const float Hot = 1.f+FMath::Max(0.f,S.Tread[I]-Kind(S.Compound).Hot-5.f)/35.f;
            const float Work = SlipPower*Share[I]*3.f*Dt;
            const float Rolling = Down ? 2.2e-7f*Speed*Dt*Share[I]*3.f : 0.f;
            S.Depth[I] = FMath::Max(0.f,S.Depth[I]-Work*(6.4f/1.5e8f)*Hot*(Env.Winter ? 1.f : Kind(S.Compound).Wear)*Env.Use*(1.f+S.Graining+2.f*S.Blister)-Rolling);
        }
        const float Surface = SurfaceTemp(S);
        // Sliding a cold tyre tears the surface into grains; warm rolling cleans it up.
        if (Surface<55.f && Env.Water<.2f) S.Graining += FMath::Max(0.f,SlipPower-4000.f)*Dt*4.e-7f*(55.f-Surface)/30.f;
        else S.Graining -= Dt*(Surface>65.f ? .006f : .001f)*(Speed>5.f ? 1.f : 0.f);
        S.Graining = FMath::Clamp(S.Graining,0.f,1.f);
        const float Excess = FMath::Max(S.Carcass-115.f,0.f)+FMath::Max(Surface-160.f,0.f);
        S.Blister = FMath::Min(1.f,S.Blister+Excess*Dt*.0004f);

        // A locked wheel grinds one spot flat.
        if (Down && Speed>3.f && FMath::Abs(Spin)<.15f*Speed)
        {
            if (S.FlatSpot<.02f) S.FlatAngle = 0;
            S.FlatSpot = FMath::Min(1.f,S.FlatSpot+SlipPower*Dt/5.e5f);
        }
    }

    inline void Reset(FState& S,float Air)
    {
        const int32 Compound = S.Compound;
        const float Fill = S.Fill;
        S = FState();
        S.Compound = Compound;
        S.Fill = Fill;
        for (float& T : S.Tread) T = Air;
        S.Carcass = S.Gas = Air;
    }
}
