// A script package: a manifest, a main file and modules. Before a match it is checked, hashed and locked; after
// that nothing in it changes and nothing else can be loaded (spec v2, section 44).
//
// The hash says which package the official client runs for a player. It is not proof of anything to a server:
// a modified client can run other code, which is why every command is validated by the rules core and why a
// client never receives what its team cannot see.
#include "script/package.h"

#include "script/env.h"
#include "script/sha256.h"

namespace cl::script {

static base::RegExp KEY_ACTION_ID();
static base::RegExp KEY_CODE();
static base::Array<std::string> keyProblems(base::Json keys);
static base::RegExp FILE_NAME();
static base::RegExp PACKAGE_NAME();
static bool isPlainData(base::Json value, double depth);
template <class T>
static T deepFreeze(T value);

base::Array<AutomationLevel> AUTOMATION_LEVELS() {
  static thread_local const base::Array<AutomationLevel> value = {AutomationLevel::base_, AutomationLevel::noMovement, AutomationLevel::full};
  return value;
}

static base::RegExp KEY_ACTION_ID() {
  static thread_local const base::RegExp value("^[a-z][a-z0-9-]{0,23}$");
  return value;
}

static base::RegExp KEY_CODE() {
  static thread_local const base::RegExp value("^[A-Za-z][A-Za-z0-9]{0,19}$");
  return value;
}

static base::Array<std::string> keyProblems(base::Json keys) {
  if (keys.isUndefined()) return {};
  if (!keys.isArray() || keys.asArray().length() > MAX_KEY_ACTIONS)
    return {base::cat("manifest \"keys\" must be a list of at most ", MAX_KEY_ACTIONS, " actions")};
  const base::Array<std::string> problems;
  const base::Set<std::string> seen;
  for (const auto& k : keys.asArray()) {
    const auto id = k.isObject() ? k["id"] : base::Json{};
    const auto key = k.isObject() ? k["key"] : base::Json{};
    const auto title = k.isObject() ? k["title"] : base::Json{};
    if (!id.isString() || !KEY_ACTION_ID().test(id.asString()))
      problems.push(base::cat("a key action's \"id\" must be 1 to 24 lower-case letters, digits or dashes, got ", base::stringify(id)));
    else if (seen.has(id.asString()))
      problems.push(base::cat("the key action \"", id.asString(), "\" is listed twice"));
    else
      seen.add(id.asString());
    if (!key.isString() || !KEY_CODE().test(key.asString()))
      problems.push(base::cat("the key action ", base::stringify(id), " needs a \"key\" named like KeyboardEvent.code (\"Space\", \"KeyV\"), got ",
                              base::stringify(key)));
    if (!title.isUndefined() && (!title.isString() || base::length(title.asString()) > 60))
      problems.push(base::cat("the title of the key action ", base::stringify(id), " must be a text of at most 60 characters"));
  }
  return problems;
}

base::Ref<PackageLimits> PACKAGE_LIMITS() {
  static thread_local const auto value =
      base::make<PackageLimits>({.fileBytes = 256 * 1024, .totalBytes = 1024 * 1024, .files = 64, .paramsBytes = 16 * 1024});
  return value;
}

static base::RegExp FILE_NAME() {
  static thread_local const base::RegExp value(R"(^[a-z0-9_][a-z0-9_-]*(/[a-z0-9_][a-z0-9_-]*)*\.lua$)");
  return value;
}

static base::RegExp PACKAGE_NAME() {
  static thread_local const base::RegExp value("^[a-z0-9][a-z0-9-]{0,39}$");
  return value;
}

PackageError::PackageError(base::Array<std::string> problems) : base::Error("script package refused: " + problems.join("; ")) {
  this->problems = problems;
}

/** "a/b.lua" to "a.b". */
std::string moduleNameOf(std::string file) {
  return base::split(base::slice(file, 0, -4), "/").join(".");
}

/** Canonical JSON: object keys sorted, no whitespace. The same data gives the same text everywhere. */
std::string canonicalJson(base::Json value) {
  if (value.isNull() || value.typeOf() != "object") return value.isUndefined() ? "null" : base::stringify(value);
  if (value.isArray()) return "[" + value.asArray().map(canonicalJson).join(",") + "]";
  const auto obj = value.asObject();
  const auto keys = obj.keys().filter([&](std::string k) { return !obj[k].isUndefined(); }).sort();
  return "{" + keys.map([&](std::string k) { return base::stringify(k) + ":" + canonicalJson(obj[k]); }).join(",") + "}";
}

static bool isPlainData(base::Json value, double depth) {
  if (value.isNull()) return true;
  const auto t = value.typeOf();
  if (t == "string" || t == "boolean") return true;
  if (t == "number") return base::isFinite(value.asNumber());
  if (t != "object" || depth > 16) return false;
  if (value.isArray()) return value.asArray().every([&](base::Json v) { return isPlainData(v, depth + 1); });
  if (!value.isObject()) return false;
  return value.asObject().values().every([&](base::Json v) { return isPlainData(v, depth + 1); });
}

/** Everything that is wrong with a package, as sentences. An empty list means it can be locked. */
base::Array<std::string> checkPackage(base::Ref<ScriptPackage> pkg, base::Opt<base::Json> params) {
  const base::Array<std::string> problems;
  const auto m = pkg->manifest.isArray() ? base::Json(base::JsonObject{}) : pkg->manifest;
  if (m.typeOf() != "object" || m.isNull()) return {"the manifest is missing"};
  if (!m["name"].isString() || !PACKAGE_NAME().test(m["name"].asString()))
    problems.push("manifest \"name\" must be 1 to 40 lower-case letters, digits or dashes");
  if (m["api"] != API_VERSION)
    problems.push(base::cat("manifest \"api\" must be ", API_VERSION, " (the scripting API version of this host), got ", base::stringify(m["api"])));
  if (!m["automation"].isString() || !AUTOMATION_LEVELS().map([](AutomationLevel v) { return base::str(v); }).includes(m["automation"].asString())) {
    problems.push(base::cat("manifest \"automation\" must be one of ",
                            AUTOMATION_LEVELS().map([](AutomationLevel v) { return base::str(v); }).join(", "), ", got ",
                            base::stringify(m["automation"])));
  }
  for (const auto& key : base::Array<std::string>{"version", "author", "description"}) {
    const auto v = m[key];
    if (!v.isUndefined() && (!v.isString() || base::length(v.asString()) > 400))
      problems.push(base::cat("manifest \"", key, "\" must be a text of at most 400 characters"));
  }
  for (const auto& problem : keyProblems(m["keys"])) problems.push(problem);
  const auto main = m["main"].isNullish() ? base::Json("main.lua") : m["main"];
  const auto modules = m["modules"].isNullish() ? base::Json(base::JsonArray{}) : m["modules"];
  if (!main.isString() || !FILE_NAME().test(main.asString()))
    problems.push(base::cat("manifest \"main\" is not a valid file name: ", base::stringify(main)));
  if (!modules.isArray() || modules.asArray().some([](base::Json f) { return !f.isString(); })) {
    problems.push("manifest \"modules\" must be a list of file names");
    return problems;
  }
  const base::Set<std::string> declared;
  for (const auto& file : base::JsonArray{main}.concat(modules.asArray())) {
    if (!file.isString()) continue;
    if (!FILE_NAME().test(file.asString())) {
      problems.push(base::cat("\"", file.asString(),
                              "\" is not a valid file name (lower-case letters, digits, \"_\" and \"-\", folders with \"/\", ending in .lua)"));
      continue;
    }
    if (declared.has(file.asString())) problems.push(base::cat("\"", file.asString(), "\" is listed twice"));
    declared.add(file.asString());
    const auto root = base::split(moduleNameOf(file.asString()), ".")[0];
    if (root == RESERVED_ROOT)
      problems.push(base::cat("\"", file.asString(), "\": the module name \"", RESERVED_ROOT, "\" belongs to the host's helper library"));
    if (!pkg->files.isObject() || !pkg->files[file.asString()].isString())
      problems.push(base::cat("\"", file.asString(), "\" is declared in the manifest but is not in the package"));
  }
  double total = 0;
  const auto files = pkg->files.isObject() ? pkg->files.asObject() : base::JsonObject{};
  if (pkg->files.isArray()) {
    for (double i = 0; i < pkg->files.asArray().length(); i++) files.set(base::str(i), pkg->files[i]);
  } else if (pkg->files.isString()) {
    for (double i = 0; i < base::length(pkg->files.asString()); i++) files.set(base::str(i), base::charAt(pkg->files.asString(), i));
  }
  for (const auto& file : files.keys()) {
    if (!declared.has(file)) problems.push(base::cat("\"", file, "\" is in the package but not declared in the manifest"));
    const auto source = files[file];
    if (!source.isString()) continue;
    const double bytes = utf8Encoder()->encode(source.asString()).length();
    total += bytes;
    if (bytes > PACKAGE_LIMITS()->fileBytes) problems.push(base::cat("\"", file, "\" is larger than ", PACKAGE_LIMITS()->fileBytes, " bytes"));
    // Text only: precompiled chunks start with the escape character.
    if (base::charCodeAt(source.asString(), 0) == 27)
      problems.push(base::cat("\"", file, "\" is a precompiled chunk; only Lua source text can be loaded"));
  }
  if (declared.size() > PACKAGE_LIMITS()->files) problems.push(base::cat("more than ", PACKAGE_LIMITS()->files, " files"));
  if (total > PACKAGE_LIMITS()->totalBytes) problems.push(base::cat("the package is larger than ", PACKAGE_LIMITS()->totalBytes, " bytes"));
  if (params.has() && !params->isUndefined()) {
    if (!isPlainData(*params, 0))
      problems.push("parameters must be plain data (numbers, texts, booleans, lists, tables)");
    else if (base::length(canonicalJson(*params)) > PACKAGE_LIMITS()->paramsBytes)
      problems.push(base::cat("parameters are larger than ", PACKAGE_LIMITS()->paramsBytes, " bytes"));
  }
  return problems;
}

template <class T>
static T deepFreeze(T value) {
  const auto obj = base::toJson(value);
  if (obj.typeOf() == "object" && !obj.isNull()) {
    for (const auto& v : obj.isArray() ? obj.asArray() : obj.asObject().values()) deepFreeze(v);
  }
  return value;
}

/**
 * Checks a package, copies it, freezes the copy and hashes it. `libraryHash` is the hash of the helper library
 * that ships with the host: it is code the script runs, so it is part of what the lock describes.
 * Throws a PackageError that lists every problem.
 */
base::Ref<LockedPackage> lockPackage(base::Ref<ScriptPackage> pkg, base::Json params, std::string libraryHash) {
  const auto problems = checkPackage(pkg, params);
  if (problems.length() > 0) throw PackageError(problems);
  const auto manifest = base::Json::parse(base::stringify(pkg->manifest));
  const auto main = manifest["main"].isNullish() ? std::string("main.lua") : manifest["main"].asString();
  const auto files =
      base::Array<std::string>{main}
          .concat(manifest["modules"].isNullish() ? base::Array<std::string>{} : base::fromJson<base::Array<std::string>>(manifest["modules"]))
          .sort();
  const base::Array<std::string> parts = {"cyberlane-script-package", base::str(API_VERSION), libraryHash, canonicalJson(manifest),
                                          canonicalJson(params.isNullish() ? base::Json(nullptr) : params)};
  const base::Record<std::string> modules;
  for (const auto& file : files) {
    const auto source = pkg->files[file].asString();
    parts.push(file, base::str(base::length(source)), source);
    if (file != main) modules.set(moduleNameOf(file), source);
  }
  // Length-prefixed parts, so that no two different packages give the same byte stream.
  const auto text = parts.map([](std::string p) { return base::cat(base::length(p), ":", p); }).join("\n");
  return deepFreeze(base::make<LockedPackage>({
      .manifest = base::parse<base::Ref<ScriptManifest>>(base::stringify(base::castJson<base::Ref<ScriptManifest>>(manifest))),
      .main = main,
      .modules = modules,
      .mainSource = pkg->files[main].asString(),
      .params = params.isUndefined() ? base::Json(nullptr) : base::deepClone(params),
      .hash = sha256Hex(utf8Encoder()->encode(text)),
  }));
}

}  // namespace cl::script
