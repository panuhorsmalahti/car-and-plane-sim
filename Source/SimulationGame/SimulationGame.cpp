#include "SoundStage.h"
#include "Modules/ModuleManager.h"

class FSimulationModule final : public FDefaultGameModuleImpl
{
    virtual void StartupModule() override { FSoundStage::Install(); }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FSimulationModule, SimulationGame, "SimulationGame");
