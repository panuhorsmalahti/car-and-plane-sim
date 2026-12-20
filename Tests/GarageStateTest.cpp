#include "../Source/SimulationGame/GarageState.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>

int main()
{
    for (int Hz : {30, 60, 144})
    {
        FGarageState Door;
        assert(!Door.OpenRequested && Door.Offset == 0);
        Door.OpenRequested = true;
        for (int Frame = 0; Frame < Hz; ++Frame) Door.Advance(1.f / Hz, false);
        assert(Door.Offset > 159.99f && Door.Offset < 160.01f);
        Door.OpenRequested = false;
        Door.Advance(0.5f, false);
        assert(Door.Offset > 79.99f && Door.Offset < 80.01f);
        Door.Advance(0.1f, true);
        assert(Door.OpenRequested && Door.Offset > 95.99f);
        Door.Advance(4, false);
        assert(Door.Offset == FGarageState::Travel);
        Door.OpenRequested = false;
        Door.Advance(1, true);
        assert(Door.OpenRequested && Door.Offset == FGarageState::Travel);
        Door.OpenRequested = false;
        Door.Advance(4, false);
        assert(Door.Offset == 0);
    }
    std::puts("Garage state passed at 30, 60 and 144 Hz");
}
