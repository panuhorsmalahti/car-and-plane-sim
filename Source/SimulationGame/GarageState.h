#pragma once

// Distances in centimetres. Retract the panel behind the right facade.
struct FGarageState
{
    static constexpr float Travel = 320.f;
    float Offset = 0.f;
    bool OpenRequested = false;

    void Advance(float Seconds, bool Occupied)
    {
        if (Occupied && Offset > 0.f) OpenRequested = true;
        const float Next = Offset + (OpenRequested ? 160.f : -160.f) * Seconds;
        Offset = Next < 0.f ? 0.f : (Next > Travel ? Travel : Next);
    }
};
