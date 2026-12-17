// Node only: reads script packages from folders. The host itself never touches files; a browser client hands
// it a package it got from the player.
//
// A package folder holds manifest.json, the main file and the modules the manifest lists. A module whose path
// starts with "common/" and that is not in the package folder is taken from the folder "common" next to the
// package: that is how the example bots share their pilot without copying it. Whatever the files' origin, they
// are part of the package and of its hash once it is locked.
#include "script/node.h"

#include "base/host.h"

namespace cl::script {

/** content/scripts of this repository. */
std::string SCRIPTS_DIR() {
  static thread_local const std::string value = base::contentPath("scripts");
  return value;
}

base::Ref<ScriptPackage> loadPackageDir(std::string dir) {
  const std::string manifestPath = dir + "/manifest.json";
  if (!base::fileExists(manifestPath)) throw base::Error(base::cat("no script package at ", dir, ": manifest.json is missing"));
  const base::Json manifest = base::Json::parse(base::readTextFile(manifestPath));
  const base::JsonObject files = {};
  const base::Json main = manifest.isObject() || manifest.isNullish() ? manifest["main"] : base::Json{};
  const base::Json modules = manifest.isObject() ? manifest["modules"] : base::Json{};
  const auto names = base::Array<base::Json>{main.isNullish() ? base::Json("main.lua") : main}.concat(modules.isArray() ? modules.asArray()
                                                                                                                        : base::Array<base::Json>{});
  for (const auto& name : names) {
    if (!name.isString() || base::includes(name.asString(), "..") || base::startsWith(name.asString(), "/")) continue;
    const std::string own = dir + "/" + name.asString();
    const std::string shared = dir + "/../" + name.asString();
    if (base::fileExists(own))
      files.set(name.asString(), base::readTextFile(own));
    else if (base::startsWith(name.asString(), "common/") && base::fileExists(shared))
      files.set(name.asString(), base::readTextFile(shared));
    // A missing file is reported when the package is locked.
  }
  return base::make<ScriptPackage>({.manifest = manifest, .files = files});
}

/** A package of content/scripts by its folder name. */
base::Ref<ScriptPackage> loadScript(std::string name, std::string root) {
  if (!base::RegExp("^[a-z0-9][a-z0-9-]*$").test(name)) throw base::Error(base::cat("invalid script name \"", name, "\""));
  return loadPackageDir(root + "/" + name);
}

/** Folder names of all packages below `root`. */
base::Array<std::string> listScripts(std::string root) {
  if (!base::fileExists(root)) return {};
  return base::readDir(root)
      .filter([&](std::string name) { return base::isDirectory(root + "/" + name) && base::fileExists(root + "/" + name + "/manifest.json"); })
      .sort();
}

}  // namespace cl::script
