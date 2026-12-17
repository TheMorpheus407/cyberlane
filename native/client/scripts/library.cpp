// The player's script packages: the examples that ship with the game, the packages the player loaded from files
// or wrote in the browser, which one is chosen, and the lock while a match runs. Pure: the storage and the script
// host's checks are handed in, so the same code runs in the tests.
//
// Own packages live in the browser's storage under one key; examples are read-only and are copied before they
// are changed. The hash shown for a package is the script host's: SHA-256 over manifest, files, parameters, the
// API version and the helper library, the same number the league prints.
#include "client/scripts/library.h"

namespace cl::client {

template <class T>
static T clone(T value);
static bool isRecord(base::Json v);
static std::string commonFolder(base::Array<std::string> paths);

const std::string LOCKED_MESSAGE = "A match is running: the script package is locked until it ends.";

namespace {
struct StoredPackages {
  base::Json manifest;
  base::Record<std::string> files;
  base::Opt<base::Json> params = base::none;
};
CL_FIELDS(StoredPackages, manifest, files, params);

struct Stored {
  double v;
  base::Null<std::string> selected;
  base::Array<base::Ref<StoredPackages>> packages;
};
CL_FIELDS(Stored, v, selected, packages);
}  // namespace

template <class T>
static T clone(T value) {
  return base::deepClone(value);
}

static bool isRecord(base::Json v) {
  return v.isObject();
}

/** The files a manifest declares, main first. */
base::Array<std::string> declaredFiles(base::Ref<script::ScriptManifest> manifest) {
  const std::string main = manifest->main.orElse("main.lua");
  const auto modules = manifest->modules.orElse(base::Array<std::string>{});
  return base::Array<std::string>{main}.concat(modules);
}

ScriptLibrary::ScriptLibrary(base::Ref<KeyValueStore> store, base::Ref<PackageChecks> checks, base::Array<base::Ref<script::ScriptPackage>> examples)
    : store(store), checks(checks) {
  for (const auto& p : examples) {
    this->examples.push(base::make<LibraryPackage>({.id = base::cat("example:", p->manifest["name"]),
                                                    .origin = LibraryPackageOrigin::example,
                                                    .manifest = clone(p->manifest),
                                                    .files = base::castJson<base::Record<std::string>>(p->files)}));
  }
  load();
}

void ScriptLibrary::load() {
  try {
    const auto raw = store->getItem(STORAGE_KEY);
    if (!raw.has() || raw->empty()) return;
    const auto parsed = base::Json::parse(*raw);
    if (!isRecord(parsed) || !parsed["packages"].isArray()) return;
    for (const auto& p : parsed["packages"].asArray().slice(0, MAX_OWN_PACKAGES)) {
      if (!isRecord(p) || !isRecord(p["manifest"]) || !isRecord(p["files"]) || !p["manifest"]["name"].isString()) continue;
      const base::Record<std::string> files{};
      for (const auto& [name, text] : p["files"].asObject().entries()) {
        if (text.isString()) files.set(name, text.asString());
      }
      const auto pkg = base::make<LibraryPackage>(
          {.id = base::cat("own:", p["manifest"]["name"]), .origin = LibraryPackageOrigin::own, .manifest = p["manifest"], .files = files});
      if (!p["params"].isUndefined()) pkg->params = p["params"];
      if (!own.some([&](base::Ref<LibraryPackage> o) { return o->id == pkg->id; })) own.push(pkg);
    }
    if (parsed["selected"].isString() && get(parsed["selected"].asString())) selectedId = parsed["selected"].asString();
  } catch (const base::Error&) {
    // Unreadable storage: start with the examples only; nothing is overwritten until the player saves.
  }
}

void ScriptLibrary::persist() {
  const auto data = base::make<Stored>({.v = 1, .selected = selectedId, .packages = own.map([&](base::Ref<LibraryPackage> p) {
                                          return base::make<StoredPackages>({.manifest = p->manifest, .files = p->files, .params = p->params});
                                        })});
  try {
    store->setItem(STORAGE_KEY, base::stringify(data));
    storageProblem = base::none;
  } catch (const base::Error&) {
    storageProblem = "The game could not store this change (its user folder is not writable). It lasts until the game is closed.";
  }
}

void ScriptLibrary::changed() {
  // Over a copy: a listener may take itself out while it is called, as a Set allows.
  for (const auto& listener : listeners.slice()) listener->fn();
}

base::Fn<void()> ScriptLibrary::onChange(base::Fn<void()> fn) {
  const auto listener = base::make<ScriptLibraryListener>({.fn = fn});
  listeners.push(listener);
  return [listeners = listeners, listener] {
    const double at = listeners.indexOf(listener);
    if (at >= 0) listeners.splice(at, 1);
  };
}

/** Examples first, then the player's own, each group by name. */
base::Array<base::Ref<LibraryPackage>> ScriptLibrary::list() {
  return examples.concat(own.slice().sort([&](base::Ref<LibraryPackage> a, base::Ref<LibraryPackage> b) {
    return base::localeCompare(a->manifest["name"].asString(), b->manifest["name"].asString());
  }));
}

base::Null<base::Ref<LibraryPackage>> ScriptLibrary::get(base::Null<std::string> id) {
  if (!id.has()) return base::none;
  const auto example = examples.find([&](base::Ref<LibraryPackage> p) { return id == p->id; });
  if (example) return *example;
  return own.find([&](base::Ref<LibraryPackage> p) { return id == p->id; });
}

base::Null<base::Ref<LibraryPackage>> ScriptLibrary::selected() {
  return get(selectedId);
}

/** True while a match runs: nothing can be chosen, saved or removed. */
bool ScriptLibrary::locked() {
  return isLocked;
}

/** The package the running match is played with, or null (no match, or no script). */
base::Null<base::Ref<LockedSelection>> ScriptLibrary::lockedPackage() {
  return lockedSelection;
}

/** Problems, hash and level of a package. Cached per content, so a list can ask for every row on every render. */
base::Ref<PackageReport> ScriptLibrary::report(base::Ref<ReportPkg> pkg) {
  const std::string key = base::stringify(base::JsonArray{pkg->manifest, base::toJson(pkg->files), pkg->params.orElse(nullptr)});
  const auto cached = reports.get(key);
  if (cached) return *cached;
  base::Ref<PackageReport> report;
  const auto automation = pkg->manifest.isObject() ? pkg->manifest["automation"] : base::Json{};
  const base::Null<PackageLevel> level =
      isPackageLevel(automation) ? base::Null<PackageLevel>(base::enumFrom<PackageLevel>(automation.asString())) : base::none;
  try {
    const auto problems =
        checks->checkPackage(base::make<script::ScriptPackage>({.manifest = pkg->manifest, .files = base::toJson(pkg->files)}), pkg->params);
    report = base::make<PackageReport>(
        {.problems = problems,
         .hash =
             problems.length() == 0
                 ? base::Null<std::string>(
                       checks->lock(base::make<script::ScriptPackage>({.manifest = pkg->manifest, .files = base::toJson(pkg->files)}), pkg->params)
                           ->hash)
                 : base::none,
         .level = level});
  } catch (const base::Error& err) {
    report = base::make<PackageReport>({.problems = {err.message()}, .hash = base::none, .level = level});
  }
  if (reports.size() > 200) reports.clear();
  reports.set(key, report);
  return report;
}

/** What the client tells the room about the chosen package, or null (none chosen, or it cannot be locked). */
base::Null<base::Ref<protocol::ScriptClaim>> ScriptLibrary::claim() {
  const auto pkg = lockedSelection ? base::Null<base::Ref<LibraryPackage>>(base::none) : selected();
  if (lockedSelection)
    return base::make<protocol::ScriptClaim>({.name = lockedSelection->name,
                                              .level = *base::enumFrom<protocol::ScriptClaimLevel>(base::str(lockedSelection->level)),
                                              .hash = lockedSelection->hash});
  if (!pkg) return base::none;
  const auto r = report(base::make<ReportPkg>({.manifest = pkg->manifest, .files = pkg->files, .params = pkg->params}));
  if (r->hash.has() && !r->hash->empty() && r->level.has()) {
    return base::make<protocol::ScriptClaim>(
        {.name = pkg->manifest["name"].asString(), .level = *base::enumFrom<protocol::ScriptClaimLevel>(base::str(*r->level)), .hash = *r->hash});
  }
  return base::none;
}

/** Chooses the package to play with (null: none). */
LibraryResult ScriptLibrary::select(base::Null<std::string> id) {
  if (isLocked) return base::make<LibraryResultFalse>({.ok = false, .message = LOCKED_MESSAGE});
  if (id.has() && !get(id)) return base::make<LibraryResultFalse>({.ok = false, .message = "This package is not in the library."});
  selectedId = id;
  persist();
  changed();
  return base::make<LibraryResultTrue>({.ok = true, .id = id.orElse("")});
}

/**
 * Stores an own package under its manifest's name (a package of that name is replaced). A package with problems
 * is stored too, so that work in progress survives a reload; it just cannot be chosen for a match until it is
 * whole. `replaces` is the id it was edited from: if the name changed, the old entry goes.
 */
LibraryResult ScriptLibrary::save(base::Ref<SavePkg> pkg, base::Opt<std::string> replaces) {
  if (isLocked) return base::make<LibraryResultFalse>({.ok = false, .message = LOCKED_MESSAGE});
  const auto name = pkg->manifest.isObject() ? pkg->manifest["name"] : base::Json{};
  if (!name.isString() || !base::RegExp("^[a-z0-9][a-z0-9-]{0,39}$").test(name.asString())) {
    return base::make<LibraryResultFalse>({.ok = false, .message = "The package needs a name of 1 to 40 lower-case letters, digits or dashes."});
  }
  const std::string id = base::cat("own:", name);
  const double existing = own.findIndex([&](base::Ref<LibraryPackage> p) { return p->id == id; });
  if (existing == -1 && !(replaces.has() && !replaces->empty() && base::startsWith(*replaces, "own:") && get(*replaces)) &&
      own.length() >= MAX_OWN_PACKAGES) {
    return base::make<LibraryResultFalse>(
        {.ok = false, .message = base::cat("The game keeps at most ", MAX_OWN_PACKAGES, " packages of your own. Remove one first.")});
  }
  const auto entry =
      base::make<LibraryPackage>({.id = id, .origin = LibraryPackageOrigin::own, .manifest = clone(pkg->manifest), .files = pkg->files.clone()});
  if (pkg->params.has()) entry->params = clone(*pkg->params);
  if (existing != -1)
    own.set(existing, entry);
  else
    own.push(entry);
  if (replaces.has() && !replaces->empty() && *replaces != id && base::startsWith(*replaces, "own:")) {
    own = own.filter([&](base::Ref<LibraryPackage> p) { return p->id != *replaces; });
    if (selectedId == *replaces) selectedId = id;
  }
  persist();
  changed();
  return base::make<LibraryResultTrue>({.ok = true, .id = id});
}

/** A copy of any package under a free name of the player's own, ready to be edited. */
LibraryResult ScriptLibrary::duplicate(std::string id) {
  if (isLocked) return base::make<LibraryResultFalse>({.ok = false, .message = LOCKED_MESSAGE});
  const auto src = get(id);
  if (!src) return base::make<LibraryResultFalse>({.ok = false, .message = "This package is not in the library."});
  const std::string base_ = base::slice(
      src->origin == LibraryPackageOrigin::example ? base::cat("my-", src->manifest["name"]) : base::cat(src->manifest["name"], "-copy"), 0, 36);
  std::string name = base_;
  for (double i = 2; get(base::cat("own:", name)); i++) name = base::cat(base_, "-", i);
  const auto manifest = clone(src->manifest).asObject().clone();
  manifest.set("name", name);
  return save(base::make<SavePkg>({.manifest = manifest, .files = src->files.clone(), .params = src->params}));
}

LibraryResult ScriptLibrary::remove(std::string id) {
  if (isLocked) return base::make<LibraryResultFalse>({.ok = false, .message = LOCKED_MESSAGE});
  if (!base::startsWith(id, "own:") || !own.some([&](base::Ref<LibraryPackage> p) { return p->id == id; })) {
    return base::make<LibraryResultFalse>({.ok = false, .message = "Only packages of your own can be removed."});
  }
  own = own.filter([&](base::Ref<LibraryPackage> p) { return p->id != id; });
  if (selectedId == id) selectedId = base::none;
  persist();
  changed();
  return base::make<LibraryResultTrue>({.ok = true, .id = id});
}

/**
 * The match starts: the chosen package is copied, hashed and fixed, and the library takes no change until
 * `unlock`. Returns the fixed package, or null if none is chosen or the chosen one cannot be locked (the
 * match is then played by hand; `problem` says why).
 */
base::Ref<LockForMatchResult> ScriptLibrary::lockForMatch() {
  isLocked = true;
  lockedSelection = base::none;
  const auto pkg = selected();
  base::Null<std::string> problem = base::none;
  if (pkg) {
    const auto r = report(base::make<ReportPkg>({.manifest = pkg->manifest, .files = pkg->files, .params = pkg->params}));
    if (r->hash.has() && !r->hash->empty() && r->level.has()) {
      const auto copy = base::make<script::ScriptPackage>({.manifest = clone(pkg->manifest), .files = base::toJson(pkg->files.clone())});
      lockedSelection = base::make<LockedSelection>({.id = pkg->id,
                                                     .package = copy,
                                                     .params = pkg->params.has() ? clone(*pkg->params) : base::Json{},
                                                     .hash = *r->hash,
                                                     .level = *r->level,
                                                     .name = pkg->manifest["name"].asString()});
    } else {
      problem = base::cat("\"", pkg->manifest["name"], "\" cannot be loaded: ", r->problems.join("; "));
    }
  }
  changed();
  return base::make<LockForMatchResult>({.selection = lockedSelection, .problem = problem});
}

/** The match is over (or was left): the library can be changed again. */
void ScriptLibrary::unlock() {
  if (!isLocked) return;
  isLocked = false;
  lockedSelection = base::none;
  changed();
}

// ---- packages from files -------------------------------------------------------------------------------------

/**
 * Builds a package from files the player picked: a manifest.json and the Lua files next to it (folders below it
 * are kept, a folder above it is dropped). Without a manifest one is made: the main file is main.lua, or the
 * only Lua file; the level is "Fully scripted" and can be changed in the editor. Returns the package and notes
 * for the player; problems of the package itself are the script host's to report.
 */
base::Ref<PackageFromFilesResult> packageFromFiles(base::Array<base::Ref<LoadedFile>> list) {
  const base::Array<std::string> notes{};
  const auto files = list.map([&](base::Ref<LoadedFile> f) {
    return base::make<LoadedFile>({.path = base::RegExp(R"(^\.?/)").replace(base::RegExp(R"(\\)", "g").replace(f->path, "/"), ""), .text = f->text});
  });
  const auto manifestFile = files.filter([&](base::Ref<LoadedFile> f) { return base::RegExp(R"((^|/)manifest\.json$)").test(f->path); })
                                .sort([&](base::Ref<LoadedFile> a, base::Ref<LoadedFile> b) { return base::length(a->path) - base::length(b->path); })
                                .get(0);
  const std::string root =
      manifestFile
          ? base::slice(manifestFile->path, 0, -base::length("manifest.json"))
          : commonFolder(files.filter([&](base::Ref<LoadedFile> f) { return base::endsWith(f->path, ".lua"); }).map([&](base::Ref<LoadedFile> f) {
              return f->path;
            }));
  const base::Record<std::string> lua{};
  for (const auto& f : files) {
    if (!base::endsWith(f->path, ".lua")) {
      if (manifestFile != f) notes.push(base::cat("\"", f->path, "\" is neither manifest.json nor a .lua file and was left out."));
      continue;
    }
    if (!base::startsWith(f->path, root)) {
      notes.push(base::cat("\"", f->path, "\" lies outside the package folder and was left out."));
      continue;
    }
    lua.set(base::slice(f->path, base::length(root)), f->text);
  }
  const auto names = lua.keys().sort();
  if (manifestFile) {
    base::Json manifest;
    try {
      manifest = base::Json::parse(manifestFile->text);
    } catch (const base::Error& err) {
      return base::make<PackageFromFilesResult>({.package = base::none, .notes = {base::cat("manifest.json is not valid JSON: ", err.message())}});
    }
    if (!isRecord(manifest))
      return base::make<PackageFromFilesResult>({.package = base::none, .notes = {"manifest.json must hold one JSON object."}});
    return base::make<PackageFromFilesResult>(
        {.package = base::make<PackageFromFilesResultPackage>({.manifest = manifest, .files = lua}), .notes = notes});
  }
  if (names.length() == 0)
    return base::make<PackageFromFilesResult>({.package = base::none, .notes = {"No .lua file and no manifest.json among the chosen files."}});
  const base::Null<std::string> main = names.includes("main.lua") ? base::Null<std::string>("main.lua")
                                       : names.length() == 1      ? base::Null<std::string>(names[0])
                                                                  : base::none;
  if (!main.has())
    return base::make<PackageFromFilesResult>(
        {.package = base::none, .notes = {"Several .lua files and no manifest.json: add a manifest, or name the main file main.lua."}});
  const std::string guess = *main == "main.lua" ? base::split(base::RegExp("/$").replace(root, ""), "/").pop().orElse("") : base::slice(*main, 0, -4);
  const std::string cleaned =
      base::slice(base::RegExp("^-+|-+$", "g").replace(base::RegExp("[^a-z0-9-]+", "g").replace(base::toLowerCase(guess), "-"), ""), 0, 40);
  const std::string name = cleaned.empty() ? "my-script" : cleaned;
  notes.push(base::cat("No manifest.json among the files: one was made (name \"", name,
                       "\", level \"Fully scripted\"). Change it in the editor if the script should run in rooms with a lower level."));
  const base::JsonObject manifest{{"name", name}, {"version", "0.1.0"}, {"description", ""}, {"api", 1}, {"automation", "full"}, {"main", *main}};
  const auto modules = names.filter([&](std::string n) { return n != *main; });
  if (modules.length() > 0) manifest.set("modules", base::toJson(modules));
  return base::make<PackageFromFilesResult>(
      {.package = base::make<PackageFromFilesResultPackage>({.manifest = manifest, .files = lua}), .notes = notes});
}

static std::string commonFolder(base::Array<std::string> paths) {
  if (paths.length() == 0) return "";
  const auto parts = paths.map([&](std::string p) { return base::split(p, "/").slice(0, -1); });
  const auto first = parts[0];
  double n = first.length();
  for (const auto& p : parts) {
    double i = 0;
    while (i < n && i < p.length() && p[i] == first[i]) i++;
    n = i;
  }
  return n == 0 ? "" : first.slice(0, n).join("/") + "/";
}

// ---- errors with a place -------------------------------------------------------------------------------------

/**
 * Where a Lua error happened. The host names chunks by module ("main:12: ...", "common.pilot:40: ..."); the
 * package's file list turns that back into a file name.
 */
base::Ref<ErrorPlace> errorPlace(std::string detail, base::Array<std::string> files) {
  const std::string first = base::split(detail, "\n").get(0).orElse("");
  const auto fileOf = [&](std::string module) {
    return files.find([&](std::string f) { return base::split(base::slice(f, 0, -4), "/").join(".") == module; });
  };
  const auto m = base::RegExp(R"(^([A-Za-z0-9_.-]+):(\d+): ?(.*)$)").exec(first);
  const auto file = m ? fileOf(*(*m)[1]) : base::Opt<std::string>(base::none);
  if (m && file.has() && !file->empty()) return base::make<ErrorPlace>({.file = file, .line = base::toNumber(*(*m)[2]), .text = *(*m)[3]});
  // A spent budget, or an error raised inside the host's own code on the script's behalf, names no place of the
  // package in its first line: the stack trace does, innermost frame first.
  for (const auto& line : base::split(detail, "\n").slice(1)) {
    const auto t = base::RegExp(R"(^\s*([A-Za-z0-9_.-]+):(\d+):)").exec(line);
    const auto f = t ? fileOf(*(*t)[1]) : base::Opt<std::string>(base::none);
    if (t && f.has() && !f->empty()) return base::make<ErrorPlace>({.file = f, .line = base::toNumber(*(*t)[2]), .text = first});
  }
  return base::make<ErrorPlace>({.file = base::none, .line = base::none, .text = first});
}

}  // namespace cl::client
