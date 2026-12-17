// Node only: reads script packages from folders. The host itself never touches files; a browser client hands
// it a package it got from the player.
//
// A package folder holds manifest.json, the main file and the modules the manifest lists. A module whose path
// starts with "common/" and that is not in the package folder is taken from the folder "common" next to the
// package: that is how the example bots share their pilot without copying it. Whatever the files' origin, they
// are part of the package and of its hash once it is locked.
#pragma once

#include <string>

#include "base/base.h"
#include "script/package.h"

namespace cl::script {

/** content/scripts of this repository. */
std::string SCRIPTS_DIR();

base::Ref<ScriptPackage> loadPackageDir(std::string dir);

/** A package of content/scripts by its folder name. */
base::Ref<ScriptPackage> loadScript(std::string name, std::string root = SCRIPTS_DIR());

/** Folder names of all packages below `root`. */
base::Array<std::string> listScripts(std::string root = SCRIPTS_DIR());

}  // namespace cl::script
