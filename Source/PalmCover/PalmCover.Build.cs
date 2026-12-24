using UnrealBuildTool;

public class PalmCover : ModuleRules
{
    public PalmCover(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        bUseUnity = false;
        PublicIncludePaths.Add(ModuleDirectory);        // the header lies beside the source
        RuntimeDependencies.Add("$(ProjectDir)/docs/palm-heat.png", StagedFileType.NonUFS);
        PublicDependencyModuleNames.AddRange(new[] { "Core", "SlateCore" });
        PrivateDependencyModuleNames.AddRange(new[] { "CoreUObject", "Engine", "ImageCore", "MoviePlayer", "Slate" });
    }
}
