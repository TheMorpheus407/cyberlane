// A script package: a manifest, a main file and modules. Before a match it is checked, hashed and locked; after
// that nothing in it changes and nothing else can be loaded (spec v2, section 44).
//
// The hash says which package the official client runs for a player. It is not proof of anything to a server:
// a modified client can run other code, which is why every command is validated by the rules core and why a
// client never receives what its team cannot see.
#pragma once

#include <string>
#include "base/base.h"

namespace cl::script {

/** Version of the scripting API this host implements. A manifest names the version it was written for. */
inline constexpr double API_VERSION = 1;

/**
 * What a script is permitted to do (spec v3, section 5). The fourth level, "human", is the absence of a script.
 * - base: buy and rebuild Programs, only where a human could (in the own base or while dead).
 * - noMovement: everything except movement commands.
 * - full: everything.
 */
CL_ENUM(AutomationLevel, base_, noMovement, full);

base::Array<AutomationLevel> AUTOMATION_LEVELS();

struct KeyAction;

struct ScriptManifest {
  /** Name of the package: lower-case letters, digits and dashes. */
  std::string name;
  base::Opt<std::string> version = base::none;
  base::Opt<std::string> author = base::none;
  base::Opt<std::string> description = base::none;
  /** Scripting API version the package was written for. */
  double api;
  /** The automation level the package asks for. The host refuses commands outside it. */
  AutomationLevel automation;
  /** File that is run first. Default "main.lua". */
  base::Opt<std::string> main = base::none;
  /** Every other file of the package. `require("a.b")` loads "a/b.lua" if it is listed here, and nothing else. */
  base::Opt<base::Array<std::string>> modules = base::none;
  /** Named actions the player triggers by key; the client offers them in its key list and can rebind them. */
  base::Opt<base::Array<base::Ref<KeyAction>>> keys = base::none;
};
CL_FIELDS(ScriptManifest, name, version, author, description, api, automation, main, modules, keys);

struct KeyAction {
  /** What the script receives as `event.action`: lower-case letters, digits and dashes. */
  std::string id;
  /** The default key, as `KeyboardEvent.code` names it: "Space", "KeyV", "Digit7", "F2". */
  std::string key;
  /** What the key list of the settings calls the action. */
  base::Opt<std::string> title = base::none;
};
CL_FIELDS(KeyAction, id, key, title);

inline constexpr double MAX_KEY_ACTIONS = 8;

struct ScriptPackage {
  base::Json manifest;
  /** Lua source by file name, with "/" as the separator. */
  base::Json files;
};
CL_FIELDS(ScriptPackage, manifest, files);

struct LockedPackage {
  base::Ref<ScriptManifest> manifest;
  std::string main;
  /** Module name ("a.b") to source, for every declared module. */
  base::Record<std::string> modules;
  std::string mainSource;
  /** Parameters fixed with the package (the role to play, for example). Plain data. */
  base::Json params;
  /** SHA-256 over manifest, files, parameters and the helper library that ships with the host. */
  std::string hash;
};
CL_FIELDS(LockedPackage, manifest, main, modules, mainSource, params, hash);

struct PackageLimits {
  /** Bytes of one file. */
  double fileBytes;
  /** Bytes of all files together. */
  double totalBytes;
  double files;
  double paramsBytes;
};
CL_FIELDS(PackageLimits, fileBytes, totalBytes, files, paramsBytes);

base::Ref<PackageLimits> PACKAGE_LIMITS();

/** Module names the host keeps for itself: the API and the helper library. */
inline const std::string RESERVED_ROOT = "cyberlane";

class PackageError : public base::Error {
 public:
  base::Array<std::string> problems;
  explicit PackageError(base::Array<std::string> problems);
};

/** "a/b.lua" to "a.b". */
std::string moduleNameOf(std::string file);

/** Canonical JSON: object keys sorted, no whitespace. The same data gives the same text everywhere. */
std::string canonicalJson(base::Json value);

/** Everything that is wrong with a package, as sentences. An empty list means it can be locked. */
base::Array<std::string> checkPackage(base::Ref<ScriptPackage> pkg, base::Opt<base::Json> params = base::none);

/**
 * Checks a package, copies it, freezes the copy and hashes it. `libraryHash` is the hash of the helper library
 * that ships with the host: it is code the script runs, so it is part of what the lock describes.
 * Throws a PackageError that lists every problem.
 */
base::Ref<LockedPackage> lockPackage(base::Ref<ScriptPackage> pkg, base::Json params, std::string libraryHash);

}  // namespace cl::script
