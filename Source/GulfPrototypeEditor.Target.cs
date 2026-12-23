using UnrealBuildTool;

public class GulfPrototypeEditorTarget : TargetRules
{
    public GulfPrototypeEditorTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Editor;
        // The editor shares the engine's own binaries, so ask for the settings those were built with: older ones make UBT rebuild engine modules.
#if UE_5_9_OR_LATER
        DefaultBuildSettings = BuildSettingsVersion.V8;
#else
        DefaultBuildSettings = BuildSettingsVersion.V7;
#endif
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
        ExtraModuleNames.Add("GulfPrototype");
    }
}
