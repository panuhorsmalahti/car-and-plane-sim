using UnrealBuildTool;

public class SimulationGameTarget : TargetRules
{
    public SimulationGameTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        ExtraModuleNames.Add("SimulationGame");
    }
}
