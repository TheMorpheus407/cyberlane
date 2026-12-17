// The player's script packages: the examples that ship with the game, the packages the player loaded from files
// or wrote in the browser, which one is chosen, and the lock while a match runs. Pure: the storage and the script
// host's checks are handed in, so the same code runs in the tests.
//
// Own packages live in the browser's storage under one key; examples are read-only and are copied before they
// are changed. The hash shown for a package is the script host's: SHA-256 over manifest, files, parameters, the
// API version and the helper library, the same number the league prints.
#pragma once

#include <string>

#include "base/base.h"
#include "client/scripts/levels.h"
#include "protocol/messages.h"
#include "script/package.h"

namespace cl::client {

struct LockResult {
  std::string hash;
};
CL_FIELDS(LockResult, hash);

/** The part of @cyberlane/script-host the library needs (loaded on demand in the browser, directly in tests). */
class PackageChecks {
 public:
  virtual ~PackageChecks() = default;
  virtual base::Array<std::string> checkPackage(base::Ref<script::ScriptPackage> pkg, base::Opt<base::Json> params = base::none) = 0;
  virtual base::Ref<LockResult> lock(base::Ref<script::ScriptPackage> pkg, base::Opt<base::Json> params = base::none) = 0;
};

class KeyValueStore {
 public:
  virtual ~KeyValueStore() = default;
  virtual base::Null<std::string> getItem(std::string key) = 0;
  virtual void setItem(std::string key, std::string value) = 0;
};

CL_ENUM(LibraryPackageOrigin, example, own);
struct LibraryPackage {
  /** "example:<name>" or "own:<name>". */
  std::string id;
  LibraryPackageOrigin origin;
  base::Json manifest;
  /** Lua source by file name. */
  base::Record<std::string> files;
  /** Parameters fixed with the package (`init.params`), or undefined for none. */
  base::Opt<base::Json> params = base::none;
};
CL_FIELDS(LibraryPackage, id, origin, manifest, files, params);

/** What the interface shows about a package. */
struct PackageReport {
  /** Everything wrong with it; empty if it can be locked. */
  base::Array<std::string> problems;
  /** The hash of the locked package, or null if it cannot be locked. */
  base::Null<std::string> hash;
  base::Null<PackageLevel> level;
};
CL_FIELDS(PackageReport, problems, hash, level);

/** The package a match is played with: a deep copy that nothing in the library can reach any more. */
struct LockedSelection {
  std::string id;
  base::Ref<script::ScriptPackage> package;
  base::Json params;
  std::string hash;
  PackageLevel level;
  std::string name;
};
CL_FIELDS(LockedSelection, id, package, params, hash, level, name);

struct LibraryResultTrue {
  bool ok = true;
  std::string id;
};
CL_FIELDS(LibraryResultTrue, ok, id);
CL_TAG(LibraryResultTrue, ok);

struct LibraryResultFalse {
  bool ok = false;
  std::string message;
};
CL_FIELDS(LibraryResultFalse, ok, message);
CL_TAG(LibraryResultFalse, ok);

using LibraryResult = base::Union<LibraryResultTrue, LibraryResultFalse>;

inline const std::string STORAGE_KEY = "cyberlane.scripts.v1";
/** Own packages a browser keeps; the storage of a page is a few megabytes. */
inline constexpr double MAX_OWN_PACKAGES = 24;

/** The files a manifest declares, main first. */
base::Array<std::string> declaredFiles(base::Ref<script::ScriptManifest> manifest);

struct ReportPkg {
  base::Json manifest;
  base::Record<std::string> files;
  base::Opt<base::Json> params = base::none;
};
CL_FIELDS(ReportPkg, manifest, files, params);

struct SavePkg {
  base::Json manifest;
  base::Record<std::string> files;
  base::Opt<base::Json> params = base::none;
};
CL_FIELDS(SavePkg, manifest, files, params);

struct LockForMatchResult {
  base::Null<base::Ref<LockedSelection>> selection;
  base::Null<std::string> problem;
};
CL_FIELDS(LockForMatchResult, selection, problem);

/** One function that hears of a change of the library (ScriptLibrary::onChange). */
struct ScriptLibraryListener {
  base::Fn<void()> fn;
};

class ScriptLibrary : public base::Self {
 private:
  const base::Ref<KeyValueStore> store;
  const base::Ref<PackageChecks> checks;
  const base::Array<base::Ref<LibraryPackage>> examples;
  base::Array<base::Ref<LibraryPackage>> own{};
  base::Null<std::string> selectedId = base::none;
  base::Null<base::Ref<LockedSelection>> lockedSelection = base::none;
  bool isLocked = false;
  /** The source keeps a `Set<() => void>`; a function has no identity to hash here, so each listener is an entry of its own. */
  const base::Array<base::Ref<ScriptLibraryListener>> listeners{};
  const base::Map<std::string, base::Ref<PackageReport>> reports{};

 public:
  /** Set if the browser refused to store a change (private mode, full storage): the change lasts for this page. */
  base::Null<std::string> storageProblem = base::none;

  ScriptLibrary(base::Ref<KeyValueStore> store, base::Ref<PackageChecks> checks, base::Array<base::Ref<script::ScriptPackage>> examples);

 private:
  void load();
  void persist();
  void changed();

 public:
  base::Fn<void()> onChange(base::Fn<void()> fn);

  /** Examples first, then the player's own, each group by name. */
  base::Array<base::Ref<LibraryPackage>> list();

  base::Null<base::Ref<LibraryPackage>> get(base::Null<std::string> id);
  base::Null<base::Ref<LibraryPackage>> selected();

  /** True while a match runs: nothing can be chosen, saved or removed. */
  bool locked();

  /** The package the running match is played with, or null (no match, or no script). */
  base::Null<base::Ref<LockedSelection>> lockedPackage();

  /** Problems, hash and level of a package. Cached per content, so a list can ask for every row on every render. */
  base::Ref<PackageReport> report(base::Ref<ReportPkg> pkg);

  /** What the client tells the room about the chosen package, or null (none chosen, or it cannot be locked). */
  base::Null<base::Ref<protocol::ScriptClaim>> claim();

  /** Chooses the package to play with (null: none). */
  LibraryResult select(base::Null<std::string> id);

  /**
   * Stores an own package under its manifest's name (a package of that name is replaced). A package with problems
   * is stored too, so that work in progress survives a reload; it just cannot be chosen for a match until it is
   * whole. `replaces` is the id it was edited from: if the name changed, the old entry goes.
   */
  LibraryResult save(base::Ref<SavePkg> pkg, base::Opt<std::string> replaces = base::none);

  /** A copy of any package under a free name of the player's own, ready to be edited. */
  LibraryResult duplicate(std::string id);

  LibraryResult remove(std::string id);

  /**
   * The match starts: the chosen package is copied, hashed and fixed, and the library takes no change until
   * `unlock`. Returns the fixed package, or null if none is chosen or the chosen one cannot be locked (the
   * match is then played by hand; `problem` says why).
   */
  base::Ref<LockForMatchResult> lockForMatch();

  /** The match is over (or was left): the library can be changed again. */
  void unlock();
};

// ---- packages from files -------------------------------------------------------------------------------------

struct LoadedFile {
  /** Path as the browser gives it: "main.lua", or "my-bot/common/pilot.lua" for a chosen folder. */
  std::string path;
  std::string text;
};
CL_FIELDS(LoadedFile, path, text);

struct PackageFromFilesResultPackage {
  base::Json manifest;
  base::Record<std::string> files;
};
CL_FIELDS(PackageFromFilesResultPackage, manifest, files);

struct PackageFromFilesResult {
  base::Null<base::Ref<PackageFromFilesResultPackage>> package;
  base::Array<std::string> notes;
};
CL_FIELDS(PackageFromFilesResult, package, notes);

/**
 * Builds a package from files the player picked: a manifest.json and the Lua files next to it (folders below it
 * are kept, a folder above it is dropped). Without a manifest one is made: the main file is main.lua, or the
 * only Lua file; the level is "Fully scripted" and can be changed in the editor. Returns the package and notes
 * for the player; problems of the package itself are the script host's to report.
 */
base::Ref<PackageFromFilesResult> packageFromFiles(base::Array<base::Ref<LoadedFile>> list);

// ---- errors with a place -------------------------------------------------------------------------------------

struct ErrorPlace {
  /** File of the package ("main.lua", "common/pilot.lua"), or null if the error names none. */
  base::Null<std::string> file;
  base::Null<double> line;
  /** The error without its place and without the stack trace. */
  std::string text;
};
CL_FIELDS(ErrorPlace, file, line, text);

/**
 * Where a Lua error happened. The host names chunks by module ("main:12: ...", "common.pilot:40: ..."); the
 * package's file list turns that back into a file name.
 */
base::Ref<ErrorPlace> errorPlace(std::string detail, base::Array<std::string> files);

}  // namespace cl::client
