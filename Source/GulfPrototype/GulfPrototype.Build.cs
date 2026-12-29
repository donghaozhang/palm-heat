using System.IO;
using UnrealBuildTool;

public class GulfPrototype : ModuleRules
{
    public GulfPrototype(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        RuntimeDependencies.Add("$(ProjectDir)/Resources/PalmDetail/*.png", StagedFileType.NonUFS);
        RuntimeDependencies.Add("$(ProjectDir)/Resources/PalmDetail/Coast/*.jpg", StagedFileType.NonUFS);
        RuntimeDependencies.Add("$(ProjectDir)/Resources/PalmDetail/Arcade/*.phm", StagedFileType.NonUFS);
        RuntimeDependencies.Add("$(ProjectDir)/Resources/PalmDetail/Arcade/*.phv", StagedFileType.NonUFS);
        RuntimeDependencies.Add("$(ProjectDir)/Resources/PalmDetail/Arcade/Calima.txt", StagedFileType.NonUFS);
        RuntimeDependencies.Add("$(ProjectDir)/Resources/PalmDetail/Arcade/TreeGen-LICENSE.txt", StagedFileType.NonUFS);
        RuntimeDependencies.Add("$(ProjectDir)/Resources/PalmDetail/Arcade/*.pht", StagedFileType.NonUFS);
        RuntimeDependencies.Add("$(ProjectDir)/Resources/PalmDetail/Street/*", StagedFileType.NonUFS);
        RuntimeDependencies.Add("$(ProjectDir)/Resources/PalmDetail/Signs/*", StagedFileType.NonUFS);
        RuntimeDependencies.Add("$(ProjectDir)/Resources/PalmDetail/ShopDepth/*", StagedFileType.NonUFS);
        RuntimeDependencies.Add("$(ProjectDir)/Resources/PalmDetail/Cabin/*", StagedFileType.NonUFS);
        RuntimeDependencies.Add("$(ProjectDir)/Resources/PalmDetail/*.phc", StagedFileType.NonUFS);
        RuntimeDependencies.Add("$(ProjectDir)/Resources/PalmDetail/*.phr", StagedFileType.NonUFS);
        RuntimeDependencies.Add("$(ProjectDir)/Art/PalmDetail/*.png", StagedFileType.NonUFS);
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore" });
        PrivateDependencyModuleNames.AddRange(new[] { "SlateCore", "AnimGraphRuntime", "AnimationCore", "ImageCore" });

        PrivateDependencyModuleNames.AddRange(new[] { "GeometryCollectionEngine", "Chaos", "ChaosSolverEngine", "FieldSystemEngine" });
        PrivateDependencyModuleNames.Add("Niagara");
#if UE_5_9_OR_LATER
        // 5.9 moved the Cascade particle classes out of Engine into the Cascade plugin.
        PrivateDependencyModuleNames.Add("CascadeRuntime");
#endif

        // The picture over the start: its own module, loaded before this one. The films of what happens: another.
        PrivateDependencyModuleNames.AddRange(new[] { "PalmCover", "PalmClips", "Slate" });

        bUseUnity = false;

        PrivateDependencyModuleNames.Add("Landscape");

        PrivateDependencyModuleNames.AddRange(new[] { "MeshDescription", "StaticMeshDescription", "PhysicsCore" });

        // The frame times and the sound PalmPlaytest writes down.
        PrivateDependencyModuleNames.AddRange(new[] { "RenderCore", "RHI", "AudioMixer" });

        // The tables of the bought map: your own measurements (a folder git ignores) are found before the samples of the same names.
        foreach (string Folder in new[] { "Measured", "Samples" })
        {
            string Tables = Path.Combine(ModuleDirectory, Folder);
            if (Directory.Exists(Tables)) PrivateIncludePaths.Add(Tables);
        }
    }
}
