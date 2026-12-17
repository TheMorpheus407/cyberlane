using UnrealBuildTool;
// Effects: one runtime, one directory per figure, one file per ability.
// Design: docs/unreal/modules/Fx.md. One file, one responsibility; registrants are found by Build/make_registries.py.
public class CyberlaneFx : ModuleRules {
  public CyberlaneFx(ReadOnlyTargetRules Target) : base(Target) {
    PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
    CppStandard = CppStandardVersion.Cpp20;
    // Every file is compiled alone: no helper or
    // using-directive of one file reaches another.
    bUseUnity = false;
    // The toolchain already fails on warnings (-Werror); shadowed variables and undefined identifiers in #if are raised to errors too. Implicit
    // double-to-float conversions stay allowed: Unreal's vectors are double and half its setters take float.
    CppCompileWarningSettings.ShadowVariableWarningLevel = WarningLevel.Error;
    CppCompileWarningSettings.UndefinedIdentifierWarningLevel = WarningLevel.Error;
    // MeshDescription, StaticMeshDescription: a pool's unit shape becomes a static mesh by the engine's own build
    // (Runtime/MeshPools.cpp). ProceduralMeshComponent: the socket trails' strips (Runtime/SocketTrails.cpp).
    PrivateDependencyModuleNames.AddRange(new string[] { "MeshDescription", "StaticMeshDescription", "ProceduralMeshComponent" });
    PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "CyberlaneNative", "CyberlaneSettings", "CyberlaneWorld", "CyberlaneFigures" });
  }
}
