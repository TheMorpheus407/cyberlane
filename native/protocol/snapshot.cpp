// Snapshots on the wire. A view leaves the server in one canonical form (live values rounded to 0.01, entities sorted
// by handle); bots on the server receive exactly this form too, so a bot never knows more than a remote client.
// After the first full snapshot on a connection the server sends deltas: changed fields, new and vanished entities.
#include "protocol/snapshot.h"

#include <algorithm>
#include <tuple>

#include "protocol/messages.h"
#include "sim/types.h"

namespace cl::protocol {

namespace {
template <class T>
using Fields = T;
}

static base::Set<std::string> KEYED();
static bool sameValue(const base::Json& a, const base::Json& b);
static bool isRecord(base::Json v);
static bool isPatch(base::Json v);
static base::Null<base::JsonObject> shallowDiff(base::Json p, base::Json n);
static base::Null<base::JsonObject> listPatch(base::Json a, base::Json b);
static base::Null<Fields<base::JsonObject>> diffFlat(base::JsonObject prev, base::JsonObject next);
static base::JsonObject merge(base::JsonObject old, base::Json fields);

/** Keys of a snapshot that the delta handles field by field; every other key travels whole when it changed. */
static base::Set<std::string> KEYED() {
  static thread_local const base::Set<std::string> value = {"tick",    "window",     "timeSeconds", "winner", "self",
                                                            "players", "structures", "entities",    "seat",   "team"};
  return value;
}

/** Rounds to 0.01. Integers pass unchanged; -0 becomes 0, so that a value survives a JSON round trip unchanged. */
double roundNumber(double v) {
  if (base::isInteger(v)) return v == 0 ? 0 : v;
  const double r = base::round(v * 100) / 100;
  return r == 0 ? 0 : r;
}

/** The canonical wire form of a player view: what a remote client reconstructs and what a server-side bot gets. */
base::Ref<WireViewResult> wireView(base::Ref<sim::PlayerView> view) {
  const auto events = view->events;
  const auto self = view->self;
  const auto players = view->players;
  const auto state = base::toJson(view).asObject();
  state.del("events");
  state.del("self");
  state.del("players");
  const auto build = self->build;
  const auto programs = self->programs;
  const auto live = base::toJson(self).asObject();
  live.del("build");
  live.del("programs");
  // Definitions are inputs to price calculation and to the next purchase, including after a fresh connection.
  const Snapshot snapshot = roundDeep(state);
  const auto roundedSelf = roundDeep(live);
  roundedSelf.set("build", base::toJson(copyViewData(build, false)));
  roundedSelf.set("programs", programs.map([&](base::Ref<sim::ProgramStateView> program) {
    const auto borrowed = program->borrowed;
    const auto status = base::toJson(program).asObject();
    status.del("borrowed");
    const auto result = roundDeep(status);
    if (borrowed.has()) result.set("borrowed", base::toJson(copyViewData(*borrowed, false)));
    return base::Json(result);
  }));
  snapshot.set("self", roundedSelf);
  snapshot.set("players", players.map([&](base::Ref<sim::PlayerInfo> player) {
    const auto build = player->build;
    const auto info = base::toJson(player).asObject();
    info.del("build");
    const auto result = roundDeep(info);
    result.set("build", base::toJson(copyViewData(build, false)));
    return base::Json(result);
  }));
  // Handles are the team's own numbering; sorting by them drops the order of creation, which the view does not
  // otherwise reveal.
  snapshot["entities"].asArray().sort([](base::Json a, base::Json b) { return a["id"].asNumber() - b["id"].asNumber(); });
  return base::make<WireViewResult>({.snapshot = snapshot, .events = roundDeep(events)});
}

base::Ref<sim::PlayerView> toPlayerView(Snapshot snapshot, base::Array<sim::ViewEvent> events) {
  const auto view = snapshot.clone();
  view.set("events", base::toJson(events));
  return base::castJson<base::Ref<sim::PlayerView>>(view);
}

/** The next member that JSON.stringify writes: a member that is undefined is left out. */
static base::JsonObject::NamedEntry nextWritten(const base::JsonObject& object, std::size_t& position) {
  auto entry = object.nextNamed(position);
  while (entry.name != nullptr && entry.value->isUndefined()) entry = object.nextNamed(position);
  return entry;
}

/** What JSON.stringify writes as `null` in a list: null, undefined and the numbers JSON has no text for. */
static bool writtenAsNull(const base::Json& v) {
  const double* number = v.ifNumber();
  return v.isNullish() || (number != nullptr && !base::isFinite(*number));
}

/** Whether `JSON.stringify(a) === JSON.stringify(b)`, found out without writing the texts. */
static bool sameText(const base::Json& a, const base::Json& b) {
  if (a == b) return true;
  if (writtenAsNull(a)) return writtenAsNull(b);
  if (const auto* x = a.ifArray()) {
    const auto* y = b.ifArray();
    return y != nullptr && std::equal(x->peek().begin(), x->peek().end(), y->peek().begin(), y->peek().end(), sameText);
  }
  const auto* x = a.ifObject();
  const auto* y = b.ifObject();
  if (x == nullptr || y == nullptr) return false;
  if (x->hasIndexed() || y->hasIndexed()) return base::stringify(a) == base::stringify(b);
  // The texts are the same only if the members stand in the same order.
  std::size_t atX = 0;
  std::size_t atY = 0;
  for (;;) {
    const auto p = nextWritten(*x, atX);
    const auto q = nextWritten(*y, atY);
    if (p.name == nullptr || q.name == nullptr) return p.name == q.name;
    if (*p.name != *q.name || !sameText(*p.value, *q.value)) return false;
  }
}

static bool sameValue(const base::Json& a, const base::Json& b) {
  if (a == b) return true;
  const auto deep = [](const base::Json& v) {
    return v.isArray() || v.isObject();
  };
  return deep(a) && deep(b) && sameText(a, b);
}

namespace {
/**
 * A list of records with ids (Program states) that kept its length and ids is sent as a patch: per changed record
 * its index and changed fields. `{ "$p": [[index, fields], ...] }`. Lossless; used only where it is shorter.
 */
using ListPatch = base::JsonObject;
}  // namespace

static bool isRecord(base::Json v) {
  return v.isObject();
}

static bool isPatch(base::Json v) {
  return isRecord(v) && v["$p"].isArray() && v.asObject().keys().length() == 1;
}

static base::Null<base::JsonObject> shallowDiff(base::Json p, base::Json n) {
  base::Null<base::JsonObject> out = base::none;
  const auto old = p.asObject();
  n.asObject().eachEntry([&](const std::string& k, const base::Json& now) {
    const base::Json* before = old.peek(k);
    if (sameValue(before != nullptr ? *before : base::Json(), now)) return true;
    if (!out.has()) out = base::JsonObject{};
    out->set(k, now);
    return true;
  });
  return out;
}

static base::Null<ListPatch> listPatch(base::Json a, base::Json b) {
  if (!a.isArray() || !b.isArray() || a.asArray().length() != b.asArray().length() || a.asArray().length() == 0) return base::none;
  const base::JsonArray items;
  for (double i = 0; i < b.asArray().length(); i++) {
    const auto x = a[i];
    const auto y = b[i];
    if (!isRecord(x) || !isRecord(y) || y["id"].isUndefined() || x["id"] != y["id"]) return base::none;
    const auto f = shallowDiff(x, y);
    if (f) items.push(base::JsonArray{i, *f});
  }
  const ListPatch patch = {{"$p", items}};
  return base::length(base::stringify(patch)) < base::length(base::stringify(b)) ? base::Null<ListPatch>(patch) : base::none;
}

/** Fields of `next` that differ from `prev`, or null if none does. Both have the same shape. */
static base::Null<Fields<base::JsonObject>> diffFlat(base::JsonObject prev, base::JsonObject next) {
  base::Null<base::JsonObject> out = base::none;
  if (prev == next) return out;
  // Both have the same shape: a key usually stands at the same place in the other object, and nothing has to be searched.
  std::size_t position = 0;
  next.eachEntry([&](const std::string& k, const base::Json& now) {
    std::size_t after = position;
    const auto beside = prev.nextNamed(after);
    const bool same = beside.name != nullptr && *beside.name == k;
    if (same) position = after;
    const base::Json* old = same ? beside.value : prev.peek(k);
    if (old != nullptr && sameValue(*old, now)) return true;
    const base::Json before = old != nullptr ? *old : base::Json();
    if (old == nullptr && sameValue(before, now)) return true;
    if (!out.has()) out = base::JsonObject{};
    const auto patch = listPatch(before, now);
    out->set(k, patch ? base::Json(*patch) : now);
    return true;
  });
  return out;
}

/** `old` with the changed fields of a delta laid over it; list patches are applied to the old list. */
static base::JsonObject merge(base::JsonObject old, base::Json fields) {
  const auto out = old.clone();
  for (const auto& [k, v] : fields.asObject().entries()) {
    const auto before = out.get(k).orElse(base::Json{});
    if (isPatch(v) && before.isArray()) {
      const auto list = before.asArray().slice();
      for (const auto& [i, f] : base::castJson<base::Array<std::tuple<double, base::JsonObject>>>(v["$p"])) {
        const auto item = list[i].asObject().clone();
        item.assign(f);
        list.set(i, item);
      }
      out.set(k, list);
    } else {
      out.set(k, v);
    }
  }
  return out;
}

/** True if the two snapshots cannot be bridged by a delta (another seat, or the fixed lists changed length). */
bool needsKeyframe(Snapshot prev, Snapshot next) {
  return prev["seat"] != next["seat"] || prev["team"] != next["team"] || prev["players"].asArray().length() != next["players"].asArray().length() ||
         prev["structures"].asArray().length() != next["structures"].asArray().length();
}

/** The part of a delta that is about the team's lists: `players`, `structures`, `add`, `upd` and `del`, as far as needed. */
static base::JsonObject diffLists(Snapshot prev, Snapshot next) {
  const base::JsonObject d;
  for (double i = 0; i < next["players"].asArray().length(); i++) {
    const auto f = diffFlat(prev["players"][i].asObject(), next["players"][i].asObject());
    if (f.has()) {
      if (!d.has("players")) d.set("players", base::JsonArray{});
      d["players"].asArray().push(base::JsonArray{i, *f});
    }
  }
  for (double i = 0; i < next["structures"].asArray().length(); i++) {
    const auto f = diffFlat(prev["structures"][i].asObject(), next["structures"][i].asObject());
    if (f.has()) {
      if (!d.has("structures")) d.set("structures", base::JsonArray{});
      d["structures"].asArray().push(base::JsonArray{i, *f});
    }
  }
  const base::Map<double, base::Json> before;
  for (const auto& e : prev["entities"].asArray()) before.set(e["id"].asNumber(), e);
  for (const auto& e : next["entities"].asArray()) {
    const auto old = before.get(e["id"].asNumber());
    if (!old.has()) {
      if (!d.has("add")) d.set("add", base::JsonArray{});
      d["add"].asArray().push(e);
      continue;
    }
    before.del(e["id"].asNumber());
    const auto f = diffFlat(old->asObject(), e.asObject());
    if (f.has()) {
      if (!d.has("upd")) d.set("upd", base::JsonArray{});
      const auto update = f->clone();
      update.set("id", e["id"]);
      d["upd"].asArray().push(update);
    }
  }
  for (const auto& id : before.keys()) {
    if (!d.has("del")) d.set("del", base::JsonArray{});
    d["del"].asArray().push(id);
  }
  return d;
}

base::JsonObject SharedDeltas::lists(Snapshot prev, Snapshot next) {
  const base::Array<base::Json> from{prev["players"], prev["structures"], prev["entities"]};
  const base::Array<base::Json> to{next["players"], next["structures"], next["entities"]};
  const auto same = [](base::Array<base::Json> a, base::Array<base::Json> b) {
    return a.every([&](base::Json list, double i) { return list == b[i]; });
  };
  // By identity, and the lists of the last answer are held here: no other list can have come to stand at their address.
  if (!last.has() || !same(from, lastFrom) || !same(to, lastTo)) {
    last = diffLists(prev, next);
    lastFrom = from;
    lastTo = to;
  }
  return *last;
}

std::string SharedDeltas::encode(const ViewMessage& msg) {
  // The values stay held until the next tick, so that no other can have come to stand at the address of one of them.
  const double tick = msg.s["tick"].asNumber();
  if (tick != writtenAt) written.clear();
  writtenAt = tick;
  std::string out;
  out.reserve(msg.key ? 16384 : 4096);
  out += msg.key ? R"({"t":"view","key":true,"s":{)" : R"({"t":"view","key":false,"s":{)";
  const std::size_t start = out.size();
  msg.s.eachEntry([&](const std::string& key, const base::Json& value) {
    if (value.isUndefined()) return true;
    if (out.size() > start) out += ',';
    base::Json(key).appendTo(out);
    out += ':';
    // Of what several seats get only lists are worth the search. `self` is one seat's own.
    if (!value.isArray()) {
      value.appendTo(out);
      return true;
    }
    for (const auto& [list, text] : written) {
      if (list == value) {
        out += text;
        return true;
      }
    }
    const std::size_t from = out.size();
    value.appendTo(out);
    written.emplace_back(value, out.substr(from));
    return true;
  });
  out += R"(},"e":)";
  base::toJson(msg.e).appendTo(out);
  out += '}';
  return out;
}

SnapshotDelta diffSnapshot(Snapshot prev, Snapshot next, base::Null<base::Ref<SharedDeltas>> shared) {
  const SnapshotDelta d{{"tick", next["tick"]}, {"window", next["window"]}, {"timeSeconds", next["timeSeconds"]}};
  if (next["winner"] != prev["winner"]) d.set("winner", next["winner"]);
  const auto self = diffFlat(prev["self"].asObject(), next["self"].asObject());
  if (self.has()) d.set("self", *self);
  d.assign(shared ? shared->lists(prev, next) : diffLists(prev, next));
  // Whole-value fields (zones, and whatever a later milestone adds to the view): sent when they changed, so that
  // a field the delta does not know is never silently frozen at its keyframe value.
  const base::Json p = prev;
  const base::Json n = next;
  const auto out = d;
  for (const auto& k : next.keys()) {
    if (KEYED().has(k) || sameValue(p[k], n[k])) continue;
    out.set(k, n[k]);
  }
  return d;
}

/**
 * Applies a delta and returns the new snapshot. `prev` is not changed; unchanged entities, players and structures
 * are shared with it, so snapshots must be treated as immutable.
 */
Snapshot applyDelta(Snapshot prev, SnapshotDelta d) {
  const auto players = prev["players"].asArray().slice();
  for (const auto& [i, f] : base::castJson<base::Array<std::tuple<double, base::Json>>>(d.get("players").orElse(base::JsonArray{}))) {
    if (players.get(i).orElse(base::Json{}).truthy()) players.set(i, merge(players[i].asObject(), f));
  }
  const auto structures = prev["structures"].asArray().slice();
  for (const auto& [i, f] : base::castJson<base::Array<std::tuple<double, base::Json>>>(d.get("structures").orElse(base::JsonArray{}))) {
    if (structures.get(i).orElse(base::Json{}).truthy()) structures.set(i, merge(structures[i].asObject(), f));
  }
  const base::Map<double, base::Json> byId;
  for (const auto& e : prev["entities"].asArray()) byId.set(e["id"].asNumber(), e);
  for (const auto& id : d.get("del").orElse(base::JsonArray{}).asArray()) byId.del(id.asNumber());
  for (const auto& u : d.get("upd").orElse(base::JsonArray{}).asArray()) {
    const auto old = byId.get(u["id"].asNumber());
    if (old.has()) byId.set(u["id"].asNumber(), merge(old->asObject(), u));
  }
  for (const auto& e : d.get("add").orElse(base::JsonArray{}).asArray()) byId.set(e["id"].asNumber(), e);
  const auto entities = byId.values().toArray().sort([](base::Json a, base::Json b) { return a["id"].asNumber() - b["id"].asNumber(); });
  const base::JsonObject whole;
  const auto raw = d;
  for (const auto& k : raw.keys()) {
    if (!KEYED().has(k) && k != "add" && k != "upd" && k != "del") whole.set(k, raw[k]);
  }
  const auto result = prev.clone();
  result.assign(whole);
  result.set("tick", d["tick"]);
  result.set("window", d["window"]);
  result.set("timeSeconds", d["timeSeconds"]);
  result.set("winner", d.has("winner") ? d["winner"] : prev["winner"]);
  result.set("self", d.get("self").orElse(base::Json{}).truthy() ? base::Json(merge(prev["self"].asObject(), d["self"])) : prev["self"]);
  result.set("players", players);
  result.set("structures", structures);
  result.set("entities", entities);
  return result;
}

/** The next message will carry a full snapshot (new connection, reconnect, or a skipped message). */
void ViewEncoder::reset() {
  this->prev = base::none;
}

base::Ref<ViewMessage> ViewEncoder::message(Snapshot snapshot, base::Array<sim::ViewEvent> events, base::Null<base::Ref<SharedDeltas>> shared) {
  const auto prev = this->prev;
  this->prev = snapshot;
  if (!prev || needsKeyframe(*prev, snapshot)) return base::make<ViewMessage>({.t = ServerMessageTag::view, .key = true, .s = snapshot, .e = events});
  return base::make<ViewMessage>({.t = ServerMessageTag::view, .key = false, .s = diffSnapshot(*prev, snapshot, shared), .e = events});
}

void ViewDecoder::reset() {
  this->snapshot = base::none;
}

base::Null<base::Ref<sim::PlayerView>> ViewDecoder::apply(base::Ref<ViewMessage> msg) {
  if (msg->key) {
    this->snapshot = msg->s;
  } else {
    if (!this->snapshot) return base::none;
    this->snapshot = applyDelta(*this->snapshot, msg->s);
  }
  return toPlayerView(*this->snapshot, msg->e);
}

}  // namespace cl::protocol
