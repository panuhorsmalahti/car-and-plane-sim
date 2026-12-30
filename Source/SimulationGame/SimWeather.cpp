#include "SimWeather.h"

namespace
{
    constexpr float FrontCycle = 540;                 // seconds from one clear spell to the next
    constexpr double FrontPace = 2000;                // cm/s that the fronts move
    constexpr float Ploughed = .34f;             // snow left on winter roads: packed patches between bare wheel tracks
    const FVector2D Course(.80,.60);             // from the south-west

    FWeatherState Mix(const FWeatherState& A,const FWeatherState& B,float T)
    {
        auto L = [T](float X,float Y) { return FMath::Lerp(X,Y,T); };
        return {L(A.Rain,B.Rain),L(A.Mist,B.Mist),L(A.Wetness,B.Wetness),L(A.Pools,B.Pools),L(A.Snow,B.Snow),L(A.Road,B.Road),L(A.Ice,B.Ice)};
    }
}

const TCHAR* FSimWeather::Name() const
{
    static const TCHAR* Names[] = { TEXT("Auto"), TEXT("Shower"), TEXT("Fog"), TEXT("Clear") };
    return Frozen() && Mode==Shower ? TEXT("Snowfall") : Names[Mode];
}

const TCHAR* FSimWeather::SeasonName() const
{
    static const TCHAR* Names[] = { TEXT("Summer"), TEXT("Autumn"), TEXT("Winter"), TEXT("Spring") };
    return Names[Season];
}

void FSimWeather::SetSeason(ESeason To)
{
    if (To==Season) return;
    Season = To;
    auto Lay = [this](FWeatherState& S)
    {
        S.Snow = Frozen() ? .85f : 0.f;
        S.Road = Frozen() ? Ploughed : 0.f;
        S.Ice = Frozen() ? .8f : 0.f;
        if (Frozen()) S.Wetness = S.Pools = 0;
    };
    Lay(*this);
    for (FWeatherState& Cell : Cells) Lay(Cell);
}

// The same round of weather everywhere, at a time that depends on how far the front still has to come. Its edge is ragged.
FSimWeather::EMode FSimWeather::Due(FVector2D Place) const
{
    if (Mode!=Auto) return Mode;
    auto Ragged = [](FVector2D P) { return 55*FMath::Sin(P.X/310000+1.7*FMath::Sin(P.Y/470000))+35*FMath::Sin(P.Y/230000+P.X/520000); };
    const double Behind = FVector2D::DotProduct(Place-Origin,Course)/FrontPace+Ragged(Place)-Ragged(Origin);
    const double Time = FMath::Fmod(FMath::Fmod(Clock-Behind,double(FrontCycle))+FrontCycle,double(FrontCycle));
    return Time<180 ? Clear : Time<315 ? Shower : Time<390 ? Fog : Clear;
}

void FSimWeather::Step(FWeatherState& S,EMode Target,float Seconds) const
{
    const float Rate = Mode==Auto ? .05f : .32f;
    S.Rain = FMath::FInterpConstantTo(S.Rain,Target==Shower ? 1.f : 0.f,Seconds,Rate);
    S.Mist = FMath::FInterpConstantTo(S.Mist,Target==Fog ? 1.f : 0.f,Seconds,Rate);
    const float Falls = Frozen() ? 0 : S.Rain, Dries = (1-Falls)*(1-.85f*S.Mist);
    S.Wetness = FMath::Clamp(S.Wetness+Seconds*(Falls/14.f-Dries/85.f),0.f,1.f);
    // Hollows fill as long as it rains and stay wet for minutes after the road around them is dry.
    S.Pools = FMath::Clamp(S.Pools+Seconds*(Falls*S.Wetness/50.f-Dries/420.f),0.f,1.f);
    if (!Frozen()) return;
    S.Snow = FMath::Min(1.f,S.Snow+Seconds*S.Rain/300);
    // Snow settles in a minute or two. Traffic and ploughs then need longer to clear it.
    S.Road = S.Rain>.2f ? FMath::Min(1.f,S.Road+Seconds*S.Rain/110) : FMath::Max(Ploughed,S.Road-Seconds/260);
    // Freezing fog glazes what is bare; salt and sand slowly work on it.
    S.Ice = FMath::Clamp(S.Ice+Seconds*(S.Mist/90-(1-S.Mist)*(S.Ice>.8f ? 1.f/300 : 0)),0.f,1.f);
}

FWeatherState FSimWeather::At(FVector2D Place) const
{
    if (Mode!=Auto || Cells.IsEmpty()) return *this;
    const double U = FMath::Clamp((Place.X-South)/Square-.5,0.,Side-1.001), V = FMath::Clamp((Place.Y-West)/Square-.5,0.,Side-1.001);
    const int32 I = int32(U), J = int32(V);
    const float A = float(U-I), B = float(V-J);
    return Mix(Mix(Cells[J*Side+I],Cells[J*Side+I+1],A),Mix(Cells[(J+1)*Side+I],Cells[(J+1)*Side+I+1],A),B);
}

void FSimWeather::Advance(float Seconds,FVector2D Place)
{
    // Wherever the game starts, it starts fine.
    if (!Placed) { Placed = true; Origin = Last = Place; }
    Clock = FMath::Fmod(Clock+Seconds,FrontCycle);
    if (Mode!=Auto) Cells.Reset();
    else
    {
        if (Cells.IsEmpty()) { Cells.Init(*this,Side*Side); Next = 0; Waiting = 0; }
        // One row of squares after another, round in half a second or so.
        Waiting += Seconds;
        while (Waiting>=.02f)
        {
            Waiting -= .02f;
            for (int32 I=0; I<Side; ++I)
                Step(Cells[Next*Side+I],Due({South+(I+.5)*Square,West+(Next+.5)*Square}),.02f*Side);
            Next = (Next+1)%Side;
        }
    }
    Step(*this,Due(Place),Seconds);
    // On the way to another place its own weather and roads take over.
    if (const double Gone = FVector2D::Distance(Place,Last); Gone>1)
        static_cast<FWeatherState&>(*this) = Mix(*this,At(Place),FMath::Min(1.f,float(Gone/60000)));
    Last = Place;
}
