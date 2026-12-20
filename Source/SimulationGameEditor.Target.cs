using UnrealBuildTool;

public class SimulationGameEditorTarget : TargetRules
{
    public SimulationGameEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        ExtraModuleNames.Add("SimulationGame");
    }
}
