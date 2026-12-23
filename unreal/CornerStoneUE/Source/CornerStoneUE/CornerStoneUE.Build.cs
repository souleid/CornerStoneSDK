// Copyright 2025 souleid

using UnrealBuildTool;

public class CornerStoneUE : ModuleRules
{
	public CornerStoneUE(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
			}
			);

		// Layer1 stays private: its header is included only from .cpp files,
		// so game modules that use this plugin never see it.
		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"CornerStoneCore",
			}
			);

		// Layer1's download task calls libcurl. Link the engine's own copy
		// instead of bundling a second one, which would clash with it at
		// link time. libcurl does not bring its own dependencies into a
		// modular (editor) link, so OpenSSL, nghttp2 and zlib are listed too.
		// On iOS the engine has no libcurl, so the iOS build of Layer1 has to
		// carry its own.
		if (Target.Platform == UnrealTargetPlatform.Win64 ||
			Target.Platform == UnrealTargetPlatform.Linux ||
			Target.Platform == UnrealTargetPlatform.Mac ||
			Target.Platform == UnrealTargetPlatform.Android)
		{
			AddEngineThirdPartyPrivateStaticDependencies(Target, "libcurl", "OpenSSL", "nghttp2", "zlib");
		}
	}
}
