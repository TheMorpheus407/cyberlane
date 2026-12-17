// The Scripts tile without pictures (panel.h): packages/client/src/scripts/lobbyPanel.ts, its texts and its order.
#include "client/scripts/panel.h"

#include <cstdlib>
#include <exception>
#include <filesystem>

#include "base/fspath.h"

namespace cl::client {

const std::string SCRIPT_TEMPLATE = R"(-- Shoots the nearest enemy in reach. Walking stays with your hand.
local cl = require("cyberlane")
local targeting = require("cyberlane.targeting")

function on_window(view)
  local me = view.self
  if not me.alive then return end
  local target = targeting.nearest(cl.enemies(), me.x, me.y)
  if target and me.attackReadyIn <= 3 then cl.attack(target) end
end
)";

namespace {

const std::string OWN_GROUP = "Your packages (kept on this computer)";
const std::string EXAMPLE_GROUP = "Ships with the game (read-only; copy one to change it)";
/** A file of a package is named like "helpers.lua" or "lib/aim.lua". */
const char* const FILE_NAME = "^[a-z0-9_][a-z0-9_-]*(/[a-z0-9_][a-z0-9_-]*)*\\.lua$";
/** Nothing larger than a package may be is read from disk. */
constexpr std::uintmax_t MAX_FILE_BYTES = 1024 * 1024;

protocol::AutomationLevelName roomLevelOf(PackageLevel level) {
  return *base::enumFrom<protocol::AutomationLevelName>(base::str(level));
}

std::string text(const base::Json& manifest, const char* key) {
  const auto v = manifest.isObject() ? manifest[key] : base::Json{};
  return v.isString() ? v.asString() : std::string();
}

/** The files a manifest declares, main first (library.ts declaredFiles, tolerant of a manifest the host refuses). */
base::Array<std::string> filesOf(const base::Json& manifest) {
  const std::string main = text(manifest, "main");
  const base::Array<std::string> out{main.empty() ? std::string("main.lua") : main};
  const auto modules = manifest.isObject() ? manifest["modules"] : base::Json{};
  if (modules.isArray())
    for (const auto& m : modules.asArray())
      if (m.isString()) out.push(m.asString());
  return out;
}

base::Ref<ReportPkg> reportPkgOf(base::Ref<LibraryPackage> p) {
  return base::make<ReportPkg>({.manifest = p->manifest, .files = p->files, .params = p->params});
}

base::Json choice(std::string id, std::string label, bool selected) {
  return base::JsonObject{{"id", id}, {"label", label}, {"tip", ""}, {"selected", selected}, {"enabled", true}};
}

std::string home() {
#ifdef _WIN32
  // Windows names the user's folder USERPROFILE (HOME is set only by tools like Git's shell), read as wide text: the
  // narrow environment is in the system's code page.
  const wchar_t* value = _wgetenv(L"USERPROFILE");  // NOLINT(concurrency-mt-unsafe): read only
  return value != nullptr ? base::fsString(std::filesystem::path(value)) : std::string();
#else
  const char* value = std::getenv("HOME");  // NOLINT(concurrency-mt-unsafe): read only
  return value != nullptr ? std::string(value) : std::string();
#endif
}

}  // namespace

ScriptsTileModel::ScriptsTileModel(base::Ref<ScriptCenter> center) : center(center) {}

// ---- intents -----------------------------------------------------------------------------------------------------

bool ScriptsTileModel::intent(const PlayerIntent& i) {
  const std::string type = intentType(i);
  if (!base::startsWith(type, "Script") || type == "ScriptsPause" || type == "ScriptSwitch" || type == "ScriptKey") return false;
  const auto str = [&](const char* key) {
    const auto v = i.get(key).orElse(base::Json{});
    return v.isString() ? v.asString() : std::string();
  };
  const auto on = [&](const char* key) {
    return i.get(key).orElse(base::Json{}) != false;
  };
  if (type == "ScriptsOpen") {
    if (on("open")) center->load();
    return true;
  }
  if (type == "ScriptAbout") {
    aboutOpen = on("open");
    return true;
  }
  if (!center->library) return true;
  const auto lib = *center->library;
  if (type == "ScriptUse") {
    const std::string id = str("id");
    choose(id.empty() ? base::Null<std::string>(base::none) : base::Null<std::string>(id));
  } else if (type == "ScriptView" || type == "ScriptEdit") {
    if (const auto p = lib->get(str("id"))) openDraft(*p, type == "ScriptView", (*p)->id);
  } else if (type == "ScriptCopy") {
    const auto r = lib->duplicate(str("id"));
    if (const auto made = r.tryAs<LibraryResultTrue>()) {
      if (const auto p = lib->get(made->id)) openDraft(*p, false, (*p)->id);
    } else {
      note = r.as<LibraryResultFalse>()->message;
      noteBad = true;
    }
  } else if (type == "ScriptRemove") {
    const std::string id = str("id");
    const auto p = lib->get(id);
    if (draft && (*draft)->from == id) closeEditor();
    const auto r = lib->remove(id);
    if (r.is<LibraryResultTrue>()) {
      note = base::cat("Removed \"", p ? text((*p)->manifest, "name") : id, "\".");
      noteBad = false;
    } else {
      note = r.as<LibraryResultFalse>()->message;
      noteBad = true;
    }
  } else if (type == "ScriptNew") {
    newDraft();
  } else if (type == "ScriptLoad") {
    loadPath(str("path"));
  } else if (type == "ScriptEditorClose") {
    closeEditor();
  } else if (draft) {
    const auto d = *draft;
    if (type == "ScriptDraftField" && !d->readOnly) {
      const std::string field = str("field"), value = str("value");
      if (field == "name") d->name = value;
      if (field == "description") d->description = value;
      if (field == "params") d->params = value;
      if (field == "level") {
        if (const auto level = base::enumFrom<PackageLevel>(value); level.has()) d->level = *level;
      }
      if (field != "level") d->error = base::none;
      liveCheck();
    } else if (type == "ScriptDraftFile") {
      if (d->files.has(str("file"))) openFile(str("file"));
    } else if (type == "ScriptDraftText" && !d->readOnly) {
      d->files.set(d->current, str("text"));
      if (d->error && (*d->error)->file == d->current) d->error = base::none;
      liveCheck();
    } else if (type == "ScriptModuleAdd" && !d->readOnly) {
      addModule(base::trim(str("name")));
    } else if (type == "ScriptModuleRemove" && !d->readOnly) {
      removeModule();
    } else if (type == "ScriptCheck") {
      check();
    } else if (type == "ScriptSave") {
      save(on("use"));
    }
  }
  return true;
}

void ScriptsTileModel::choose(base::Null<std::string> id) {
  const auto r = (*center->library)->select(id);
  if (r.is<LibraryResultTrue>()) {
    note.clear();
    noteBad = false;
  } else {
    note = r.as<LibraryResultFalse>()->message;
    noteBad = true;
  }
}

// ---- the editor --------------------------------------------------------------------------------------------------

void ScriptsTileModel::newDraft() {
  const auto lib = *center->library;
  std::string name = "my-script";
  for (double i = 2; lib->get(base::cat("own:", name)); i++) name = base::cat("my-script-", i);
  const auto d = base::create<Draft>();
  d->name = name;
  d->version = "0.1.0";
  d->level = PackageLevel::noMovement;
  d->main = "main.lua";
  d->files = base::Record<std::string>{{"main.lua", SCRIPT_TEMPLATE}};
  d->current = "main.lua";
  draft = d;
  serial++;
  liveCheck();
}

void ScriptsTileModel::openDraft(base::Ref<LibraryPackage> p, bool readOnly, base::Null<std::string> from) {
  const auto files = filesOf(p->manifest);
  const auto d = base::create<Draft>();
  d->from = readOnly ? std::string() : from.orElse("");
  d->readOnly = readOnly;
  d->name = text(p->manifest, "name");
  d->version = text(p->manifest, "version");
  d->description = text(p->manifest, "description");
  const std::string automation = text(p->manifest, "automation");
  d->level = isPackageLevel(base::Json(automation)) ? *base::enumFrom<PackageLevel>(automation) : PackageLevel::full;
  d->params = p->params.has() ? base::stringify(*p->params) : std::string();
  if (p->manifest.isObject() && p->manifest["keys"].isArray()) d->keys = p->manifest["keys"];
  d->author = text(p->manifest, "author");
  d->main = files[0];
  d->files = base::Record<std::string>{};
  for (const auto& f : files) d->files.set(f, p->files.get(f).orElse(""));
  for (const auto& f : p->files.keys())
    if (!d->files.has(f)) d->files.set(f, p->files[f]);
  d->current = d->main;
  draft = d;
  serial++;
  liveCheck();
}

void ScriptsTileModel::closeEditor() {
  draft = base::none;
  serial++;
}

void ScriptsTileModel::openFile(const std::string& file) {
  if (!draft) return;
  (*draft)->current = file;
  (*draft)->goToLine = 0;
  serial++;
  liveCheck();
}

base::Ref<SavePkg> ScriptsTileModel::draftPackage(std::string& paramsError) {
  const auto d = *draft;
  const auto modules = d->files.keys().filter([&](std::string f) { return f != d->main; }).sort();
  const base::JsonObject manifest{{"name", base::trim(d->name)}, {"api", 1}, {"automation", base::str(d->level)}, {"main", d->main}};
  if (!base::trim(d->version).empty()) manifest.set("version", base::trim(d->version));
  if (!base::trim(d->description).empty()) manifest.set("description", base::trim(d->description));
  if (modules.length() > 0) manifest.set("modules", base::toJson(modules));
  if (!d->author.empty()) manifest.set("author", d->author);
  if (d->keys.isArray()) manifest.set("keys", d->keys);
  const auto pkg = base::make<SavePkg>({.manifest = manifest, .files = d->files.clone()});
  paramsError.clear();
  if (!base::trim(d->params).empty()) {
    try {
      pkg->params = base::Json::parse(d->params);
    } catch (const std::exception& err) {
      paramsError = base::cat("Parameters are not valid JSON: ", err.what());
    }
  }
  return pkg;
}

void ScriptsTileModel::setStatus(std::string words, const char* kind) {
  if (!draft) return;
  (*draft)->status = words;
  (*draft)->statusKind = kind;
}

void ScriptsTileModel::liveCheck() {
  if (!draft || !center->library) return;
  const auto d = *draft;
  std::string paramsError;
  const auto pkg = draftPackage(paramsError);
  const auto report = (*center->library)->report(base::make<ReportPkg>({.manifest = pkg->manifest, .files = pkg->files, .params = pkg->params}));
  const auto problems = paramsError.empty() ? report->problems : base::Array<std::string>{paramsError}.concat(report->problems);
  if (d->error && (*d->error)->line.has()) {
    const auto e = *d->error;
    setStatus(base::cat(e->file.orElse("script"), ", line ", *e->line, ": ", e->text), "Bad");
  } else if (problems.length() > 0) {
    setStatus(problems.join(" · "), "Bad");
  } else {
    const double count = d->files.keys().length();
    setStatus(base::cat("Ready. ", LEVEL_LABEL()[roomLevelOf(d->level)], ", ", count, " file", count > 1 ? "s" : "", ", hash ",
                        report->hash.has() ? base::slice(*report->hash, 0, 16) : std::string("?"), d->readOnly ? " (read-only example)" : ""),
              "Plain");
  }
}

void ScriptsTileModel::addModule(std::string name) {
  const auto d = *draft;
  if (!base::RegExp(FILE_NAME).test(name))
    return setStatus("A module is named like \"helpers.lua\" or \"lib/aim.lua\": lower-case letters, digits, \"_\" and \"-\", ending in .lua", "Bad");
  if (d->files.has(name)) return setStatus(base::cat("\"", name, "\" is already in the package"), "Bad");
  d->files.set(name, base::cat("-- ", name, ": require(\"", base::split(base::slice(name, 0, -4), "/").join("."),
                               "\") loads this module.\nlocal M = {}\n\nreturn M\n"));
  openFile(name);
}

void ScriptsTileModel::removeModule() {
  const auto d = *draft;
  if (d->current == d->main) return;
  d->files.del(d->current);
  openFile(d->main);
}

void ScriptsTileModel::save(bool use) {
  const auto lib = *center->library;
  const auto d = *draft;
  if (d->readOnly) return;
  std::string paramsError;
  const auto pkg = draftPackage(paramsError);
  if (!paramsError.empty()) return setStatus(paramsError, "Bad");
  const auto r = lib->save(pkg, d->from.empty() ? base::Opt<std::string>(base::none) : base::Opt<std::string>(d->from));
  if (const auto failed = r.tryAs<LibraryResultFalse>()) return setStatus(failed->message, "Bad");
  const std::string id = r.as<LibraryResultTrue>()->id;
  d->from = id;
  const auto report = lib->report(base::make<ReportPkg>({.manifest = pkg->manifest, .files = pkg->files, .params = pkg->params}));
  if (use) {
    if (!report->hash.has()) return setStatus(base::cat("Saved, but it cannot be used yet: ", report->problems.join(" · ")), "Bad");
    const auto chosen = lib->select(id);
    if (const auto failed = chosen.tryAs<LibraryResultFalse>()) return setStatus(failed->message, "Bad");
  }
  note.clear();
  noteBad = false;
  if (report->problems.length() > 0)
    setStatus(base::cat("Saved. Not loadable yet: ", report->problems.join(" · ")), "Bad");
  else
    setStatus(base::cat("Saved", use ? " and chosen" : "", ". Hash ", base::slice(report->hash.orElse(""), 0, 16)), "Ok");
}

void ScriptsTileModel::check() {
  const auto d = *draft;
  std::string paramsError;
  const auto pkg = draftPackage(paramsError);
  if (!paramsError.empty()) return setStatus(paramsError, "Bad");
  d->error = base::none;
  try {
    const base::Array<std::string> printed{};
    const auto limits = base::make<script::HostLimitsPatch>({});
    limits->millisecondsPerWindow = 500;
    const auto options =
        base::make<script::HostOptions>({.package = base::make<script::ScriptPackage>({.manifest = pkg->manifest, .files = base::toJson(pkg->files)}),
                                         .params = pkg->params,
                                         .init = trialInit(),
                                         .limits = limits});
    options->onLog = base::Fn<void(std::string)>([printed](std::string line) { printed.push(line); });
    const auto host = script::createScriptHost(options);
    if (const auto halt = host->haltReason()) {
      const auto place = errorPlace((*halt)->detail, d->files.keys());
      d->error = place;
      // The file with the error comes to the front, its line marked in the gutter.
      const std::string file = place->file.has() && d->files.has(*place->file) ? *place->file : d->current;
      d->current = file;
      serial++;
      if (place->line.has()) {
        setStatus(base::cat(place->file.orElse("script"), ", line ", *place->line, ": ", place->text), "Bad");
        d->goToLine = *place->line;
      } else {
        setStatus(base::cat((*halt)->message, " ", place->text), "Bad");
      }
    } else {
      const std::string said = printed.length() > 0 ? base::cat(" It printed: ", printed.slice(0, 3).join(" | ")) : std::string();
      setStatus(base::cat("Loads and starts (on a 1v1 on Backstreet): ",
                          LEVEL_LABEL()[*base::enumFrom<protocol::AutomationLevelName>(base::str(host->level))], ", hash ",
                          base::slice(host->hash(), 0, 16), ".", said),
                "Ok");
    }
  } catch (const std::exception& err) {
    // The host refused the package before running it: the list of problems.
    setStatus(err.what(), "Bad");
  }
}

// ---- loading from disk -------------------------------------------------------------------------------------------

void ScriptsTileModel::loadPath(std::string path) {
  namespace fs = std::filesystem;
  const auto lib = *center->library;
  path = base::trim(path);
  if (path.empty()) return;
  if (path == "~" || base::startsWith(path, "~/")) path = home() + base::slice(path, 1);
  std::error_code failed;
  const fs::path given = base::fsPath(path);
  const base::Array<base::Ref<LoadedFile>> loaded{};
  const auto take = [&](const fs::path& file, const std::string& name) {
    std::error_code e;
    const auto size = fs::file_size(file, e);
    if (e || size > MAX_FILE_BYTES) return;
    if (!base::RegExp(R"(\.(lua|json)$)").test(name)) return;
    loaded.push(base::make<LoadedFile>({.path = name, .text = base::readTextFile(base::fsString(file))}));
  };
  try {
    if (fs::is_directory(given, failed)) {
      // A folder: every file below it, named from the folder on, as the browser's folder picker names them.
      const fs::path folder = fs::canonical(given, failed);
      const std::string top = base::fsString(folder.filename());
      for (auto it = fs::recursive_directory_iterator(folder, failed); !failed && it != fs::recursive_directory_iterator(); it.increment(failed)) {
        if (!it->is_regular_file()) continue;
        take(it->path(), top + "/" + base::fsGenericString(fs::relative(it->path(), folder)));
      }
    } else if (fs::is_regular_file(given, failed)) {
      if (given.filename() == "manifest.json") {
        // A manifest: its package folder, as if the folder had been chosen.
        const fs::path folder = fs::canonical(given, failed).parent_path();
        for (auto it = fs::recursive_directory_iterator(folder, failed); !failed && it != fs::recursive_directory_iterator(); it.increment(failed)) {
          if (it->is_regular_file()) take(it->path(), base::fsGenericString(fs::relative(it->path(), folder)));
        }
      } else {
        take(given, base::fsString(given.filename()));
      }
    } else {
      note = base::cat("Nothing to load at \"", path, "\": no such file or folder.");
      noteBad = true;
      return;
    }
  } catch (const std::exception& err) {
    note = base::cat("\"", path, "\" could not be read: ", err.what());
    noteBad = true;
    return;
  }
  const auto built = packageFromFiles(loaded);
  if (!built->package) {
    note = built->notes.length() > 0 ? built->notes.join(" ") : std::string("Nothing to load among these files.");
    noteBad = true;
    return;
  }
  const auto pkg = *built->package;
  const std::string notes = built->notes.join(" ");
  const auto report = lib->report(base::make<ReportPkg>({.manifest = pkg->manifest, .files = pkg->files}));
  const auto saved = lib->save(base::make<SavePkg>({.manifest = pkg->manifest, .files = pkg->files}));
  if (const auto refused = saved.tryAs<LibraryResultFalse>()) {
    // A name the library cannot store under: into the editor with it, where the name can be set.
    note = base::trim(base::cat(refused->message, " ", notes));
    noteBad = true;
    openDraft(base::make<LibraryPackage>({.id = "", .origin = LibraryPackageOrigin::own, .manifest = pkg->manifest, .files = pkg->files}), false,
              base::none);
    return;
  }
  const auto made = lib->get(saved.as<LibraryResultTrue>()->id);
  const std::string name = text(pkg->manifest, "name");
  if (report->problems.length() > 0) {
    note = base::trim(base::cat("Loaded \"", name, "\", but it cannot run yet: ", report->problems.join("; "), " ", notes));
    noteBad = true;
    if (made) openDraft(*made, false, (*made)->id);
  } else {
    note = base::trim(base::cat("Loaded \"", name, "\" (", report->level.has() ? LEVEL_LABEL()[roomLevelOf(*report->level)] : std::string("no level"),
                                ", hash ", base::slice(report->hash.orElse(""), 0, 16), "). ", notes));
    noteBad = false;
  }
}

// ---- the frame ---------------------------------------------------------------------------------------------------

base::Ref<PackageReport> ScriptsTileModel::reportOf(base::Ref<LibraryPackage> p) {
  const auto kept = reports.get(p->id);
  if (kept.has() && (*kept)->package == p) return (*kept)->report;
  const auto report = (*center->library)->report(reportPkgOf(p));
  reports.set(p->id, base::make<KeptReport>({.package = p, .report = report}));
  return report;
}

base::Json ScriptsTileModel::level(base::Null<protocol::AutomationLevelName> l) {
  if (!l.has()) return base::JsonObject{{"id", ""}, {"label", "no level"}, {"tip", ""}};
  return base::JsonObject{{"id", base::str(*l)}, {"label", LEVEL_LABEL()[*l]}, {"tip", LEVEL_TEXT()[*l]}};
}

base::Json ScriptsTileModel::row(base::Ref<LibraryPackage> p, std::string group) {
  const auto lib = *center->library;
  const auto report = reportOf(p);
  const auto chosen = lib->selected();
  const bool isChosen = chosen && (*chosen)->id == p->id;
  const auto problems = report->problems.join("; ");
  const std::string description = text(p->manifest, "description");
  return base::JsonObject{
      {"id", p->id},
      {"group", group},
      {"name", text(p->manifest, "name")},
      {"badge", true},
      {"level", level(report->level.has() ? base::Null<protocol::AutomationLevelName>(roomLevelOf(*report->level)) : base::none)},
      {"takes", report->level.has() ? base::cat("takes over ", LEVEL_TAKES_OVER()[*report->level]) : std::string()},
      {"description", !description.empty()            ? description
                      : report->problems.length() > 0 ? base::cat("Not loadable: ", report->problems[0])
                                                      : std::string("No description.")},
      {"hash", report->hash.has() ? base::slice(*report->hash, 0, 16) : std::string("no hash")},
      {"hashTip", report->hash.has() ? *report->hash : problems},
      {"chosen", isChosen},
      {"canUse", !isChosen && report->hash.has()},
      {"useTip", report->hash.has() ? std::string() : problems},
      {"example", p->origin == LibraryPackageOrigin::example},
  };
}

base::Json ScriptsTileModel::chosenBox() {
  const auto lib = *center->library;
  const auto chosen = lib->selected();
  if (!chosen) return base::JsonObject{{"shown", false}};
  const auto pkg = *chosen;
  const auto report = reportOf(pkg);
  const auto files = filesOf(pkg->manifest);
  const base::JsonArray facts{};
  const auto fact = [&](std::string key, std::string value, std::string tip, bool mono) {
    facts.push(base::JsonObject{{"key", key}, {"value", value}, {"tip", tip}, {"mono", mono}});
  };
  const auto l = report->level;
  fact("Level", l.has() ? base::cat(LEVEL_LABEL()[roomLevelOf(*l)], ": it takes over ", LEVEL_TAKES_OVER()[*l]) : std::string("none named"), "",
       false);
  const double modules = files.length() - 1;
  const std::string api = pkg->manifest.isObject() ? base::str(pkg->manifest["api"]) : std::string("undefined");
  fact("Manifest",
       base::cat(
           "api ", api, ", main ", files[0],
           modules > 0 ? base::cat(", ", modules, " module", modules > 1 ? "s" : "", ": ", files.slice(1).join(", ")) : std::string(", no modules")),
       "", false);
  if (pkg->params.has()) fact("Parameters", base::stringify(*pkg->params), "", false);
  fact("Hash", report->hash.orElse("none: the package cannot be locked"),
       "SHA-256 over manifest, files, parameters, API version and the helper library", true);
  // center.ts refusal, on the report kept here.
  base::Null<std::string> refusal = base::none;
  if (const auto room = center->roomLevel(); room.has()) {
    const std::string name = text(pkg->manifest, "name");
    if (!l.has() || !report->hash.has())
      refusal = base::cat("\"", name, "\" cannot be loaded: ",
                          report->problems.length() > 0 ? report->problems.join("; ") : std::string("its manifest names no level"));
    else
      refusal = levelRefusal(name, *l, *room);
  }
  const std::string version = text(pkg->manifest, "version");
  return base::JsonObject{
      {"shown", true},
      {"name", text(pkg->manifest, "name")},
      {"version", version.empty() ? std::string() : base::cat("v", version)},
      {"level", level(l.has() ? base::Null<protocol::AutomationLevelName>(roomLevelOf(*l)) : base::none)},
      {"description", text(pkg->manifest, "description")},
      {"facts", facts},
      {"problems", base::toJson(report->problems)},
      {"refusal", refusal.orElse("")},
      {"fits",
       !refusal.has() && center->roomLevel().has()
           ? std::string("Fits this room. It is locked when the match starts: no reloading, no changes until the match is over. The room shows "
                         "name, level and hash to everybody, as stated by your client.")
           : std::string()},
      {"later", !refusal.has() && !center->roomLevel().has()
                    ? std::string("It is locked when a match starts: no reloading, no changes until the match is over.")
                    : std::string()},
  };
}

base::Json ScriptsTileModel::lockedBox() {
  const auto lib = *center->library;
  if (!lib->locked()) return base::JsonObject{{"shown", false}};
  const auto l = lib->lockedPackage();
  if (!l)
    return base::JsonObject{
        {"shown", true}, {"hasPackage", false}, {"text", "No script: this match is played by hand. Packages can be changed again when it is over."}};
  return base::JsonObject{{"shown", true},      {"hasPackage", true},
                          {"name", (*l)->name}, {"level", level(roomLevelOf((*l)->level))},
                          {"hash", (*l)->hash}, {"text", "Nothing can be loaded, changed or chosen until the match is over."}};
}

base::Json ScriptsTileModel::editor() {
  if (!draft) return base::JsonObject{{"open", false}, {"serial", static_cast<double>(serial)}};
  const auto d = *draft;
  const base::JsonArray levels{};
  for (const auto l : {PackageLevel::base_, PackageLevel::noMovement, PackageLevel::full})
    levels.push(choice(base::str(l), base::cat(LEVEL_LABEL()[roomLevelOf(l)], ": takes over ", LEVEL_TAKES_OVER()[l]), l == d->level));
  const base::JsonArray tabs{};
  const auto names = base::Array<std::string>{d->main}.concat(d->files.keys().filter([&](std::string f) { return f != d->main; }).sort());
  for (const auto& f : names) {
    const bool error = d->error && (*d->error)->file == f;
    tabs.push(base::JsonObject{{"file", f}, {"label", f == d->main ? base::cat(f, " (main)") : f}, {"current", f == d->current}, {"error", error}});
  }
  const std::string body = d->files.get(d->current).orElse("");
  const bool errorHere = d->error && (*d->error)->file == d->current && (*d->error)->line.has();
  const std::string title = d->readOnly        ? base::cat(d->name, " (example, read-only)")
                            : !d->from.empty() ? base::cat("Editing ", d->name)
                                               : "New script";
  return base::JsonObject{{"open", true},
                          {"serial", static_cast<double>(serial)},
                          {"title", title},
                          {"readOnly", d->readOnly},
                          {"name", d->name},
                          {"description", d->description},
                          {"params", d->params},
                          {"levels", levels},
                          {"tabs", tabs},
                          {"removeModule", !d->readOnly && d->current != d->main ? base::cat("Remove ", d->current) : std::string()},
                          {"text", body},
                          {"lines", base::split(body, "\n").length()},
                          {"errorLine", errorHere ? *(*d->error)->line : 0},
                          {"errorTip", errorHere ? (*d->error)->text : std::string()},
                          {"goToLine", d->goToLine},
                          {"status", d->status},
                          {"statusKind", d->statusKind}};
}

base::Json ScriptsTileModel::frame(bool open) {
  const auto lib = center->library;
  // The closed line: the note and the chosen package's badge (lobbyPanel.ts render, the summary).
  std::string chosenName;
  base::Null<protocol::AutomationLevelName> chosenLevel = base::none;
  bool hasChosen = false;
  bool locked = false;
  if (lib) {
    locked = (*lib)->locked();
    if (const auto l = (*lib)->lockedPackage()) {
      hasChosen = true;
      chosenName = (*l)->name;
      chosenLevel = roomLevelOf((*l)->level);
    } else if (const auto s = (*lib)->selected()) {
      hasChosen = true;
      chosenName = text((*s)->manifest, "name");
      const auto r = reportOf(*s);
      if (r->level.has()) chosenLevel = roomLevelOf(*r->level);
    }
  }
  const std::string summary = !lib        ? (center->requested() ? "loading..." : "")
                              : hasChosen ? base::cat(locked ? "locked: " : "", chosenName)
                                          : "Manual control";
  const base::JsonObject out{{"note", summary},
                             {"chosen", hasChosen ? chosenName : std::string()},
                             {"level", hasChosen ? (chosenLevel.has() ? LEVEL_LABEL()[*chosenLevel] : std::string("no level")) : std::string()},
                             {"locked", locked},
                             {"badge", level(chosenLevel)},
                             {"loaded", lib.has()},
                             {"loadError", center->loadError.orElse("")},
                             {"aboutOpen", aboutOpen},
                             {"enforcement", ENFORCEMENT_NOTE}};
  if (!open || !lib) return out;
  const auto l = *lib;
  const auto roomLevel = center->roomLevel();
  out.set("roomLevel", roomLevel.has() ? level(*roomLevel) : base::JsonObject{{"id", ""}, {"label", ""}, {"tip", ""}});
  out.set("roomText", roomLevel.has() ? LEVEL_TEXT()[*roomLevel] : std::string());
  out.set("aboutRoom", roomLevel.has()
                           ? std::string()
                           : std::string("A free room has the level its host sets (it starts with the mode's: every scripted mode permits all "
                                         "scripts). A queue takes its level from the server's mode."));
  out.set("lockedBox", lockedBox());
  if (locked) return out;
  out.set("chosenBox", chosenBox());
  out.set("message", note);
  out.set("messageBad", noteBad);
  out.set("storageProblem", l->storageProblem.orElse(""));
  const base::JsonArray rows{};
  const auto selected = l->selected();
  rows.push(base::JsonObject{{"id", ""},
                             {"group", ""},
                             {"name", "No script"},
                             {"badge", false},
                             {"level", level(base::none)},
                             {"takes", ""},
                             {"description", "Every command comes from your hand."},
                             {"hash", ""},
                             {"hashTip", ""},
                             {"chosen", !selected},
                             {"canUse", selected.has()},
                             {"useTip", ""},
                             {"example", false}});
  std::string group;
  bool own = false;
  for (const auto& p : l->list()) {
    const std::string origin = base::str(p->origin);
    std::string heading;
    if (origin != group) {
      group = origin;
      heading = p->origin == LibraryPackageOrigin::example ? EXAMPLE_GROUP : OWN_GROUP;
    }
    own = own || p->origin == LibraryPackageOrigin::own;
    rows.push(row(p, heading));
  }
  out.set("rows", rows);
  out.set("ownNone", own ? std::string() : base::cat(OWN_GROUP, ": none yet"));
  out.set("editor", editor());
  return out;
}

}  // namespace cl::client
