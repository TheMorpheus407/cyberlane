using UnrealBuildTool;
// Match flow, loading, camera, input; the only module that owns the client and hands its frame to the others.
// Design: docs/unreal/modules/Game.md. One file, one responsibility; registrants are found by Build/make_registries.py.
public class CyberlaneGame : ModuleRules {
  public CyberlaneGame(ReadOnlyTargetRules Target) : base(Target) {
    PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
    // Every file is built on its own, without a unity build.
    bUseUnity = false;
    CppStandard = CppStandardVersion.Cpp20;
    // Every file is compiled alone: no helper or using-directive of one file reaches another.
    bUseUnity = false;
    // The toolchain already fails on warnings (-Werror); shadowed variables and undefined identifiers in #if are raised to errors too. Implicit
    // double-to-float conversions stay allowed: Unreal's vectors are double and half its setters take float.
    CppCompileWarningSettings.ShadowVariableWarningLevel = WarningLevel.Error;
    CppCompileWarningSettings.UndefinedIdentifierWarningLevel = WarningLevel.Error;
    PrivateDependencyModuleNames.Add("Niagara");
    // The loading waits for the engine itself (Private/Flow/LoadWatch.cpp): the pipeline cache, the asset registry.
    PrivateDependencyModuleNames.AddRange(new string[] { "RHI", "RenderCore", "AssetRegistry" });
    // The pointer's hold in the window sets SDL's mouse rectangle itself on Linux (Private/Input/PointerHold.h), the
    // way the engine's own modules reach SDL (VulkanRHI, Slate).
    if (Target.IsInPlatformGroup(UnrealPlatformGroup.Linux)) AddEngineThirdPartyPrivateStaticDependencies(Target, "SDL3");
    PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "ApplicationCore", "SlateCore", "Slate", "CyberlaneNative", "Json", "CyberlaneSettings", "CyberlaneWorld", "CyberlaneFigures", "CyberlaneFx", "CyberlaneAudio", "CyberlaneUI" });
  }
}
