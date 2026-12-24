using UnrealBuildTool;

public class PalmClips : ModuleRules
{
    public PalmClips(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        bUseUnity = false;
        PublicIncludePaths.Add(ModuleDirectory);        // the header lies beside the source
        PublicDependencyModuleNames.Add("Core");
        PrivateDependencyModuleNames.AddRange(new[] { "CoreUObject", "Engine", "RenderCore", "RHI", "Slate", "SlateCore" });
        PrivateDependencyModuleNames.AddRange(new[] { "AudioMixer", "AudioMixerCore", "NonRealtimeAudioRenderer", "SignalProcessing" });     // sound without a loudspeaker

        if (target.Platform == UnrealTargetPlatform.Mac)
        {
            // The pictures are drawn straight into the memory the system's own encoder reads.
            PrivateDependencyModuleNames.Add("MetalRHI");
            AddEngineThirdPartyPrivateStaticDependencies(target, "MetalCPP");
            PublicFrameworks.AddRange(new[] { "AVFoundation", "AudioToolbox", "CoreMedia", "CoreVideo", "VideoToolbox" });
        }
    }
}
