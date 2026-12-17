// Scripts in the native client (center.h): packages/client/src/scripts/center.ts and hostApi.ts without a page.
#include "client/scripts/center.h"

#include <exception>

#include "script/node.h"
#include "script/package.h"
#include "sim/content/data.h"
#include "sim/content/rules.h"

namespace cl::client {

base::Array<std::string> HostChecks::checkPackage(base::Ref<script::ScriptPackage> pkg, base::Opt<base::Json> params) {
  return script::checkPackage(pkg, params);
}

base::Ref<LockResult> HostChecks::lock(base::Ref<script::ScriptPackage> pkg, base::Opt<base::Json> params) {
  return base::make<LockResult>({.hash = script::lock(pkg, params)->hash});
}

base::Array<base::Ref<script::ScriptPackage>> examplePackages() {
  const base::Array<base::Ref<script::ScriptPackage>> out{};
  for (const auto& name : script::listScripts()) {
    try {
      out.push(script::loadScript(name));
    } catch (const std::exception& err) {
      base::consoleError(base::cat("scripts: the example \"", name, "\" was left out: ", err.what()));
    }
  }
  return out;
}

base::Ref<script::ScriptInit> trialInit() {
  const auto modes = base::Json::parse(base::readTextFile(base::contentPath("modes.json")));
  const auto mode = base::fromJson<base::Ref<sim::ModeData>>(modes["1v1"], "1v1");
  auto balance = base::parse<base::Ref<sim::BalanceData>>(base::readTextFile(base::contentPath("balance.json")));
  if (mode->balanceOverrides) balance = sim::mergeBalance(balance, base::toJson(*mode->balanceOverrides));
  return base::make<script::ScriptInit>({.seat = 0,
                                         .team = sim::TeamName::A,
                                         .slot = 0,
                                         .teamSize = mode->teamSize,
                                         .tickRate = balance->tickRate,
                                         .windowTicks = mode->windowTicks,
                                         .map = base::parse<base::Ref<sim::MapData>>(base::readTextFile(base::contentPath("maps/backstreet.json"))),
                                         .balance = balance,
                                         .mode = mode});
}

ScriptCenter::ScriptCenter(base::Ref<Store> store, base::Fn<void(protocol::ClientMessage message)> send) : store(store), send(send) {
  // A package chosen in an earlier visit: the library is needed right away (the room is told, a match may start).
  if (hasStoredChoice()) load();
}

bool ScriptCenter::hasStoredChoice() {
  try {
    const auto raw = store->get(STORAGE_KEY);
    return raw.has() && !raw->empty() && base::Json::parse(*raw)["selected"].isString();
  } catch (const std::exception&) {
    return false;
  }
}

void ScriptCenter::load() {
  if (asked && library) return;
  asked = true;
  try {
    const auto made = base::create<ScriptLibrary>(base::create<StoreKeyValues>(store), base::create<HostChecks>(), examplePackages());
    made->onChange([this] {
      changes++;
      syncClaim();
    });
    library = made;
    loadError = base::none;
    changes++;
    syncClaim();
  } catch (const std::exception& err) {
    loadError = base::cat("The script host could not be loaded: ", err.what());
    changes++;
  }
}

base::Null<protocol::AutomationLevelName> ScriptCenter::roomLevel() {
  return room ? base::Null<protocol::AutomationLevelName>(room->automation) : base::none;
}

base::Null<std::string> ScriptCenter::refusal() {
  if (!library) return base::none;
  const auto lib = *library;
  const auto pkg = lib->selected();
  const auto level = roomLevel();
  if (!pkg || !level.has()) return base::none;
  const auto report = lib->report(base::make<ReportPkg>({.manifest = pkg->manifest, .files = pkg->files, .params = pkg->params}));
  const std::string name = pkg->manifest["name"].isString() ? pkg->manifest["name"].asString() : std::string();
  if (!report->level.has() || !report->hash.has()) {
    const std::string why = report->problems.length() > 0 ? report->problems.join("; ") : std::string("its manifest names no level");
    return base::cat("\"", name, "\" cannot be loaded: ", why);
  }
  return levelRefusal(name, *report->level, *level);
}

void ScriptCenter::welcomed() {
  connected = true;
  told = base::none;
  syncClaim();
}

void ScriptCenter::disconnected() {
  connected = false;
  told = base::none;
}

void ScriptCenter::roomChanged(base::Null<base::Ref<protocol::RoomInfo>> next) {
  const auto before = room;
  room = next;
  syncClaim();
  const bool same = before && next && before->automation == next->automation && before->code == next->code && before->state == next->state;
  if (!same && (before || next)) changes++;
}

void ScriptCenter::syncClaim() {
  if (!connected || !library) return;
  const auto lib = *library;
  // While a match runs the claim is fixed (the server refuses changes anyway).
  if ((room && room->state == protocol::RoomInfoState::running) || lib->locked()) return;
  auto claim = lib->claim();
  if (claim && room && levelRefusal(claim->name, *base::enumFrom<PackageLevel>(base::str(claim->level)), room->automation).has()) claim = base::none;
  const std::string text = claim ? base::stringify(*claim) : std::string("null");
  if ((told.has() && *told == text) || (!told.has() && !claim)) return;
  told = text;
  send(base::make<protocol::ClientMessageScript>({.script = claim}));
}

base::Ref<MatchScripts> ScriptCenter::beginMatch(base::Ref<protocol::MatchStart> start, base::Null<base::Ref<ScriptKeys>> keys,
                                                 base::Ref<ScriptGameHooks> hooks, std::string pauseKey) {
  if (match) (*match)->dispose();
  // Lock now, in the same step as the start message: nothing typed afterwards can reach this match.
  base::Null<base::Ref<LockedSelection>> selection = base::none;
  base::Null<std::string> problem = base::none;
  if (library) {
    const auto locked = (*library)->lockForMatch();
    selection = locked->selection;
    problem = locked->problem;
  }
  const auto made = base::create<MatchScripts>(start, matchLevel(start), selection, problem, selection ? keys : base::none, hooks, pauseKey);
  match = made;
  changes++;
  return made;
}

void ScriptCenter::endMatch() {
  if (match) (*match)->dispose();
  match = base::none;
  if (library) (*library)->unlock();
  changes++;
}

base::Null<base::Ref<ScriptKeySource>> ScriptCenter::chosenKeys() {
  if (!library) return base::none;
  const auto lib = *library;
  base::Json manifest;
  if (const auto locked = lib->lockedPackage())
    manifest = (*locked)->package->manifest;
  else if (const auto chosen = lib->selected())
    manifest = (*chosen)->manifest;
  else
    return base::none;
  if (!manifest.isObject() || !manifest["name"].isString()) return base::none;
  base::Array<base::Ref<script::KeyAction>> actions{};
  try {
    if (manifest["keys"].isArray()) actions = base::castJson<base::Array<base::Ref<script::KeyAction>>>(manifest["keys"]);
  } catch (const std::exception&) {
    // Keys the host's check refuses: the package has none the player can press.
  }
  return base::make<ScriptKeySource>({.name = manifest["name"].asString(), .actions = actions});
}

}  // namespace cl::client
