// Copyright 2025 souleid

using System.IO;
using UnrealBuildTool;

// Prebuilt Layer1: one public header (Include/src/cornerstonesdkcore.h) and
// a static library per platform. Run tools/copy_headers_and_libs.py to
// refresh both. Windows libs must be built with /MD to match the engine CRT.
public class CornerStoneCore : ModuleRules
{
	public CornerStoneCore(ReadOnlyTargetRules Target) : base(Target)
	{
		Type = ModuleType.External;

		PublicIncludePaths.Add(Path.Combine(ModuleDirectory, "Include"));

		string LibPath = Path.Combine(ModuleDirectory, "Lib");

		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			PublicAdditionalLibraries.Add(Path.Combine(LibPath, "x64", "CornerStoneSDK.lib"));
		}
		else if (Target.Platform == UnrealTargetPlatform.Mac)
		{
			PublicAdditionalLibraries.Add(Path.Combine(LibPath, "Mac", "libCornerStoneCore.a"));
		}
		else if (Target.Platform == UnrealTargetPlatform.Android)
		{
			PublicAdditionalLibraries.Add(Path.Combine(LibPath, "Android", "arm64-v8a", "libcornerstone.a"));
		}
		else if (Target.Platform == UnrealTargetPlatform.IOS)
		{
			PublicAdditionalLibraries.Add(Path.Combine(LibPath, "IOS", "libcornerstone.a"));
		}
	}
}
