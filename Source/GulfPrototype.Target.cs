using UnrealBuildTool;

public class GulfPrototypeTarget : TargetRules
{
    public GulfPrototypeTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Game;
        // Keep the same settings as the editor target.
#if UE_5_9_OR_LATER
        DefaultBuildSettings = BuildSettingsVersion.V8;
#else
        DefaultBuildSettings = BuildSettingsVersion.V7;
#endif
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
        ExtraModuleNames.Add("GulfPrototype");
    }
}
