using System.IO;
using UnrealBuildTool;
// native/ (C++ without the engine) as the Unreal modules see it: include root today, its libraries once they exist.
// The Unreal modules include only native/client/view/ (docs/unreal/modules/README.md).
public class CyberlaneNative : ModuleRules {
  public CyberlaneNative(ReadOnlyTargetRules Target) : base(Target) {
    Type = ModuleType.External;
    // In the repository: unreal/Cyberlane/Source/CyberlaneNative -> ../../../../native. In a project copy on the
    // build machine the tree is <copy>/Cyberlane and <copy>/native.
    foreach (string Up in new string[] { "../../../..", "../../.." }) {
      string Root = Path.GetFullPath(Path.Combine(ModuleDirectory, Up, "native"));
      if (!Directory.Exists(Path.Combine(Root, "client", "view"))) continue;
      PublicIncludePaths.Add(Root);
      // The libraries of native/, built with the engine's own clang and libc++ (Build/ship/ue-clang.cmake) into
      // <copy>/native-ue/lib. With all of them there the game links the real client (UCyberlaneClientSubsystem);
      // without them it runs the stand-in. A library built against libstdc++ cannot be linked into Unreal.
      string Lib = Path.GetFullPath(Path.Combine(Root, "..", "native-ue", "lib"));
      // The build's own record of rules does not see a library appear or go: this file's time says so
      // (remote.sh native touches it), and a change of it makes UnrealBuildTool read these rules again.
      string Stamp = Path.GetFullPath(Path.Combine(Root, "..", "native-ue.stamp"));
      if (File.Exists(Stamp)) ExternalDependencies.Add(Stamp);
      // In link order: a library before those it uses. The client runs the player's script (native/script on Lua,
      // which uses the built-in bots' helpers); Lua itself is native/third_party's cl_lua.
      string[] Names = { "libcl_client.a", "libcl_script.a", "libcl_bots.a", "libcl_net.a", "libcl_protocol.a", "libcl_sim.a", "libcl_base.a", "libcl_lua.a" };
      if (Target.Platform == UnrealTargetPlatform.Win64) {
        // Windows: the same libraries built with Clang for the MSVC ABI (Build/ship/windows/build.ps1, step native)
        // into native-ue/lib/x64, named as MSVC names them (cl_client.lib).
        Lib = Path.Combine(Lib, "x64");
        for (int i = 0; i < Names.Length; i++) Names[i] = Names[i].Substring(3, Names[i].Length - 5) + ".lib";
        // Winsock and the list of network adapters, which native/net uses there.
        PublicSystemLibraries.Add("ws2_32.lib");
        PublicSystemLibraries.Add("iphlpapi.lib");
      }
      bool All = true;
      foreach (string Name in Names) All = All && (File.Exists(Path.Combine(Lib, Name)) || Name.Contains("cl_net."));
      if (All) {
        foreach (string Name in Names) if (File.Exists(Path.Combine(Lib, Name))) PublicAdditionalLibraries.Add(Path.Combine(Lib, Name));
        PublicDefinitions.Add("CYBERLANE_NATIVE_CLIENT=1");
      } else {
        PublicDefinitions.Add("CYBERLANE_NATIVE_CLIENT=0");
      }
      return;
    }
    throw new BuildException("native/client/view not found next to the Unreal project");
  }
}
