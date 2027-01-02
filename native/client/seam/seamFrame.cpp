#include "client/seam/seamFrame.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <iterator>
#include <string_view>
#include <unordered_set>
#include <utility>

#include "base/base.h"
#include "client/figureTable.h"
#include "client/shop/sheetIcons.h"

namespace cl::client {

namespace {

using base::Json;
using Items = std::vector<Json>;

// ---- Reading a value whose shape is not promised: a missing part, a null or a value of another type is the fallback.

Json at(const Json& j, const char* key) {
  return j.isObject() ? j[key] : Json();
}

bool has(const Json& j, const char* key) {
  return !at(j, key).isNullish();
}

double num(const Json& j, const char* key, double fallback = 0) {
  const Json v = at(j, key);
  return v.isNumber() ? v.asNumber() : fallback;
}

float real(const Json& j, const char* key, float fallback = 0.f) {
  return static_cast<float>(num(j, key, static_cast<double>(fallback)));
}

int wholeOf(double v, int fallback) {
  if (!(v > -2147483648.0 && v < 2147483648.0)) return fallback;
  return static_cast<int>(v);
}

int whole(const Json& j, const char* key, int fallback = 0) {
  return wholeOf(num(j, key, static_cast<double>(fallback)), fallback);
}

std::uint32_t count(const Json& j, const char* key) {
  const double v = num(j, key, 0);
  if (!(v >= 0 && v < 4294967296.0)) return 0;
  return static_cast<std::uint32_t>(v);
}

std::string text(const Json& j, const char* key) {
  const Json v = at(j, key);
  return v.isString() ? v.asString() : std::string();
}

bool flag(const Json& j, const char* key, bool fallback = false) {
  const Json v = at(j, key);
  return v.isBool() ? v.asBool() : fallback;
}

Items items(const Json& v) {
  Items out;
  if (!v.isArray()) return out;
  const base::JsonArray list = v.asArray();
  const auto n = static_cast<std::size_t>(list.length());
  out.reserve(n);
  for (std::size_t i = 0; i < n; ++i) out.push_back(list[static_cast<double>(i)]);
  return out;
}

Items list(const Json& j, const char* key) {
  return items(at(j, key));
}

view::Vec2 point(const Json& j) {
  return view::Vec2{real(j, "x"), real(j, "y")};
}

view::Vec2 vec(const Json& j, const char* key, view::Vec2 fallback = view::Vec2{0.f, 0.f}) {
  const Json p = at(j, key);
  return p.isObject() ? point(p) : fallback;
}

/** An enum by the name of its enumerator: `names` in the enum's order; an unknown name is the fallback. */
template <class E>
E named(std::string_view name, std::initializer_list<std::string_view> names, E fallback) {
  std::size_t i = 0;
  for (const std::string_view candidate : names) {
    if (candidate == name) return static_cast<E>(i);
    ++i;
  }
  return fallback;
}

view::Team teamOf(std::string_view name) {
  return named(name, {"A", "B", "Neutral"}, view::Team::Neutral);
}

view::Relation relationOf(std::string_view name) {
  return named(name, {"Self", "Ally", "Enemy", "Neutral"}, view::Relation::Neutral);
}

view::AimShape shapeOf(std::string_view name) {
  return named(name, {"None", "Self", "Target", "Line", "Cone", "Circle", "Nova", "Move"}, view::AimShape::None);
}

view::EntityKind entityKindOf(std::string_view name) {
  return named(name, {"Operative", "Drone", "Neutral", "Projectile", "Pickup", "Sensor"}, view::EntityKind::Drone);
}

view::Stops stopsOf(std::string_view name) {
  return named(name, {"None", "All", "Enemy"}, view::Stops::None);
}

view::ObjectiveType objectiveTypeOf(std::string_view name) {
  return named(name, {"Relay", "Wrecker"}, view::ObjectiveType::Relay);
}

// ---- Wording, as the browser's views word it.

/** `String(n)`. */
std::string digits(double n) {
  return base::str(n);
}

/** `n.toLocaleString("en-US")` for the amounts of the interface: the whole part in groups of three. */
std::string grouped(double n) {
  const std::string plain = base::str(n);
  const std::size_t start = !plain.empty() && plain[0] == '-' ? 1 : 0;
  std::size_t end = start;
  while (end < plain.size() && plain[end] >= '0' && plain[end] <= '9') ++end;
  std::string out = plain.substr(0, start);
  for (std::size_t i = start; i < end; ++i) {
    if (i > start && (end - i) % 3 == 0) out.push_back(',');
    out.push_back(plain[i]);
  }
  out.append(plain, end, std::string::npos);
  return out;
}

/** `n.toFixed(2)`. */
std::string fixed2(double n) {
  char buffer[64] = {};
  std::snprintf(buffer, sizeof(buffer), "%.2f", n);
  return std::string(buffer);
}

/** The parts that are not empty, joined with the interface's dot. */
std::string dotted(std::initializer_list<std::string> parts) {
  std::string out;
  for (const std::string& part : parts) {
    if (part.empty()) continue;
    if (!out.empty()) out.append(" · ");
    out.append(part);
  }
  return out;
}

std::string lowered(std::string s) {
  for (char& c : s) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return s;
}

std::string capitalised(std::string s) {
  if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = static_cast<char>(s[0] - 'a' + 'A');
  return s;
}

bool startsWithNoCase(const std::string& s, std::string_view prefix) {
  return s.size() >= prefix.size() && lowered(s.substr(0, prefix.size())) == prefix;
}

/** A Program tile as content/program-icons.json writes it: "<set>/<nn>". */
std::string tileCode(const Json& icon) {
  const std::string set = text(icon, "set");
  if (set.empty()) return {};
  const int n = whole(icon, "tile");
  return base::cat(set, "/", n < 10 ? "0" : "", digits(static_cast<double>(n)));
}

bool locked(const Json& offer) {
  return !text(offer, "lock").empty();
}

/** A step that pays back and costs nothing (a switch to something cheaper): the green price and the return glyph. */
bool paysBack(const Json& offer) {
  return num(offer, "refund") > 0 && num(offer, "price") == 0;
}

std::string toggleMark(bool open) {
  return open ? "▾" : "+";
}

/** Lays one frame into the storage of a SeamFrame. */
struct Mapper {
  std::deque<std::string>& strings;
  std::vector<std::shared_ptr<void>>& lists;
  /** The viewer's team and entity, known while a match is in the frame. */
  std::string ownTeam;
  view::EntityId ownEntity = view::kNoEntity;
  std::string ownFigure;
  /** The rows of the sheet the keyboard cursor can stand on. */
  std::unordered_set<std::string> navRows;
  /** The Program visuals of the sheet's rows, by row key (the shop's `art`, interface.ts sheetArt). */
  Json shopArt;
  /** Puts the client's instants on `Frame::now` (seamFrame.h); `begin` is called in `frame` once `now` is known. */
  DisplayClock& clock;
  std::optional<double> clientNowMs;
  /** The open shop's last purchase or sale and the time of its row error, for the rows' notices and the wallet's pill. */
  Json shopFeedback;
  Json shopErrorAt;

  /** An instant the client stamped in milliseconds of its clock, on the display clock; missing or 0 is 0 (never). */
  view::Seconds displayTime(const Json& j, const char* key) { return clock.place(num(j, key, 0)); }
  /** The same for an instant the client's logic wrote in seconds of its clock (the cast, the order, the sound's cues). */
  view::Seconds displaySeconds(const Json& j, const char* key) { return clock.place(num(j, key, 0) * 1000.0); }

  // ---- Storage.

  view::Text keep(std::string s) {
    if (s.empty()) return {};
    strings.push_back(std::move(s));
    return view::Text(strings.back());
  }

  view::Text txt(const Json& j, const char* key) { return keep(text(j, key)); }

  template <class T>
  view::List<T> keepList(std::vector<T> values) {
    if (values.empty()) return {};
    auto held = std::make_shared<std::vector<T>>(std::move(values));
    lists.push_back(held);
    return view::List<T>(held->data(), held->size());
  }

  template <class T, class F>
  view::List<T> each(const Items& from, F make) {
    std::vector<T> out;
    out.reserve(from.size());
    for (const Json& item : from) out.push_back(make(item));
    return keepList(std::move(out));
  }

  view::List<view::Text> texts(const Json& j, const char* key) {
    return each<view::Text>(list(j, key), [&](const Json& item) { return keep(item.isString() ? item.asString() : std::string()); });
  }

  /** How a team of the match stands to the viewer; a part that names no team is neutral. */
  view::Relation side(const std::string& team) const {
    if (team != "A" && team != "B") return view::Relation::Neutral;
    if (ownTeam.empty()) return view::Relation::Neutral;
    return team == ownTeam ? view::Relation::Ally : view::Relation::Enemy;
  }

  // ---- The match: written in the seam's shape (port/client/headless/frame.ts).

  view::Action action(const Json& j) {
    view::Action a;
    if (!j.isObject()) return a;
    a.kind =
        named(text(j, "kind"), {"Idle", "Move", "Attack", "Cast", "Channel", "Dash", "Displaced", "Stunned", "Uplink", "Dead", "Spawn", "Victory"},
              view::ActionKind::Idle);
    a.serial = count(j, "serial");
    a.startedAt = num(j, "startedAt");
    a.releaseAt = num(j, "releaseAt");
    a.endsAt = num(j, "endsAt");
    a.target = whole(j, "target", view::kNoEntity);
    a.aim = vec(j, "aim");
    a.reach = real(j, "reach");
    a.program = txt(j, "program");
    a.shape = shapeOf(text(j, "shape"));
    a.combo = whole(j, "combo");
    a.progress = real(j, "progress");
    a.anticipation = real(j, "anticipation");
    a.predicted = flag(j, "predicted");
    return a;
  }

  view::Bar bar(const Json& j) {
    view::Bar b;
    if (!j.isObject()) return b;
    b.shown = flag(j, "shown");
    b.integrity = real(j, "integrity");
    b.maxIntegrity = real(j, "maxIntegrity");
    b.segments = whole(j, "segments");
    b.recentLoss = real(j, "recentLoss");
    b.width = real(j, "width");
    b.thickness = real(j, "thickness");
    b.above = real(j, "above");
    b.lastHitMark = real(j, "lastHitMark");
    b.attackCharge = real(j, "attackCharge");
    b.rank = named(text(j, "rank"), {"Other", "Operative", "Focus", "Own"}, view::BarRank::Other);
    b.dimmed = flag(j, "dimmed");
    b.label = txt(j, "label");
    return b;
  }

  view::Entity entity(const Json& j) {
    view::Entity e;
    e.id = whole(j, "id", view::kNoEntity);
    e.kind = entityKindOf(text(j, "kind"));
    e.subtype = txt(j, "subtype");
    e.team = teamOf(text(j, "team"));
    e.relation = relationOf(text(j, "relation"));
    e.seat = whole(j, "seat", view::kNoSeat);
    e.lane = txt(j, "lane");
    e.pos = vec(j, "pos");
    e.facing = vec(j, "facing", view::Vec2{0.f, 1.f});
    e.travel = vec(j, "travel");
    e.speed = real(j, "speed");
    e.radius = real(j, "radius");
    e.presence = real(j, "presence", 1.f);
    e.action = action(at(j, "action"));
    e.integrity = real(j, "integrity");
    e.maxIntegrity = real(j, "maxIntegrity");
    e.shield = real(j, "shield");
    e.moveSpeed = real(j, "moveSpeed");
    e.disabled = flag(j, "disabled");
    e.rooted = flag(j, "rooted");
    e.inert = flag(j, "inert");
    e.hidden = flag(j, "hidden");
    e.concealed = real(j, "concealed");
    e.decoy = flag(j, "decoy");
    e.predicted = flag(j, "predicted");
    e.statuses = each<view::Status>(list(j, "statuses"), [&](const Json& s) {
      view::Status out;
      out.kind = named(text(s, "kind"),
                       {"Slow", "Haste", "Stun", "Root", "Airborne", "Buff", "Debuff", "Shield", "Dot", "Hot", "Stack", "Reveal", "Empower"},
                       view::StatusKind::Buff);
      out.rules = txt(s, "rules");
      out.name = txt(s, "name");
      out.value = real(s, "value");
      out.endsAt = num(s, "endsAt");
      out.hostile = flag(s, "hostile");
      return out;
    });
    e.buffs = each<view::CampBuff>(list(j, "buffs"), [&](const Json& b) {
      view::CampBuff out;
      out.id = txt(b, "name");
      out.name = out.id;
      out.endsAt = num(b, "endsAt");
      out.left = real(b, "left", 1.f);
      return out;
    });
    e.targetId = whole(j, "targetId", view::kNoEntity);
    e.sourceId = whole(j, "sourceId", view::kNoEntity);
    e.program = txt(j, "program");
    e.rangeLeft = real(j, "rangeLeft");
    e.expiresAt = num(j, "expiresAt");
    e.lasts = num(j, "lasts");
    e.buffLasts = num(j, "buffLasts");
    e.dropped = flag(j, "dropped");
    e.bar = bar(at(j, "bar"));
    const Json ring = at(j, "ring");
    e.ring.shown = flag(ring, "shown");
    e.ring.radius = real(ring, "radius");
    e.ring.hovered = flag(ring, "hovered");
    e.ring.targeted = flag(ring, "targeted");
    return e;
  }

  view::Structure structure(const Json& j) {
    view::Structure s;
    s.id = whole(j, "id", view::kNoEntity);
    s.mapId = txt(j, "mapId");
    s.team = teamOf(text(j, "team"));
    s.relation = relationOf(text(j, "relation"));
    s.kind = txt(j, "kind");
    s.lane = txt(j, "lane");
    s.pos = vec(j, "pos");
    s.radius = real(j, "radius");
    s.attackRange = real(j, "attackRange");
    s.status = named(text(j, "status"), {"Up", "Down", "Destroyed"}, view::StructureStatus::Up);
    s.vulnerable = flag(j, "vulnerable");
    s.backOnlineAt = num(j, "backOnlineAt");
    s.visible = flag(j, "visible");
    s.integrity = real(j, "integrity");
    s.maxIntegrity = real(j, "maxIntegrity");
    s.targetId = whole(j, "targetId", view::kNoEntity);
    s.aim = vec(j, "aim", view::Vec2{0.f, 1.f});
    s.rangeShown = real(j, "rangeShown");
    s.action = action(at(j, "action"));
    s.bar = bar(at(j, "bar"));
    return s;
  }

  view::Zone zone(const Json& j) {
    view::Zone z;
    z.id = whole(j, "id", view::kNoEntity);
    z.kind = named(text(j, "kind"), {"Zone", "Telegraph", "Trap", "Barrier", "Portal", "Wall", "Pickup", "Smoke", "Brush", "TimeStop"},
                   view::ZoneKind::Zone);
    z.team = teamOf(text(j, "team"));
    z.relation = relationOf(text(j, "relation"));
    z.pos = vec(j, "pos");
    z.radius = real(j, "radius");
    z.startedAt = num(j, "startedAt");
    z.endsAt = num(j, "endsAt");
    z.predicted = flag(j, "predicted");
    z.follows = flag(j, "follows");
    z.stopsMove = stopsOf(text(j, "stopsMove"));
    z.stopsShots = stopsOf(text(j, "stopsShots"));
    z.sourceId = whole(j, "sourceId", view::kNoEntity);
    z.program = txt(j, "program");
    return z;
  }

  view::Camp camp(const Json& j) {
    view::Camp c;
    c.id = txt(j, "id");
    c.type = txt(j, "type");
    c.buff = txt(j, "buff");
    c.pos = vec(j, "pos");
    c.state = named(text(j, "state"), {"Unknown", "Up", "Cleared"}, view::CampState::Unknown);
    c.respawnAt = num(j, "respawnAt");
    return c;
  }

  view::Objective objective(const Json& j) {
    view::Objective o;
    o.id = txt(j, "id");
    o.type = objectiveTypeOf(text(j, "type"));
    o.pos = vec(j, "pos");
    o.radius = real(j, "radius");
    o.entityId = whole(j, "entityId", view::kNoEntity);
    o.visible = flag(j, "visible");
    o.up = flag(j, "up");
    o.opensAt = num(j, "opensAt");
    o.owned = flag(j, "owned");
    o.owner = teamOf(text(j, "owner"));
    o.ownerRelation = relationOf(text(j, "ownerRelation"));
    o.lockedUntil = num(j, "lockedUntil");
    o.captureRadius = real(j, "captureRadius");
    o.capturing = flag(j, "capturing");
    o.capturingRelation = relationOf(text(j, "capturingRelation"));
    o.captureProgress = real(j, "captureProgress");
    o.respawnAt = num(j, "respawnAt");
    o.lane = txt(j, "lane");
    return o;
  }

  view::List<view::EntityId> ids(const Json& j, const char* key) {
    return each<view::EntityId>(list(j, key),
                                [](const Json& id) { return id.isNumber() ? wholeOf(id.asNumber(), view::kNoEntity) : view::kNoEntity; });
  }

  /** One beat; false for a type the seam has no beat for. */
  bool event(const Json& j, view::Event& out) {
    out.at = num(j, "at");
    out.tick = whole(j, "tick", -1);
    const std::string type = text(j, "type");
    if (type == "AttackWindup") {
      view::AttackWindup b;
      b.attacker = whole(j, "attacker", view::kNoEntity);
      b.target = whole(j, "target", view::kNoEntity);
      b.targetPos = vec(j, "targetPos");
      b.releaseAt = num(j, "releaseAt");
      b.combo = whole(j, "combo");
      b.melee = flag(j, "melee");
      b.predicted = flag(j, "predicted");
      out.beat = b;
    } else if (type == "AttackRelease") {
      view::AttackRelease b;
      b.attacker = whole(j, "attacker", view::kNoEntity);
      b.target = whole(j, "target", view::kNoEntity);
      b.extraTargets = ids(j, "extraTargets");
      b.from = vec(j, "from");
      b.to = vec(j, "to");
      b.impactAt = num(j, "impactAt");
      b.melee = flag(j, "melee");
      b.combo = whole(j, "combo");
      b.shot = whole(j, "shot", view::kNoEntity);
      b.predicted = flag(j, "predicted");
      out.beat = b;
    } else if (type == "AttackArc") {
      view::AttackArc b;
      b.attacker = whole(j, "attacker", view::kNoEntity);
      b.targets = ids(j, "targets");
      b.program = txt(j, "program");
      out.beat = b;
    } else if (type == "PredictionRetracted") {
      view::PredictionRetracted b;
      b.entity = whole(j, "entity", view::kNoEntity);
      b.actionSerial = count(j, has(j, "actionSerial") ? "actionSerial" : "n");
      out.beat = b;
    } else if (type == "Damage") {
      view::Damage b;
      b.target = whole(j, "target", view::kNoEntity);
      b.attacker = whole(j, "attacker", view::kNoEntity);
      b.pos = vec(j, "pos");
      b.amount = real(j, "amount");
      b.absorbed = real(j, "absorbed");
      b.combo = whole(j, "combo");
      b.melee = flag(j, "melee");
      b.damageType = named(text(j, "damageType"), {"Kinetic", "Tech", "Override"}, view::DamageType::Kinetic);
      b.sourceKind =
          named(text(j, "sourceKind"), {"BasicAttack", "Program", "Daemon", "Dot", "Summon", "Reflect", "World", "Structure", "Drone", "Neutral"},
                view::SourceKind::BasicAttack);
      b.program = txt(j, "program");
      b.critical = flag(j, "critical");
      b.ultimate = flag(j, "ultimate");
      b.shape = shapeOf(text(j, "shape"));
      b.heavy = flag(j, "heavy");
      b.priority = named(text(j, "priority"), {"Ambient", "Observed", "Personal", "Danger"}, view::Damage::Priority::Ambient);
      b.lethal = flag(j, "lethal");
      out.beat = b;
    } else if (type == "Heal") {
      view::Heal b;
      b.target = whole(j, "target", view::kNoEntity);
      b.source = whole(j, "source", view::kNoEntity);
      b.pos = vec(j, "pos");
      b.amount = real(j, "amount");
      out.beat = b;
    } else if (type == "CastStart") {
      view::CastStart b;
      b.caster = whole(j, "caster", view::kNoEntity);
      b.program = txt(j, "program");
      b.shape = shapeOf(text(j, "shape"));
      b.aim = named(text(j, "aim"), {"None", "Point", "Ally", "Enemy"}, view::CastAim::None);
      b.target = whole(j, "target", view::kNoEntity);
      b.from = vec(j, "from");
      b.to = vec(j, "to");
      b.releaseAt = num(j, "releaseAt");
      b.stage = whole(j, "stage", 1);
      b.ultimate = flag(j, "ultimate");
      b.dashLength = real(j, "dashLength");
      b.predicted = flag(j, "predicted");
      out.beat = b;
    } else if (type == "CastEnded") {
      view::CastEnded b;
      b.program = txt(j, "program");
      b.reason = txt(j, "reason");
      out.beat = b;
    } else if (type == "Death") {
      view::Death b;
      b.entity = whole(j, "entity", view::kNoEntity);
      b.kind = entityKindOf(text(j, "kind"));
      b.subtype = txt(j, "subtype");
      b.relation = relationOf(text(j, "relation"));
      b.pos = vec(j, "pos");
      b.facing = vec(j, "facing", view::Vec2{0.f, 1.f});
      out.beat = b;
    } else if (type == "Respawn") {
      view::Respawn b;
      b.entity = whole(j, "entity", view::kNoEntity);
      b.pos = vec(j, "pos");
      out.beat = b;
    } else if (type == "Kill") {
      view::Kill b;
      b.victim = whole(j, "victim", view::kNoSeat);
      b.killer = whole(j, "killer", view::kNoSeat);
      b.assists = each<view::Seat>(list(j, "assists"),
                                   [](const Json& seat) { return seat.isNumber() ? wholeOf(seat.asNumber(), view::kNoSeat) : view::kNoSeat; });
      out.beat = b;
    } else if (type == "StructureChanged") {
      view::StructureChanged b;
      b.structure = whole(j, "structure", view::kNoEntity);
      b.kind = txt(j, "kind");
      b.relation = relationOf(text(j, "relation"));
      b.pos = vec(j, "pos");
      b.change = named(text(j, "change"), {"Destroyed", "Down", "Restored"}, view::StructureChange::Down);
      out.beat = b;
    } else if (type == "WaveLeft") {
      view::WaveLeft b;
      b.wave = whole(j, "wave");
      out.beat = b;
    } else if (type == "PickupTaken") {
      view::PickupTaken b;
      b.entity = whole(j, "entity", view::kNoEntity);
      b.buff = txt(j, "buff");
      b.pos = vec(j, "pos");
      b.lasts = num(j, "lasts");
      out.beat = b;
    } else if (type == "ObjectiveChanged") {
      view::ObjectiveChanged b;
      b.objective = objectiveTypeOf(text(j, "objective"));
      b.change = named(text(j, "change"), {"Captured", "Spawned", "Taken"}, view::ObjectiveChange::Captured);
      b.hasTeam = flag(j, "hasTeam");
      b.relation = relationOf(text(j, "relation"));
      b.pos = vec(j, "pos");
      b.lane = txt(j, "lane");
      out.beat = b;
    } else if (type == "Credits") {
      view::Credits b;
      b.amount = real(j, "amount");
      b.reason = txt(j, "reason");
      out.beat = b;
    } else if (type == "LastHit") {
      view::LastHit b;
      b.target = whole(j, "target", view::kNoEntity);
      b.pos = vec(j, "pos");
      b.neutral = flag(j, "neutral");
      b.subtype = txt(j, "subtype");
      b.denied = flag(j, "denied");
      b.credits = real(j, "credits");
      out.beat = b;
    } else if (type == "Purchase") {
      view::Purchase b;
      b.cost = real(j, "cost");
      b.refund = real(j, "refund");
      out.beat = b;
    } else if (type == "Rejected") {
      view::Rejected b;
      b.command = txt(j, "command");
      b.reason = txt(j, "reason");
      out.beat = b;
    } else if (type == "Uplink") {
      view::Uplink b;
      b.entity = whole(j, "entity", view::kNoEntity);
      b.step = named(text(j, "step"), {"Start", "Break", "Depart", "Arrive"}, view::UplinkStep::Start);
      b.pos = vec(j, "pos");
      out.beat = b;
    } else if (type == "Relocation") {
      view::Relocation b;
      b.from = vec(j, "from");
      b.to = vec(j, "to");
      out.beat = b;
    } else if (type == "MatchEnded") {
      view::MatchEnded b;
      b.draw = flag(j, "draw");
      b.winner = relationOf(text(j, "winner"));
      out.beat = b;
    } else if (type == "ClockMark") {
      view::ClockMark b;
      b.id = txt(j, "id");
      out.beat = b;
    } else {
      return false;
    }
    return true;
  }

  view::Meter meter(const Json& j) {
    view::Meter m;
    m.value = real(j, "value");
    m.max = real(j, "max");
    m.ratePerSecond = real(j, "ratePerSecond");
    return m;
  }

  /** The own Operative; the action bar's slots take their key, icon and wording from the bar's model (`bar`). */
  view::Self self(const Json& j, const Json& bar) {
    view::Self s;
    if (!j.isObject()) return s;
    s.entity = whole(j, "entity", view::kNoEntity);
    s.seat = whole(j, "seat", view::kNoSeat);
    s.team = named(text(j, "team"), {"A", "B", "Neutral"}, view::Team::A);
    s.alive = flag(j, "alive");
    s.respawnAt = num(j, "respawnAt");
    s.integrity = meter(at(j, "integrity"));
    s.bandwidth = meter(at(j, "bandwidth"));
    s.energy = meter(at(j, "energy"));
    s.shield = real(j, "shield");
    s.compute = real(j, "compute");
    s.credits = real(j, "credits");
    s.buildPrice = real(j, "buildPrice");
    s.revision = whole(j, "revision");
    s.attackDamage = real(j, "attackDamage");
    s.attackRange = real(j, "attackRange");
    s.attackInterval = real(j, "attackInterval");
    s.attackReadyAt = num(j, "attackReadyAt");
    s.moveSpeed = real(j, "moveSpeed");
    s.visionRange = real(j, "visionRange");
    s.plating = real(j, "plating");
    s.firewall = real(j, "firewall");
    s.projectileSpeed = real(j, "projectileSpeed");
    s.resilience = real(j, "resilience");
    s.critChance = real(j, "critChance");
    s.lifesteal = real(j, "lifesteal");
    s.kineticPen = real(j, "kineticPen");
    s.techPen = real(j, "techPen");
    s.healPower = real(j, "healPower");
    s.rechargeHaste = real(j, "rechargeHaste");
    s.inBase = flag(j, "inBase");
    s.inCover = flag(j, "inCover");
    s.hidden = flag(j, "hidden");
    s.canShop = flag(j, "canShop");
    s.order = named(text(j, "order"), {"None", "Move", "Attack", "AttackMove"}, view::Order::None);
    s.targetId = whole(j, "targetId", view::kNoEntity);
    s.route = each<view::Vec2>(list(j, "route"), [](const Json& p) { return point(p); });
    s.hasOrderPoint = flag(j, "hasOrderPoint");
    s.orderPoint = vec(j, "orderPoint");
    s.orderAt = displaySeconds(j, "orderAt");
    s.orderMark = named(text(j, "orderMark"), {"None", "Move", "AttackMove", "Refused"}, view::OrderMark::None);
    s.orderTarget = whole(j, "orderTarget", view::kNoEntity);
    const Json aim = at(j, "aim");
    s.aim.shown = flag(aim, "shown");
    s.aim.slot = whole(aim, "slot", -1);
    s.aim.shape = shapeOf(text(aim, "shape"));
    s.aim.from = vec(aim, "from");
    s.aim.to = vec(aim, "to");
    s.aim.range = real(aim, "range");
    s.aim.width = real(aim, "width");
    s.aim.angle = real(aim, "angle");
    s.aim.radius = real(aim, "radius");
    s.aim.valid = flag(aim, "valid");
    s.aim.snapTarget = whole(aim, "snapTarget", view::kNoEntity);

    // The bar's model shows one layer of twelve slots and the Uplink; a slot of the other layer has no entry in it.
    const Items shownSlots = list(bar, "visible");
    const int firstShown = flag(bar, "shifted") ? 12 : 0;
    const Json innate = at(bar, "innate");
    s.programs = each<view::ProgramSlot>(list(j, "programs"), [&](const Json& p) {
      view::ProgramSlot slot;
      slot.slot = whole(p, "slot");
      slot.uplink = flag(p, "uplink");
      slot.lock =
          named(text(p, "lock"), {"None", "NoCharge", "NoBandwidth", "NoEnergy", "NoIntegrity", "NoCredits", "Disabled", "OutOfRange", "Busy"},
                view::SlotLock::None);
      slot.stages = whole(p, "stages", 1);
      slot.stageStartedAt = num(p, "stageStartedAt");
      slot.castAt = displaySeconds(p, "castAt");
      slot.id = txt(p, "id");
      slot.name = txt(p, "name");
      slot.shape = shapeOf(text(p, "shape"));
      slot.range = real(p, "range");
      slot.width = real(p, "width");
      slot.angle = real(p, "angle");
      slot.radius = real(p, "radius");
      slot.charges = whole(p, "charges");
      slot.maxCharges = whole(p, "maxCharges");
      slot.fill = real(p, "fill");
      slot.chargeReadyAt = num(p, "chargeReadyAt");
      slot.stage = whole(p, "stage");
      slot.stageEndsAt = num(p, "stageEndsAt");
      slot.on = flag(p, "on");
      slot.bandwidthCost = real(p, "bandwidthCost");
      slot.energyCost = real(p, "energyCost");
      slot.integrityCost = real(p, "integrityCost");
      slot.creditsCost = real(p, "creditsCost");
      slot.ready = flag(p, "ready");
      slot.blocked = txt(p, "blocked");
      slot.queued = flag(p, "queued");
      slot.borrowed = flag(p, "borrowed");
      Json shown;
      const int index = slot.slot - firstShown;
      if (slot.uplink) {
        shown = innate;
      } else if (index >= 0 && static_cast<std::size_t>(index) < shownSlots.size()) {
        shown = shownSlots[static_cast<std::size_t>(index)];
      }
      slot.key = txt(shown, "key");
      const Json program = at(shown, "program");
      const Json visual = at(program, "visual");
      if (visual.isObject() && text(visual, "id") == text(p, "id")) {
        slot.icon = keep(tileCode(visual));
        slot.tint = txt(visual, "tint");
        slot.chargeTime = txt(program, "chargeTime");
        slot.cost = txt(program, "costLabel");
      }
      return slot;
    });
    return s;
  }

  // ---- The HUD: the browser's models (port/client/headless/interface.ts) into view/hud.h.

  view::ScoreProgram programChip(const Json& j, const Json& icon) {
    view::ScoreProgram p;
    p.icon = keep(tileCode(icon));
    p.tint = keep(has(icon, "filter") ? text(icon, "filter") : text(icon, "tint"));
    p.name = txt(j, "name");
    p.tip = txt(j, "details");
    return p;
  }

  view::TeamStrip strip(const Json& j) {
    view::TeamStrip s;
    s.name = txt(j, "name");
    s.relation = side(text(j, "team"));
    s.score = whole(j, "score");
    s.players = each<view::StripPlayer>(list(j, "players"), [&](const Json& p) {
      view::StripPlayer out;
      out.seat = whole(p, "seat", view::kNoSeat);
      const std::string name = text(p, "name");
      out.name = keep(name);
      out.figure = txt(p, "figure");
      const std::string state = text(p, "state");
      out.state = state == "alive" ? view::SeatState::Alive : state == "offline" ? view::SeatState::Dead : view::SeatState::Unknown;
      const bool counts = has(p, "seconds");
      const std::string left = counts ? digits(num(p, "seconds")) : std::string();
      out.seconds = keep(left);
      out.own = flag(p, "own");
      out.tip = keep(base::cat(name, " · ", counts ? base::cat("back online in ", left, "s") : state));
      return out;
    });
    s.lanes = each<view::StripLane>(list(j, "structures"), [&](const Json& lane) {
      view::StripLane out;
      out.structures = each<view::StripStructure>(items(lane), [&](const Json& st) {
        view::StripStructure cell;
        const std::string name = text(st, "name");
        const std::string state = text(st, "state");
        const bool counts = has(st, "seconds");
        const std::string left = counts ? digits(num(st, "seconds")) : std::string();
        cell.name = keep(name);
        cell.glyph = txt(st, "glyph");
        cell.tip = keep(base::cat(name, " · ", state, counts ? base::cat(" (", left, "s)") : std::string()));
        cell.state = named(state, {"shielded", "up", "open", "down", "destroyed"}, view::PipState::Up);
        cell.seconds = keep(left);
        cell.health = has(st, "health") ? real(st, "health") : -1.f;
        return cell;
      });
      return out;
    });
    return s;
  }

  void scoreRows(const Json& board, std::vector<view::ScoreRow>& out) {
    for (const Json& team : items(board)) {
      const view::Relation relation = side(text(team, "team"));
      for (const Json& r : list(team, "rows")) {
        view::ScoreRow row;
        row.name = txt(r, "name");
        row.figure = txt(r, "figure");
        row.relation = relation;
        row.own = flag(r, "own");
        const Items scores = list(r, "scores");
        const auto score = [&](std::size_t i) {
          if (i >= scores.size() || !scores[i].isString()) return -1;
          const std::string shown = scores[i].asString();
          if (shown.empty() || shown[0] < '0' || shown[0] > '9') return -1;
          return wholeOf(base::toNumber(shown), -1);
        };
        row.kills = score(0);
        row.deaths = score(1);
        row.assists = score(2);
        row.lastHits = score(3);
        const std::string credits = text(r, "credits");
        row.credits = keep(credits == "—" ? std::string() : credits);
        row.price = txt(r, "price");
        row.augments = txt(r, "augments");
        row.programs = each<view::ScoreProgram>(list(r, "programs"), [&](const Json& p) { return programChip(p, at(p, "icon")); });
        out.push_back(row);
      }
    }
  }

  view::FeedName feedName(const Json& j) {
    view::FeedName n;
    n.name = txt(j, "name");
    n.figure = txt(j, "figure");
    n.relation = side(text(j, "team"));
    return n;
  }

  view::Blip blip(view::BlipKind kind, const Json& j, view::Relation relation) {
    view::Blip b;
    b.kind = kind;
    b.relation = relation;
    b.pos = point(j);
    return b;
  }

  view::Minimap minimap(const Json& j) {
    view::Minimap m;
    std::vector<view::Blip> blips;
    for (const Json& s : list(j, "structures")) {
      view::Blip b = blip(view::BlipKind::Structure, s, side(text(s, "team")));
      b.down = text(s, "status") != "up";
      b.structure = txt(s, "kind");
      blips.push_back(b);
    }
    for (const Json& p : list(j, "places")) {
      const bool relay = text(p, "kind") == "relay";
      view::Blip b = blip(relay ? view::BlipKind::Relay : view::BlipKind::Wrecker, p, side(text(p, "owner")));
      b.timer = txt(p, "timer");
      b.fighting = flag(p, "fighting");
      b.locked = flag(p, "locked");
      b.capture = real(p, "progress");
      blips.push_back(b);
    }
    for (const Json& t : list(j, "things")) {
      const bool mech = text(t, "kind") == "mech";
      view::Blip b = blip(mech ? view::BlipKind::Mech : view::BlipKind::Pickup, t, side(text(t, "team")));
      b.dropped = flag(t, "dropped");
      blips.push_back(b);
    }
    for (const Json& d : list(j, "drones")) blips.push_back(blip(view::BlipKind::Drone, d, side(text(d, "team"))));
    for (const Json& o : list(j, "operatives")) blips.push_back(blip(view::BlipKind::Operative, o, side(text(o, "team"))));
    const Json own = at(j, "self");
    if (own.isObject()) {
      view::Blip b = blip(view::BlipKind::Self, own, view::Relation::Self);
      b.figure = keep(ownFigure);
      blips.push_back(b);
    }
    m.blips = keepList(std::move(blips));
    m.rings = each<view::MapRing>(list(j, "activePings"), [&](const Json& ping) {
      view::MapRing ring;
      ring.pos = point(ping);
      ring.relation = side(text(ping, "team"));
      ring.since = displayTime(ping, "at");
      return ring;
    });
    return m;
  }

  view::Recap recap(const Json& j) {
    view::Recap r;
    const Json model = at(j, "model");
    if (!model.isObject()) return r;
    r.shown = true;
    const std::string killer = text(j, "killer");
    r.title = keep(killer.empty() ? std::string("Taken offline") : base::cat("Taken offline by ", killer));
    r.total = txt(model, "total");
    r.groups = each<view::RecapGroup>(list(model, "groups"), [&](const Json& g) {
      view::RecapGroup out;
      out.relation = side(text(g, "team"));
      out.damage = txt(g, "type");
      out.who = txt(g, "who");
      out.with = txt(g, "with");
      out.type = keep(capitalised(text(g, "type")));
      out.value = txt(g, "value");
      out.share = real(g, "share");
      out.hits = whole(g, "hits");
      return out;
    });
    r.timeline = each<view::RecapMoment>(list(model, "timeline"), [&](const Json& t) {
      view::RecapMoment out;
      out.secondsBefore = txt(t, "time");
      out.who = txt(t, "who");
      out.with = txt(t, "with");
      out.amount = txt(t, "value");
      out.damage = txt(t, "type");
      return out;
    });
    return r;
  }

  view::Hud hud(const Json& j, const Json& sound) {
    view::Hud h;
    if (!j.isObject()) return h;
    h.clock = txt(j, "clock");

    const Json panel = at(j, "panel");
    h.panel.figure = keep(ownFigure);
    // The head line of the own panel: the figure's name as the game writes its figures, in capitals (ui/hud.md).
    h.panel.name = keep(ownFigure.empty() ? std::string() : figureLabel(ownFigure));
    h.panel.meters = each<view::PanelMeter>(list(panel, "meters"), [&](const Json& m) {
      view::PanelMeter out;
      out.label = txt(m, "label");
      out.value = txt(m, "value");
      out.fill = real(m, "fill");
      return out;
    });
    h.panel.credits = txt(panel, "credits");
    // operativeModel.ts STATS: the six cells in their order, with the tooltip each has in the browser.
    const std::string_view statLabels[] = {
        "Basic attack damage", "Basic attacks per second", "Attack range in metres", "Move speed in metres per second", "Plating", "Firewall"};
    std::vector<view::PanelStat> stats;
    for (const Json& value : list(panel, "stats")) {
      view::PanelStat stat;
      if (stats.size() < std::size(statLabels)) stat.label = statLabels[stats.size()];
      stat.value = keep(value.isString() ? value.asString() : std::string());
      stats.push_back(stat);
    }
    h.panel.stats = keepList(std::move(stats));
    h.panel.hidden = flag(panel, "hidden");
    const std::string status = text(panel, "status");
    h.panel.status = keep(status);
    h.panel.respawn = txt(panel, "respawn");
    // operativePanel.ts: the status chip's tooltip.
    if (h.panel.hidden) {
      h.panel.statusTip = "No enemy sees you. An attack or cast shows you for a moment.";
    } else if (h.panel.respawn.empty() && status == "Revealed") {
      h.panel.statusTip = "In cover, but an enemy can see you";
    }
    h.panel.buffs = each<view::BuffBadge>(list(j, "buffs"), [&](const Json& b) {
      view::BuffBadge out;
      out.id = txt(b, "name");
      out.name = out.id;
      out.time = txt(b, "time");
      out.fill = real(b, "fill");
      out.low = flag(b, "low");
      return out;
    });
    const Json relay = at(j, "relay");
    h.panel.relay = txt(relay, "text");
    h.panel.relayRelation = side(text(relay, "team"));
    h.relayChip = h.panel.relay;
    h.relayChipRelation = h.panel.relayRelation;

    for (const Json& team : list(j, "strip")) {
      const view::TeamStrip half = strip(team);
      if (half.relation == view::Relation::Enemy) {
        h.other = half;
      } else {
        h.own = half;
      }
    }

    const Json result = at(j, "result");
    const Json board = result.isObject() ? at(result, "board") : at(j, "scoreboard");
    std::vector<view::ScoreRow> rows;
    scoreRows(board, rows);
    h.scoreboard.shown = board.isArray();
    h.scoreboard.rows = keepList(std::move(rows));
    h.scoreboard.ended = result.isObject();
    h.scoreboard.resultTitle = txt(at(result, "model"), "title");
    h.scoreboard.winnerLabel = txt(at(result, "model"), "winnerLabel");

    h.killFeed = each<view::KillLine>(list(j, "killFeed"), [&](const Json& line) {
      view::KillLine out;
      out.attacker = feedName(at(line, "attacker"));
      out.victim = feedName(at(line, "victim"));
      // The model counts the assists and does not name them: as many unnamed entries.
      const Json assists = at(line, "assists");
      if (assists.isArray()) {
        out.assists = each<view::FeedName>(items(assists), [&](const Json& name) { return feedName(name); });
      } else {
        const int n = std::clamp(whole(line, "assists"), 0, 16);
        out.assists = keepList(std::vector<view::FeedName>(static_cast<std::size_t>(n)));
      }
      out.until = displayTime(line, "until");
      return out;
    });

    const Json banner = at(j, "banner");
    h.banner.shown = banner.isObject();
    h.banner.text = txt(banner, "text");
    h.banner.relation = side(text(banner, "team"));
    h.banner.since = displayTime(banner, "since");
    h.banner.until = displayTime(banner, "until");

    h.toast.text = txt(j, "toast");
    h.toast.shown = !h.toast.text.empty();
    h.toast.until = h.toast.shown ? displayTime(j, "toastUntil") : 0;
    h.toast.bad = h.toast.shown && flag(j, "toastBad");

    h.minimap = minimap(at(j, "minimap"));
    h.recap = recap(at(j, "recap"));

    h.numbers = each<view::CombatNumber>(list(j, "numbers"), [&](const Json& n) {
      view::CombatNumber out;
      out.serial = count(n, "id");
      out.target = whole(n, "target", view::kNoEntity);
      out.pos = point(n);
      out.height = real(n, "h");
      out.slot = whole(n, "slot");
      const std::string kind = text(n, "kind");
      out.kind = named(kind, {"basic", "program", "tick", "crit", "heal", "shield", "credits", "lastHit", "denied"}, view::NumberKind::Basic);
      out.taken =
          out.target == ownEntity && ownEntity != view::kNoEntity && (kind == "basic" || kind == "program" || kind == "tick" || kind == "crit");
      out.rank = named(text(n, "priority"), {"ambient", "observed", "personal", "danger"}, view::NumberRank::Ambient);
      out.text = txt(n, "text");
      out.heavy = flag(n, "heavy");
      out.since = displayTime(n, "born");
      out.until = displayTime(n, "end");
      return out;
    });

    // The first-match guides (port/client/headless/guides.ts): the lane's marks come in the route's order, the nearest first.
    h.guides = each<view::GuideMark>(list(j, "guides"), [&](const Json& g) {
      view::GuideMark out;
      out.id = txt(g, "id");
      out.text = txt(g, "text");
      out.slot = whole(g, "slot", -1);
      out.key = txt(g, "key");
      out.onGround = flag(g, "onGround");
      out.pos = vec(g, "pos");
      out.dir = vec(g, "dir");
      return out;
    });

    // The banner of an own ultimate: null while none plays.
    const Json cutIn = at(j, "cutIn");
    h.cutIn.shown = cutIn.isObject() && flag(cutIn, "shown", true);
    h.cutIn.full = flag(cutIn, "full", true);
    h.cutIn.figure = txt(cutIn, "figure");
    h.cutIn.tag = txt(cutIn, "tag");
    h.cutIn.title = txt(cutIn, "title");
    h.cutIn.relation = named(text(cutIn, "relation"), {"Self", "Ally", "Enemy", "Neutral"}, view::Relation::Self);
    h.cutIn.since = displayTime(cutIn, "since");

    // What the sound says for eyes comes with the sound's part (port/client/headless/audio.ts); its times are seconds of
    // the client's clock.
    h.threats = each<view::ThreatBadge>(list(sound, "threats"), [&](const Json& t) {
      view::ThreatBadge out;
      out.kind = named(text(t, "kind"), {"structure_lock", "core_under_fire", "core_exposed", "hard_control"}, view::ThreatKind::StructureLock);
      out.text = txt(t, "text");
      out.from = vec(t, "from");
      return out;
    });
    h.edgeCues = each<view::EdgeCue>(list(sound, "edgeCues"), [&](const Json& c) {
      view::EdgeCue out;
      out.label = txt(c, "label");
      out.severity = named(text(c, "severity"), {"danger", "warn", "objective"}, view::EdgeCue::Severity::Warn);
      out.side = named(text(c, "side"), {"upper", "lower", "left", "right"}, view::EdgeCue::Side::Upper);
      out.until = displaySeconds(c, "until");
      return out;
    });
    h.subtitles = each<view::Subtitle>(list(sound, "subtitles"), [&](const Json& s) {
      view::Subtitle out;
      out.announcer = flag(s, "announcer");
      out.speaker = txt(s, "speaker");
      out.text = txt(s, "text");
      out.until = displaySeconds(s, "until");
      return out;
    });
    h.subtitleScale = real(sound, "subtitleScale", 1.f);

    const Json bar = at(j, "bar");
    h.passives = each<view::ScoreProgram>(list(bar, "passives"), [&](const Json& p) { return programChip(p, p); });
    h.layerHint = txt(bar, "layer");
    h.shifted = flag(bar, "shifted");

    h.controls = each<view::ControlHint>(list(j, "controls"), [&](const Json& line) {
      view::ControlHint out;
      const Items parts = items(line);
      if (!parts.empty() && parts[0].isString()) out.keys = keep(parts[0].asString());
      if (parts.size() > 1 && parts[1].isString()) out.text = keep(parts[1].asString());
      return out;
    });
    h.overclock = txt(j, "overclock");
    h.cursor = named(text(j, "cursor"), {"None", "Attack", "AttackMove", "Aim"}, view::Hud::Cursor::None);
    return h;
  }

  view::Result result(const Json& hudPart) {
    view::Result r;
    const Json model = at(at(hudPart, "result"), "model");
    if (!model.isObject()) return r;
    r.shown = true;
    r.title = txt(model, "title");
    const std::string winner = text(model, "winner");
    r.winnerTeam = teamOf(winner);
    r.winner = side(winner);
    r.winnerLine = txt(model, "winnerLabel");
    r.takedowns = txt(model, "score");
    r.matchTime = txt(model, "time");
    r.figure = keep(ownFigure);
    return r;
  }

  // ---- The shop: the sheet's model (shop/sheetModel.ts) as three flat panels of rows, worded as shop/sheetRows.ts,
  // sheetDrawers.ts, sheetEffectRows.ts and sheetControls.ts word them (docs/unreal/modules/ui/shop.md).

  using Rows = std::vector<view::ShopRow>;

  view::ShopRow row(const std::string& key, view::RowKind kind, int depth, const std::string& inList = std::string()) {
    view::ShopRow r;
    r.key = keep(key);
    r.kind = kind;
    r.depth = depth;
    r.list = keep(inList);
    r.navigable = navRows.count(key) > 0;
    return r;
  }

  // ---- Icons (shop/sheetControls.ts, sheetIcons.ts, sheetIconUrls.ts; the ids are view/shop.h ShopRow::icon's).

  /** sheetIconUrls.ts sheetTileUrl: a tile code ("shop/<name>" or "<set>/<nn>") as the view's icon id. */
  view::Text tileIcon(const std::string& code) {
    if (code.empty()) return {};
    return keep(base::startsWith(code, "shop/") ? base::cat("shop:", code.substr(5)) : base::cat("tile:", code));
  }

  view::Text blockIcon(const std::string& block) { return tileIcon(blockIconTile(block)); }

  /** sheetControls.ts statIcon: a stat's own tile, else its cell of the two stat atlases. */
  view::Text statIcon(const std::string& statId) {
    const auto tile = statIconTile(statId);
    if (tile.has()) return tileIcon(*tile);
    const auto spec = statIconSpec(statId);
    return keep(base::cat("atlas:", spec->atlas == StatIconSpecAtlas::base_ ? "base" : "extra", ":", digits(spec->col), "-", digits(spec->row)));
  }

  /** sheetDrawers.ts drawFamilyGroups: a family heading's tile. */
  view::Text familyIcon(const std::string& family) {
    const auto known = base::enumFrom<ShopFamily>(family);
    return tileIcon(familyIconTile(known.has() ? *known : ShopFamily::other));
  }

  /** sheetEffectRows.ts drawStepPairRow: a parameter's or scaling's tile by its block, field and kind. */
  view::Text stepIcon(const Json& pair) {
    const auto kind = base::enumFrom<sim::StepKind>(text(pair, "kind"));
    return tileIcon(stepIconTile(text(pair, "block"), text(pair, "field"), kind.has() ? *kind : sim::StepKind::param));
  }

  /**
   * sheetControls.ts programArt: a passive's or a main block's dedicated tile, untinted; else the Program's own tile
   * in its damage type's tint, from the visual the interface laid under the row's key.
   */
  void programArt(view::ShopRow& r, const std::string& rowKey, const std::string& programId, const Json& mainBlock, bool passive) {
    const auto dedicated = programShopTile(
        programId, mainBlock.isString() ? base::Null<std::string>(mainBlock.asString()) : base::Null<std::string>(base::none), passive);
    if (dedicated.has()) {
      r.icon = tileIcon(*dedicated);
      return;
    }
    const Json visual = at(shopArt, rowKey.c_str());
    const std::string tile = tileCode(visual);
    if (tile.empty()) return;
    r.icon = keep(base::cat("tile:", tile));
    r.iconTint = txt(visual, "tint");
  }

  void coin(view::ShopRow& r, double credits, bool dimmed) {
    r.price = keep(grouped(credits));
    r.priceLook = view::ShopRow::PriceLook::Coin;
    r.priceDimmed = dimmed;
  }

  /** The price column of a row with a step up: its price, or "Max" without one. */
  void priceOf(view::ShopRow& r, const Json& up) {
    if (up.isObject()) {
      coin(r, num(up, "price"), locked(up));
      return;
    }
    r.price = "Max";
    r.priceLook = view::ShopRow::PriceLook::Plain;
    r.priceDimmed = true;
  }

  view::Step offerStep(const Json& offer) {
    view::Step s;
    s.exists = true;
    s.price = real(offer, "price");
    s.missing = real(offer, "missing");
    s.lock = txt(offer, "lock");
    s.lockedSeconds = real(offer, "lockedSeconds");
    return s;
  }

  /** The + of a pair (sheetControls.ts drawStepButtons). */
  view::Step stepUp(const Json& offer, const std::string& title) {
    if (!offer.isObject()) return view::Step{};
    view::Step s = offerStep(offer);
    s.tip = keep(dotted({base::cat(title, " · ", digits(num(offer, "price")), " CR"), text(offer, "lock")}));
    return s;
  }

  /** The − of a pair: its price is what it pays back. */
  view::Step stepDown(const Json& offer, const std::string& title, bool sells = false) {
    if (!offer.isObject()) return view::Step{};
    view::Step s = offerStep(offer);
    const double refund = num(offer, "refund");
    const double price = num(offer, "price");
    s.price = static_cast<float>(refund);
    const std::string amount = refund > 0 ? base::cat("+", digits(refund), " CR") : price != 0 ? base::cat(digits(price), " CR") : std::string();
    s.tip = keep(dotted({title, amount, text(offer, "lock")}));
    s.sells = sells;
    if (!locked(offer) && refund > 0) s.pop = keep(base::cat("Refund ", digits(refund)));
    return s;
  }

  /** The single button of a row on offer (sheetControls.ts drawSingleBuyButton). */
  view::Step stepBuy(const Json& offer, const std::string& title) {
    if (!offer.isObject()) return view::Step{};
    view::Step s = offerStep(offer);
    s.tip = keep(title);
    return s;
  }

  /** A row's notice; its time is the shop's one purchase or sale, or its one row error (`shopFeedback`, `shopErrorAt`). */
  void notice(view::ShopRow& r, const Json& j) {
    const Json feedback = at(j, "feedback");
    const std::string error = text(j, "error");
    if (!error.empty()) {
      r.notice.kind = view::RowNotice::Kind::Error;
      r.notice.text = keep(error);
      r.notice.at = clock.place(shopErrorAt.isNumber() ? shopErrorAt.asNumber() : 0);
    } else if (feedback.isObject()) {
      r.notice.kind = text(feedback, "kind") == "sell" ? view::RowNotice::Kind::Sell : view::RowNotice::Kind::Buy;
      r.notice.text = txt(feedback, "text");
      r.notice.at = displayTime(shopFeedback, "at");
    }
  }

  void inspect(view::ShopRow& r, const std::string& title, const std::string& badge, const Json& copy) {
    r.inspector.title = keep(title);
    r.inspector.badge = keep(badge);
    r.inspector.summary = txt(copy, "summary");
    r.inspector.counterplay = txt(copy, "counterplay");
  }

  view::RowChoice choice(const std::string& id, const std::string& label, view::RowChoice::Look look) {
    view::RowChoice c;
    c.id = keep(id);
    c.label = keep(label);
    c.look = look;
    return c;
  }

  /** A button that sells or removes; under a sell lock it reads the seconds left and explains the lock. */
  view::RowChoice sellChoice(const Json& offer, const std::string& label, const std::string& tip) {
    const double left = num(offer, "lockedSeconds");
    view::RowChoice c = choice(text(offer, "id"), left > 0 ? base::cat(digits(left), "s") : label, view::RowChoice::Look::Button);
    c.tip = keep(left > 0 ? text(offer, "lock") : tip);
    c.enabled = !locked(offer);
    return c;
  }

  /** A text link that opens and closes a list; the row and its one choice carry the model's key of the toggle. */
  view::ShopRow toggleLine(const std::string& key, int depth, bool open, const std::string& what, std::size_t n, view::RowChoice::Look look) {
    view::ShopRow r = row(key, view::RowKind::Actions, depth);
    r.expandable = true;
    r.expanded = open;
    view::RowChoice c = choice(key, base::cat(toggleMark(open), " ", what, " (", digits(static_cast<double>(n)), ")"), look);
    c.selected = open;
    r.choices = keepList(std::vector<view::RowChoice>{c});
    return r;
  }

  void note(Rows& out, const std::string& key, int depth, const std::string& words, const std::string& inList = std::string()) {
    view::ShopRow r = row(key, view::RowKind::Note, depth, inList);
    r.name = keep(words);
    out.push_back(r);
  }

  /** The family chips over a drawer (sheetDrawers.ts drawFamilyBar): absent with fewer than two families. */
  void familyBar(Rows& out, const Items& families, const std::string& active, const std::string& filterKey, int depth) {
    if (families.size() < 2) return;
    view::ShopRow r = row(base::cat("family:", filterKey), view::RowKind::FamilyBar, depth);
    std::vector<view::RowChoice> chips;
    view::RowChoice all = choice("all", "All", view::RowChoice::Look::Chip);
    all.selected = active == "all" || active.empty();
    chips.push_back(all);
    for (const Json& family : families) {
      view::RowChoice chip = choice(text(family, "id"), text(family, "shortLabel"), view::RowChoice::Look::Chip);
      chip.selected = active == text(family, "id");
      chips.push_back(chip);
    }
    r.choices = keepList(std::move(chips));
    out.push_back(r);
  }

  /** The groups of a drawer's list (drawFamilyGroups): a heading per family unless there is only one. */
  template <class F>
  void familyGroups(Rows& out, const Items& groups, const std::string& inList, int depth, const std::string& emptyText, F drawItem) {
    if (groups.empty()) {
      note(out, base::cat("note:", inList), depth, emptyText, inList);
      return;
    }
    for (const Json& group : groups) {
      const Items members = list(group, "items");
      if (groups.size() > 1) {
        view::ShopRow head = row(base::cat("famhead:", inList, ":", text(group, "id")), view::RowKind::FamilyHeading, depth, inList);
        head.icon = familyIcon(text(group, "id"));
        head.name = txt(group, "label");
        head.tag = keep(digits(static_cast<double>(members.size())));
        out.push_back(head);
      }
      for (const Json& member : members) drawItem(member, text(group, "label"));
    }
  }

  /** A Program or passive on offer (drawStarterChoiceRow). */
  void starterRow(Rows& out, const Json& c, const std::string& familyLabel, const std::string& inList, int depth, bool passive) {
    const Json o = at(c, "offer");
    const std::string name = text(o, "name");
    const std::string price = base::cat(digits(num(o, "price")), " CR");
    view::ShopRow r = row(text(c, "rowKey"), view::RowKind::Starter, depth, inList);
    programArt(r, text(c, "rowKey"), text(o, "spell"), at(c, "mainBlock"), passive);
    r.name = keep(name);
    std::string facts;
    for (const Json& fact : list(o, "facts")) {
      if (!facts.empty()) facts.append(" · ");
      facts.append(base::cat(text(fact, "label"), " ", text(fact, "value")));
    }
    r.sub = keep(facts.empty() ? text(o, "after") : facts);
    coin(r, num(o, "price"), locked(o));
    r.up = stepBuy(o, dotted({base::cat("Buy ", name), price, text(o, "lock")}));
    inspect(r, name, base::cat(familyLabel.empty() ? text(c, "family") : familyLabel, " · ", price), c);
    notice(r, at(c, "notice"));
    out.push_back(r);
  }

  /** A parameter or scaling row with what hangs under it (sheetEffectRows.ts drawStepPairRow). */
  void stepRow(Rows& out, const Json& j, int depth, const std::string& inList = std::string()) {
    const Json p = at(j, "pair");
    const Json up = at(p, "up");
    const Json down = at(p, "down");
    const std::string label = text(p, "label");
    const bool scaling = text(p, "kind") == "scaling";
    const std::string current = text(p, "current");
    const std::string next = text(p, "next");
    const std::string resolved = text(p, "resolved");
    const std::string resolvedNext = text(p, "resolvedNext");
    const std::string readout = !scaling && !resolved.empty() ? resolved : next.empty() ? current : base::cat(current, " → ", next);
    view::ShopRow r = row(text(j, "rowKey"), view::RowKind::StepRow, depth, inList);
    r.icon = stepIcon(p);
    r.name = keep(label);
    r.scaling = scaling;
    r.sub = keep(readout);
    r.tip = keep(scaling && !resolvedNext.empty() ? base::cat("Next: ", resolvedNext) : readout);
    priceOf(r, up);
    r.up = stepUp(up, up.isObject() ? base::cat(label, " · ", text(up, "before"), " → ", text(up, "after")) : label);
    r.down = stepDown(
        down, down.isObject() ? base::cat("Lower ", label, " · ", text(down, "before"), " → ", text(down, "after")) : base::cat("Lower ", label));
    inspect(r, label, scaling ? "Scaling" : "Step", at(j, "copy"));
    notice(r, at(j, "notice"));
    out.push_back(r);

    const Items active = list(j, "activeScaling");
    const Items available = list(j, "availableScaling");
    for (const Json& s : active) stepRow(out, s, depth + 1);
    if (available.empty()) return;
    const std::string toggle = text(j, "scalingRowKey");
    const bool open = flag(j, "scalingOpen");
    out.push_back(toggleLine(toggle, depth + 1, open, "scaling", available.size(), view::RowChoice::Look::SubtleLink));
    if (!open) return;
    view::ShopRow search = row(base::cat("search:", toggle), view::RowKind::Search, depth + 1);
    search.name = "Find a scaling stat…";
    search.query = txt(j, "scalingQuery");
    out.push_back(search);
    const Items groups = list(j, "scalingGroups");
    if (groups.empty()) note(out, base::cat("note:", toggle), depth + 1, "No matching stats.", toggle);
    for (const Json& group : groups) {
      view::ShopRow head = row(base::cat("famhead:", toggle, ":", text(group, "label")), view::RowKind::FamilyHeading, depth + 1, toggle);
      head.name = txt(group, "label");
      out.push_back(head);
      for (const Json& item : list(group, "items")) stepRow(out, item, depth + 1, toggle);
    }
  }

  /** The selector pills of a Program or an effect and the open trays under them (sheetDrawers.ts drawSelectors). */
  void selectors(Rows& out, const Items& all, const std::string& owner, int depth) {
    if (all.empty()) return;
    for (const bool compact : {false, true}) {
      bool headed = false;
      for (const Json& sel : all) {
        if ((text(sel, "kind") == "mode") != compact) continue;
        if (!headed) {
          view::ShopRow strip = row(base::cat("strip:", owner, compact ? ":secondary" : ":primary"), view::RowKind::SelectorStrip, depth);
          strip.compact = compact;
          out.push_back(strip);
          headed = true;
        }
        const std::string label = text(sel, "label");
        const std::string current = text(sel, "current");
        view::ShopRow pill = row(text(sel, "rowKey"), view::RowKind::Selector, depth);
        if (!compact) pill.icon = blockIcon(text(sel, "currentBlock"));
        pill.name = keep(label);
        pill.now = keep(current);
        pill.compact = compact;
        pill.expandable = true;
        pill.expanded = flag(sel, "open");
        inspect(pill, base::cat(label, ": ", current), base::cat(digits(static_cast<double>(list(sel, "options").size())), " choices"),
                at(sel, "copy"));
        out.push_back(pill);
      }
    }
    for (const Json& sel : all) {
      if (!flag(sel, "open")) continue;
      const std::string label = text(sel, "label");
      const std::string tray = base::cat("tray:", text(sel, "rowKey"));
      view::ShopRow head = row(tray, view::RowKind::SectionTitle, depth, tray);
      head.name = keep(base::cat("Switch ", lowered(label), " (current: ", text(sel, "current"), ")"));
      head.expandable = true;
      head.expanded = true;
      out.push_back(head);
      for (const Json& opt : list(sel, "options")) {
        const Json o = at(opt, "offer");
        const std::string name = text(opt, "label");
        const bool back = paysBack(o);
        const std::string delta = back ? base::cat("Refund +", digits(num(o, "refund")), " CR") : base::cat(digits(num(o, "price")), " CR");
        view::ShopRow r = row(text(opt, "rowKey"), view::RowKind::SelectorOption, depth + 1, tray);
        r.icon = blockIcon(text(opt, "block"));
        r.name = keep(name);
        r.sub = txt(at(opt, "copy"), "summary");
        if (back) {
          r.price = keep(base::cat("+", grouped(num(o, "refund")), " CR"));
          r.priceLook = view::ShopRow::PriceLook::Refund;
        } else {
          r.price = keep(num(o, "price") > 0 ? base::cat("+", grouped(num(o, "price"))) : std::string("0"));
          r.priceDimmed = locked(o);
        }
        r.up = stepBuy(o, dotted({base::cat("Switch ", label, " to ", name), delta, text(o, "lock")}));
        inspect(r, base::cat(label, ": ", name), delta, at(opt, "copy"));
        notice(r, at(opt, "notice"));
        out.push_back(r);
      }
    }
  }

  /** The recharge sources of a Program and the list of those that can be added (drawRechargeSection). */
  void recharge(Rows& out, const Json& eq, int depth) {
    const Items sources = list(eq, "rechargeSources");
    const Items choices = list(eq, "rechargeChoices");
    if (sources.empty() && choices.empty()) return;
    const bool open = flag(eq, "rechargeAddOpen");
    view::ShopRow head = row(text(eq, "rechargeAddRowKey"), view::RowKind::SectionTitle, depth);
    head.name = keep(base::cat("Recharge (", digits(static_cast<double>(sources.size())), ")"));
    if (!choices.empty()) {
      head.tag = keep(base::cat(toggleMark(open), " add source (", digits(static_cast<double>(choices.size())), ")"));
      head.expandable = true;
      head.expanded = open;
    }
    out.push_back(head);

    for (const Json& source : sources) {
      const std::string label = text(source, "label");
      const Json step = at(source, "step");
      view::ShopRow r = row(text(source, "rowKey"), view::RowKind::RechargeSource, depth);
      r.icon = blockIcon(text(source, "block"));
      const std::string shorter = startsWithNoCase(label, "recharge ") ? label.substr(9) : label;
      r.name = keep(shorter.empty() ? label : capitalised(shorter));
      if (step.isObject()) {
        const Json up = at(step, "up");
        const Json down = at(step, "down");
        const std::string next = text(step, "next");
        r.sub = keep(next.empty() ? text(step, "current") : base::cat(text(step, "current"), " → ", next));
        priceOf(r, up);
        r.up = stepUp(up, up.isObject() ? base::cat(label, " · ", text(up, "before"), " → ", text(up, "after")) : label);
        r.down = stepDown(down, down.isObject() ? base::cat("Lower ", label, " · ", text(down, "before"), " → ", text(down, "after")) : label);
      } else {
        r.sub = "Active";
      }
      const Json remove = at(source, "remove");
      if (remove.isObject()) {
        const double refund = num(remove, "refund");
        view::RowChoice c =
            sellChoice(remove, "×", base::cat("Remove ", label, refund > 0 ? base::cat(" · +", digits(refund), " CR") : std::string()));
        if (c.enabled && refund > 0) c.pop = keep(base::cat("Refund ", digits(refund)));
        r.choices = keepList(std::vector<view::RowChoice>{c});
      }
      inspect(r, label, "Recharge source", at(source, "copy"));
      notice(r, at(source, "notice"));
      out.push_back(r);
    }

    if (!open) return;
    const std::string inList = base::cat("rch:", text(eq, "programId"));
    for (const Json& c : choices) {
      const Json o = at(c, "offer");
      const std::string label = text(c, "label");
      const std::string value = text(c, "value");
      const std::string price = base::cat(digits(num(o, "price")), " CR");
      view::ShopRow r = row(text(c, "rowKey"), view::RowKind::Choice, depth + 1, inList);
      r.icon = blockIcon(text(c, "block"));
      r.name = keep(label);
      r.sub = keep(value);
      coin(r, num(o, "price"), locked(o));
      r.up = stepBuy(o, dotted({base::cat("Add ", label, " (", value, ")"), price, text(o, "lock")}));
      inspect(r, label, price, at(c, "copy"));
      notice(r, at(c, "notice"));
      out.push_back(r);
    }
  }

  /** An effect block: its header and, while it is open, what it holds (sheetEffectRows.ts drawEffectBlock). */
  void effect(Rows& out, const Json& eff, int depth) {
    const std::string key = text(eff, "rowKey");
    const std::string label = text(eff, "label");
    const Json up = at(eff, "headerUp");
    const Json down = at(eff, "headerDown");
    const Json remove = at(eff, "remove");
    const bool removes = flag(eff, "headerDownRemoves");
    view::ShopRow r = row(key, view::RowKind::Effect, depth);
    r.icon = blockIcon(text(eff, "block"));
    r.name = keep(label);
    r.sub = txt(eff, "summaryText");
    if (up.isObject()) coin(r, num(up, "price"), locked(up));
    r.up = stepUp(up, up.isObject() ? base::cat(label, " · ", text(up, "before"), " → ", text(up, "after")) : label);
    const std::string lower = removes           ? base::cat("Remove ", label)
                              : down.isObject() ? base::cat("Lower ", label, " · ", text(down, "before"), " → ", text(down, "after"))
                                                : base::cat("Lower ", label);
    r.down = stepDown(down, lower, removes);
    r.expandable = true;
    r.expanded = flag(eff, "expanded");
    inspect(r, label, remove.isObject() ? base::cat("Effect · Refund +", digits(num(remove, "refund")), " CR") : std::string("Effect"),
            at(eff, "copy"));
    notice(r, at(eff, "notice"));
    out.push_back(r);
    if (!r.expanded) return;

    selectors(out, list(eff, "selectors"), key, depth + 1);
    for (const Json& param : list(eff, "params")) stepRow(out, param, depth + 1);
    const Items orphans = list(eff, "orphanScaling");
    if (!orphans.empty()) {
      const std::string toggle = text(eff, "orphanRowKey");
      const bool open = flag(eff, "orphanOpen");
      out.push_back(toggleLine(toggle, depth + 1, open, "scaling", orphans.size(), view::RowChoice::Look::SubtleLink));
      if (open) {
        for (const Json& orphan : orphans) stepRow(out, orphan, depth + 2, toggle);
      }
    }
    if (remove.isObject()) {
      const double refund = num(remove, "refund");
      view::ShopRow foot = row(base::cat("foot:", key), view::RowKind::Actions, depth + 1);
      view::RowChoice c = sellChoice(remove, refund > 0 ? base::cat("Remove +", digits(refund)) : std::string("Remove"),
                                     base::cat("Remove ", label, refund > 0 ? base::cat(" · +", digits(refund), " CR") : std::string()));
      c.positive = true;
      foot.choices = keepList(std::vector<view::RowChoice>{c});
      out.push_back(foot);
    }
  }

  /** An equipped Program or passive and, while it is open, its drawer (sheetRows.ts drawEquippedRow). */
  void equipped(Rows& out, const Json& eq, bool passive) {
    const std::string key = text(eq, "rowKey");
    const std::string name = text(eq, "name");
    const std::string hotkey = text(eq, "keyLabel");
    const std::string program = text(eq, "programId");
    const Json up = at(eq, "headerUp");
    const Json down = at(eq, "headerDown");
    const bool sells = flag(eq, "headerDownSells");
    view::ShopRow r = row(key, view::RowKind::Equipped, 0);
    programArt(r, key, text(eq, "spell"), at(eq, "mainBlock"), passive);
    r.hotkey = keep(hotkey);
    r.name = keep(name);
    r.level = keep(base::cat("Lv ", digits(num(eq, "investedLevel"))));
    r.pips = pips(at(eq, "pips"));
    r.sub = txt(eq, "summaryText");
    coin(r, up.isObject() ? num(up, "price") : num(eq, "programPrice"), !up.isObject() || locked(up));
    r.up = stepUp(up, up.isObject() ? base::cat(name, " · ", text(up, "name"), " (", text(up, "before"), " → ", text(up, "after"), ")") : name);
    r.down = stepDown(down, sells || !down.isObject() ? base::cat("Sell ", name) : base::cat(name, " · lower ", text(down, "name")), sells);
    r.expandable = true;
    r.expanded = flag(eq, "expanded");
    inspect(r, name, passive ? std::string("Passive Daemon") : base::cat("Slot ", hotkey), eq);
    notice(r, at(eq, "notice"));
    out.push_back(r);
    if (!r.expanded) return;

    selectors(out, list(eq, "selectors"), key, 1);
    recharge(out, eq, 1);
    for (const Json& eff : list(eq, "effects")) effect(out, eff, 1);
    for (const Json& active : list(eq, "activeRows")) stepRow(out, active, 1);
    for (const Json& removal : list(eq, "removalRows")) {
      const Json o = at(removal, "offer");
      const double refund = num(o, "refund");
      const std::string back = refund > 0 ? base::cat("Refund +", digits(refund), " CR") : std::string();
      view::ShopRow line = row(text(removal, "rowKey"), view::RowKind::Removal, 1);
      line.icon = blockIcon(text(o, "block"));
      line.name = txt(o, "name");
      line.sub = keep(back.empty() ? std::string("Remove block") : back);
      if (num(o, "price") > 0) coin(line, num(o, "price"), locked(o));
      line.down = stepDown(o, text(o, "name"), true);
      inspect(line, text(o, "name"), back.empty() ? std::string("Remove") : back, at(removal, "copy"));
      notice(line, at(removal, "notice"));
      out.push_back(line);
    }

    // The action line: the two toggles as links, the editor, and the sale unless the row's minus already sells.
    const Items additions = list(eq, "additionRows");
    const Items tuning = list(eq, "uninvestedScalingRows");
    const bool addOpen = flag(eq, "addEffectsOpen");
    const bool tuneOpen = flag(eq, "scalingOpen");
    const std::string addKey = text(eq, "addEffectsRowKey");
    const std::string tuneKey = text(eq, "scalingRowKey");
    std::vector<view::RowChoice> actions;
    if (!additions.empty()) {
      view::RowChoice c = choice(addKey, base::cat(toggleMark(addOpen), " add effect (", digits(static_cast<double>(additions.size())), ")"),
                                 view::RowChoice::Look::Link);
      c.selected = addOpen;
      actions.push_back(c);
    }
    if (!tuning.empty()) {
      view::RowChoice c = choice(tuneKey, base::cat(toggleMark(tuneOpen), " tuning (", digits(static_cast<double>(tuning.size())), ")"),
                                 view::RowChoice::Look::SubtleLink);
      c.selected = tuneOpen;
      actions.push_back(c);
    }
    actions.push_back(choice("editor", "Editor ›", view::RowChoice::Look::Button));
    const Json sale = at(eq, "removeOffer");
    if (sale.isObject() && !sells) {
      const std::string refund = digits(num(sale, "refund"));
      view::RowChoice c = sellChoice(sale, base::cat("Sell +", refund), base::cat("Sell ", name, " · +", refund, " CR"));
      c.positive = true;
      actions.push_back(c);
    }
    view::ShopRow line = row(base::cat("actions:", key), view::RowKind::Actions, 1);
    line.choices = keepList(std::move(actions));
    out.push_back(line);

    if (addOpen && !additions.empty()) {
      const std::string inList = base::cat("drawer:add:", program);
      familyBar(out, list(eq, "additionFamilies"), text(eq, "activeAdditionFamily"), base::cat("add:", program), 1);
      familyGroups(out, list(eq, "additionGroups"), inList, 2, "No matching effects.", [&](const Json& add, const std::string& family) {
        const Json o = at(add, "offer");
        const std::string offered = text(o, "name");
        const std::string label = startsWithNoCase(offered, "add ") ? offered.substr(4) : offered;
        const std::string price = base::cat(digits(num(o, "price")), " CR");
        view::ShopRow pick = row(text(add, "rowKey"), view::RowKind::Choice, 2, inList);
        pick.icon = blockIcon(text(o, "block"));
        pick.name = keep(label);
        pick.sub = txt(o, "after");
        coin(pick, num(o, "price"), locked(o));
        pick.up = stepBuy(o, dotted({base::cat(offered, " (", text(o, "after"), ")"), price, text(o, "lock")}));
        inspect(pick, label, base::cat(family, " · ", price), at(add, "copy"));
        notice(pick, at(add, "notice"));
        out.push_back(pick);
      });
    }
    if (tuneOpen) {
      for (const Json& tune : tuning) stepRow(out, tune, 2, tuneKey);
    }
  }

  view::Pips pips(const Json& j) {
    view::Pips p;
    p.total = whole(j, "total");
    p.filled = whole(j, "filled");
    p.tier = whole(j, "tier");
    return p;
  }

  void bodyRows(Rows& out, const Json& sheet) {
    const Items groups = list(sheet, "bodyGroups");
    if (groups.empty()) note(out, "note:body", 0, "No matching Body stats.");
    for (const Json& group : groups) {
      const Items stats = list(group, "rows");
      const bool collapsed = flag(group, "collapsed");
      view::ShopRow head = row(text(group, "rowKey"), view::RowKind::GroupHeader, 0);
      head.name = txt(group, "label");
      head.tag = keep(digits(static_cast<double>(stats.size())));
      head.expandable = true;
      head.expanded = !collapsed;
      out.push_back(head);
      if (collapsed) continue;
      for (const Json& stat : stats) {
        const std::string label = text(stat, "label");
        const std::string level = base::cat("Lv ", digits(num(stat, "level")));
        const Json up = at(stat, "up");
        const Json down = at(stat, "down");
        const std::string next = text(stat, "nextText");
        view::ShopRow r = row(text(stat, "rowKey"), view::RowKind::Stat, 0);
        r.icon = statIcon(text(stat, "id"));
        r.name = keep(label);
        r.sub = txt(stat, "rowHint");
        r.level = keep(level);
        r.pips = pips(at(stat, "pips"));
        r.now = txt(stat, "currentText");
        r.next = keep(next.empty() ? std::string("Max") : next);
        priceOf(r, up);
        r.tip = txt(stat, "detail");
        r.up = stepUp(up, up.isObject() ? base::cat(label, " · ", text(up, "before"), " → ", text(up, "after")) : label);
        r.down = stepDown(
            down, down.isObject() ? base::cat("Sell ", label, " · ", text(down, "before"), " → ", text(down, "after")) : base::cat("Sell ", label));
        inspect(r, label, level, stat);
        notice(r, at(stat, "notice"));
        out.push_back(r);
      }
    }
  }

  void programRows(Rows& out, const Json& sheet) {
    const Items slots = list(sheet, "programSlots");
    const Json innate = at(sheet, "innate");
    for (const Json& slot : slots) {
      if (text(slot, "kind") == "equipped") {
        equipped(out, slot, false);
        continue;
      }
      // An empty slot (sheetRows.ts drawEmptySlotRow): its + opens the starter drawer.
      const std::string hotkey = text(slot, "keyLabel");
      const bool canOpen = flag(slot, "canOpen");
      const bool open = flag(slot, "open");
      const Items starters = list(slot, "choices");
      view::ShopRow r = row(text(slot, "rowKey"), view::RowKind::EmptySlot, 0);
      r.hotkey = keep(hotkey);
      r.name = canOpen ? "Empty slot" : "Build full";
      if (canOpen)
        r.sub = keep(open ? base::cat("Choose from ", digits(static_cast<double>(starters.size())), " starters") : std::string("Click + to install"));
      const bool priced = has(slot, "minPrice");
      if (priced) coin(r, num(slot, "minPrice"), !text(slot, "lock").empty());
      r.up.exists = canOpen;
      r.up.price = real(slot, "minPrice");
      r.up.missing = real(slot, "minMissing");
      r.up.lock = txt(slot, "lock");
      r.up.tip = keep(dotted({base::cat("Choose starter for ", hotkey), text(slot, "lock")}));
      r.expandable = canOpen;
      r.expanded = open;
      out.push_back(r);
      if (!open) continue;
      familyBar(out, list(slot, "choiceFamilies"), text(slot, "activeFamily"), "starters", 1);
      familyGroups(out, list(slot, "choiceGroups"), "drawer:starters", 1, "No matching starters.",
                   [&](const Json& starter, const std::string& family) { starterRow(out, starter, family, "drawer:starters", 1, false); });
    }
    if (innate.isObject()) {
      view::ShopRow r = row("innate", view::RowKind::Innate, 0);
      const Json visual = at(shopArt, "innate");
      const std::string tile = tileCode(visual);
      if (!tile.empty()) {
        r.icon = keep(base::cat("tile:", tile));
        r.iconTint = txt(visual, "tint");
      }
      r.hotkey = txt(innate, "key");
      r.name = txt(innate, "name");
      r.sub = "Innate · Return to base";
      r.tag = "Innate";
      out.push_back(r);
    } else if (slots.empty()) {
      note(out, "note:programs", 0, "No matching Programs.");
    }
  }

  void passiveRows(Rows& out, const Json& sheet) {
    const Items passives = list(sheet, "passives");
    for (const Json& passive : passives) equipped(out, passive, true);
    const int offers = whole(sheet, "totalPassiveOffers");
    if (offers > 0) {
      const bool open = flag(sheet, "addPassiveOpen");
      out.push_back(
          toggleLine(text(sheet, "addPassiveRowKey"), 0, open, "add passive", static_cast<std::size_t>(offers), view::RowChoice::Look::Link));
      if (!open) return;
      familyBar(out, list(sheet, "passiveFamilies"), text(sheet, "activePassiveFamily"), "passives", 1);
      familyGroups(out, list(sheet, "passiveGroups"), "drawer:passives", 1, "No matching passives.",
                   [&](const Json& starter, const std::string& family) { starterRow(out, starter, family, "drawer:passives", 1, true); });
    } else if (passives.empty()) {
      note(out, "note:passives", 0, "Program limit reached.");
    }
  }

  view::Shop shop(const Json& j, const Json& hudPart, const Json& editorPart) {
    view::Shop s;
    if (!j.isObject()) {
      s.affordable = flag(hudPart, "affordable");
      return s;
    }
    s.open = flag(j, "open");
    const std::string shown = has(j, "view") ? text(j, "view") : text(editorPart, "view");
    s.view = named(shown, {"Sheet", "EditorList", "EditorProgram"}, view::ShopView::Sheet);
    s.canShop = flag(j, "canShop");
    s.access = txt(j, "access");
    s.query = txt(j, "query");
    s.checkout.phase = named(text(j, "phase"), {"idle", "quote", "commit"}, view::CheckoutPhase::Idle);
    s.checkout.message = txt(j, "status");
    s.checkout.bad = flag(j, "bad");
    const Json autoBuy = at(j, "autoBuy");
    if (autoBuy.isObject()) {
      s.autoBuy = txt(autoBuy, "label");
      s.autoBuyPaused = flag(autoBuy, "paused");
      s.autoBuyDone = flag(autoBuy, "done");
      // shop.ts: the button's tooltip.
      s.autoBuyTip =
          keep(base::cat("Build order ", text(autoBuy, "name"), ": ",
                         s.autoBuyPaused ? "paused, nothing is bought for you" : "the next entries are bought whenever you can pay for them here"));
    }
    s.affordable = has(j, "affordable") ? flag(j, "affordable") : flag(hudPart, "affordable");

    const Json sheet = at(j, "sheet");
    s.hero.figure = keep(ownFigure);
    s.hero.name = keep(ownFigure.empty() ? std::string() : figureLabel(ownFigure));
    s.hero.credits = keep(grouped(num(j, "credits", num(sheet, "credits"))));
    // sheetView.ts updateCredits: the pill over the wallet after a purchase or a sale ("-80", "+120"), from its time.
    shopFeedback = at(j, "feedback");
    shopErrorAt = at(j, "errorAt");
    if (shopFeedback.isObject()) {
      const double delta = num(shopFeedback, "delta");
      s.hero.delta = keep(delta > 0 ? base::cat("+", digits(delta)) : delta < 0 ? digits(delta) : std::string());
      s.hero.deltaGain = text(shopFeedback, "kind") == "sell";
      s.hero.deltaAt = displayTime(shopFeedback, "at");
    }
    if (!sheet.isObject()) return s;
    // sheetView.ts: the stage grows with the chassis, and the badge names it from level 1 on.
    const double chassis = std::clamp(num(sheet, "chassisLevel"), 0.0, 15.0);
    s.hero.artScale = static_cast<float>(1.0 + 0.015 * chassis);
    if (num(sheet, "chassisLevel") > 0) {
      s.hero.chassis = keep(base::cat("Chassis ", fixed2(num(sheet, "chassisRadius")), " m · +", digits(num(sheet, "chassisBonusHp")), " HP"));
    }
    shopArt = at(j, "art");
    navRows.clear();
    for (const Json& key : list(sheet, "navRows")) {
      if (key.isString()) navRows.insert(key.asString());
    }
    Rows body;
    Rows programs;
    Rows passives;
    bodyRows(body, sheet);
    programRows(programs, sheet);
    passiveRows(passives, sheet);
    s.body = keepList(std::move(body));
    s.programs = keepList(std::move(programs));
    s.passives = keepList(std::move(passives));
    return s;
  }

  // ---- The advanced Program editor: written in the seam's shape (port/client/headless/editor.ts), times in milliseconds.

  view::ParamOption option(const Json& j) {
    view::ParamOption o;
    o.value = txt(j, "value");
    o.label = txt(j, "label");
    o.tip = txt(j, "tip");
    o.selected = flag(j, "selected");
    o.enabled = flag(j, "enabled", true);
    return o;
  }

  view::BlockChoice blockChoice(const Json& j) {
    view::BlockChoice c;
    c.block = txt(j, "block");
    c.label = txt(j, "label");
    c.category = txt(j, "category");
    c.summary = txt(j, "summary");
    c.partial = flag(j, "partial");
    return c;
  }

  view::EditorParam param(const Json& j) {
    view::EditorParam p;
    p.param = txt(j, "param");
    p.label = txt(j, "label");
    p.hint = txt(j, "hint");
    p.doc = txt(j, "doc");
    p.kind = named(text(j, "kind"), {"Number", "Enum", "Bool", "Key", "Set", "Amount"}, view::ParamKind::Number);
    p.optional = flag(j, "optional");
    p.set = flag(j, "set", true);
    p.value = real(j, "value");
    p.min = real(j, "min");
    p.max = real(j, "max", 1.f);
    p.step = real(j, "step", 0.1f);
    p.scale = named(text(j, "scale"), {"Linear", "Log", "Sqrt"}, view::EditorParam::Scale::Linear);
    p.whole = flag(j, "whole");
    p.unit = txt(j, "unit");
    p.percent = flag(j, "percent");
    p.options = each<view::ParamOption>(list(j, "options"), [&](const Json& o) { return option(o); });
    p.on = flag(j, "on");
    p.text = txt(j, "text");
    p.amountSummary = txt(j, "amountSummary");
    p.parts = each<view::AmountPart>(list(j, "parts"), [&](const Json& a) {
      view::AmountPart part;
      part.part = txt(a, "part");
      part.label = txt(a, "label");
      part.value = real(a, "value");
      part.min = real(a, "min");
      part.max = real(a, "max", 1.f);
      part.step = real(a, "step", 0.05f);
      part.percent = flag(a, "percent");
      part.inert = txt(a, "inert");
      return part;
    });
    p.inert = txt(j, "inert");
    p.error = flag(j, "error");
    return p;
  }

  view::EditorCard card(const Json& j) {
    view::EditorCard c;
    c.path = txt(j, "path");
    c.depth = whole(j, "depth");
    c.title = txt(j, "title");
    c.category = txt(j, "category");
    // By the category's English, which is what the logic words; a translation is laid over what is shown, not over this.
    c.kind = named(text(j, "category"), {"Other", "Delivery", "Effect", "Action", "Condition"}, view::BlockKind::Other);
    c.partial = flag(j, "partial");
    c.partialTip = txt(j, "partialTip");
    c.summary = txt(j, "summary");
    c.cost = txt(j, "cost");
    c.cheaper = flag(j, "cheaper");
    c.dearest = flag(j, "dearest");
    c.errors = texts(j, "errors");
    c.params = each<view::EditorParam>(list(j, "params"), [&](const Json& p) { return param(p); });
    c.slots = each<view::EditorSlot>(list(j, "slots"), [&](const Json& s) {
      view::EditorSlot slot;
      slot.slot = txt(s, "slot");
      slot.title = txt(s, "title");
      slot.doc = txt(s, "doc");
      slot.required = flag(s, "required");
      slot.children = texts(s, "children");
      slot.accepts = each<view::BlockChoice>(list(s, "accepts"), [&](const Json& b) { return blockChoice(b); });
      slot.addLabel = txt(s, "addLabel");
      slot.plain = flag(s, "plain");
      slot.error = txt(s, "error");
      slot.broken = txt(s, "broken");
      return slot;
    });
    c.changeTo = each<view::BlockChoice>(list(j, "changeTo"), [&](const Json& b) { return blockChoice(b); });
    c.inList = flag(j, "inList");
    c.canMoveUp = flag(j, "canMoveUp");
    c.canMoveDown = flag(j, "canMoveDown");
    c.canRemove = flag(j, "canRemove");
    c.removeTip = txt(j, "removeTip");
    c.unknown = txt(j, "unknown");
    return c;
  }

  view::Editor editor(const Json& j) {
    view::Editor e;
    if (!j.isObject()) return e;
    e.programs = each<view::EditorProgram>(list(j, "programs"), [&](const Json& p) {
      view::EditorProgram out;
      out.id = txt(p, "id");
      out.name = txt(p, "name");
      const std::string tile = tileCode(at(p, "icon"));
      out.icon = keep(tile.empty() ? std::string() : base::cat("tile:", tile));
      out.iconTint = txt(at(p, "icon"), "tint");
      out.remove = txt(p, "remove");
      out.removable = flag(p, "removable");
      out.error = txt(p, "error");
      return out;
    });
    e.canAdd = flag(j, "canAdd");
    const Json d = at(j, "draft");
    if (!d.isObject()) return e;
    e.draft.id = txt(d, "id");
    e.draft.name = txt(d, "name");
    e.draft.kinds = each<view::ParamOption>(list(d, "kinds"), [&](const Json& o) { return option(o); });
    e.draft.proc = real(d, "proc");
    e.draft.procInert = flag(d, "procInert");
    e.draft.procHint = txt(d, "procHint");
    e.draft.nameError = txt(d, "nameError");
    e.draft.procError = txt(d, "procError");
    e.draft.headerErrors = texts(d, "headerErrors");
    e.draft.canUndo = flag(d, "canUndo");
    e.draft.canRedo = flag(d, "canRedo");
    e.draft.notice = txt(d, "notice");
    e.draft.noticeAt = displayTime(d, "noticeAt");
    e.draft.problems = txt(d, "problems");
    e.draft.looseErrors = texts(d, "looseErrors");
    e.draft.cards = each<view::EditorCard>(list(d, "cards"), [&](const Json& c) { return card(c); });
    e.draft.install = txt(d, "install");
    e.draft.installable = flag(d, "installable");
    e.draft.installError = txt(d, "installError");
    e.draft.flashPath = txt(d, "flashPath");
    e.draft.flashNew = flag(d, "flashNew");
    e.draft.flashAt = displayTime(d, "flashAt");
    e.draft.readOnly = flag(d, "readOnly");
    e.draft.focusPath = txt(d, "focusPath");
    e.draft.focusField = txt(d, "focusField");
    return e;
  }

  // ---- Build orders: written in the seam's shape (port/client/headless/orders.ts).

  view::RowChoice pick(const Json& j) {
    view::RowChoice c;
    c.id = txt(j, "id");
    c.label = txt(j, "label");
    c.tip = txt(j, "tip");
    c.selected = flag(j, "selected");
    c.enabled = flag(j, "enabled", true);
    return c;
  }

  view::BuildOrders orders(const Json& j) {
    view::BuildOrders o;
    if (!j.isObject()) return o;
    o.figure = txt(j, "figure");
    const Json outgoing = at(j, "outgoing");
    o.outgoing.serial = count(outgoing, "serial");
    o.outgoing.toFile = flag(outgoing, "toFile");
    o.outgoing.fileName = txt(outgoing, "fileName");
    o.outgoing.text = txt(outgoing, "text");
    o.note = txt(j, "note");
    o.intro = txt(j, "intro");
    o.chooserLabel = txt(j, "chooserLabel");
    o.chooser = each<view::RowChoice>(list(j, "chooser"), [&](const Json& c) { return pick(c); });
    o.rows = each<view::PresetRow>(list(j, "rows"), [&](const Json& r) {
      view::PresetRow out;
      out.id = txt(r, "id");
      out.name = txt(r, "name");
      out.meta = txt(r, "meta");
      out.warning = txt(r, "warning");
      out.inForce = flag(r, "inForce");
      return out;
    });
    o.canAdd = flag(j, "canAdd");
    o.status = txt(j, "status");
    o.storage = txt(j, "storage");
    return o;
  }

  view::OrderEditor orderEditor(const Json& j) {
    view::OrderEditor e;
    if (!j.isObject()) return e;
    e.open = flag(j, "open");
    e.name = txt(j, "name");
    e.figures = each<view::RowChoice>(list(j, "figures"), [&](const Json& c) { return pick(c); });
    e.entries = each<view::OrderEntry>(list(j, "entries"), [&](const Json& entry) {
      view::OrderEntry out;
      out.id = txt(entry, "id");
      out.label = txt(entry, "label");
      out.detail = txt(entry, "detail");
      out.cost = txt(entry, "cost");
      out.total = txt(entry, "total");
      out.problem = txt(entry, "problem");
      out.furtherCopy = flag(entry, "furtherCopy");
      out.waiting = flag(entry, "waiting");
      return out;
    });
    e.emptyText = txt(j, "emptyText");
    e.footer = txt(j, "footer");
    e.message = txt(j, "message");
    return e;
  }

  // ---- The screens outside a match: the browser's menu models (port/client/headless/session.ts).

  view::List<view::Choice> options(const Json& j, const char* key, const std::string& selected) {
    return each<view::Choice>(list(j, key), [&](const Json& o) {
      view::Choice c;
      const std::string value = text(o, "value");
      c.id = keep(value);
      c.label = txt(o, "label");
      c.tip = txt(o, "tip");
      c.selected = !value.empty() && value == selected;
      return c;
    });
  }

  view::FigurePicker picker(const Json& j) {
    view::FigurePicker p;
    if (!j.isObject()) return p;
    p.enabled = !flag(j, "disabled");
    p.figures = each<view::FigureCard>(list(j, "cards"), [&](const Json& c) {
      view::FigureCard out;
      out.id = txt(c, "id");
      out.label = txt(c, "name");
      out.line = txt(c, "line");
      out.selected = flag(c, "selected");
      out.others = each<view::FigureMark>(list(c, "others"), [&](const Json& m) {
        view::FigureMark mark;
        mark.team = named(text(m, "team"), {"A", "B", "Neutral"}, view::Team::A);
        mark.human = flag(m, "human", true);
        mark.name = txt(m, "name");
        return mark;
      });
      return out;
    });
    const Json featured = at(j, "featured");
    p.featured = txt(featured, "id");
    p.featuredChosen = flag(featured, "selected");
    return p;
  }

  view::Home home(const Json& j) {
    view::Home h;
    if (!j.isObject()) return h;
    h.connection = named(text(j, "connection"), {"Offline", "Connecting", "Online"}, view::Connection::Offline);
    const Json model = at(j, "model");
    const Json play = at(model, "play");
    h.name = txt(model, "name");
    h.identity = txt(model, "identity");
    h.nameLocked = text(model, "identity") == "account";
    h.code = txt(model, "code");
    h.modes = options(play, "modes", text(play, "mode"));
    h.maps = options(play, "maps", text(play, "map"));
    h.canPlay = at(play, "quick").isObject();
    h.canQueue = flag(model, "canQueue");
    h.searching = flag(model, "searching");
    h.canReconnect = flag(model, "displaced") || flag(model, "reconnectAccount");
    h.result = txt(model, "result");
    h.error = txt(j, "error");
    h.picker = picker(at(j, "picker"));
    const Json notes = at(j, "notes");
    h.accountNote = txt(notes, "account");
    h.ordersNote = txt(notes, "orders");
    h.scriptsNote = txt(notes, "scripts");
    return h;
  }

  /** A game in the local network (session/lan: already in the seam's shape). */
  view::Lan lan(const Json& j) {
    view::Lan l;
    if (!j.isObject()) return l;
    l.available = flag(j, "available");
    l.state = named(text(j, "state"), {"Off", "Starting", "Hosting", "Joining", "Joined"}, view::LanState::Off);
    l.address = txt(j, "address");
    l.status = txt(j, "status");
    l.error = txt(j, "error");
    l.notice = txt(j, "notice");
    l.hostAddress = txt(j, "hostAddress");
    l.hostHint = txt(j, "hostHint");
    l.port = whole(j, "port");
    l.games = each<view::LanGame>(list(j, "games"), [&](const Json& g) {
      view::LanGame game;
      game.address = txt(g, "address");
      game.name = txt(g, "name");
      game.line = txt(g, "line");
      game.joinable = flag(g, "joinable");
      return game;
    });
    return l;
  }

  view::Room room(const Json& j, const Json& homePart, const view::Lan& network) {
    view::Room r;
    const Json model = at(j, "model");
    if (!model.isObject()) return r;
    r.queue = flag(model, "queue");
    r.heading = txt(model, "code");
    // In a game in the local network nobody types the room's code: the heading is the address friends join with.
    r.lan = network.state == view::LanState::Hosting || network.state == view::LanState::Joined;
    r.lanHost = network.state == view::LanState::Hosting;
    if (r.lan) r.heading = network.hostAddress;
    r.context = txt(model, "context");
    r.status = txt(model, "status");
    r.canConfigure = flag(model, "canConfigure");
    // room.ts shows "Start match" by canConfigure and never disables it; the server refuses a start nobody sits for
    // ("Take a seat before you start."), and the status line says so. roomModel has no field of its own for it.
    r.canStart = r.canConfigure;
    r.seated = flag(model, "seated");
    r.running = flag(model, "running");
    r.modes = options(model, "modes", text(model, "mode"));
    r.maps = options(model, "maps", text(model, "map"));
    // The free seats' two kinds are offered by room.ts:23-25 itself; the model says which one the room has.
    static const Json freeSeats = Json::parse(R"({"bots":[{"value":"programs","label":"Program bots"},{"value":"default","label":"Augment bots"}]})");
    r.bots = options(freeSeats, "bots", text(model, "bots"));
    r.levels = options(model, "levels", text(model, "level"));
    r.setupSummary = txt(model, "summary");
    r.levelBadge = txt(model, "levelLabel");
    r.levelText = txt(model, "levelText");
    r.levelEnforcement = txt(model, "enforcement");
    r.teams = each<view::RoomTeam>(list(model, "teams"), [&](const Json& t) {
      view::RoomTeam team;
      team.name = txt(t, "name");
      team.team = named(text(t, "team"), {"A", "B", "Neutral"}, view::Team::A);
      team.count = txt(t, "count");
      team.seats = each<view::RoomSeat>(list(t, "seats"), [&](const Json& s) {
        view::RoomSeat seat;
        const std::string name = text(s, "name");
        seat.id = whole(s, "id");
        seat.own = flag(s, "own");
        // roomModel.ts names a seat nobody sits on after the bot that plays it: "Bot · <kind> (<lane>)".
        seat.bot = !seat.own && name.rfind("Bot · ", 0) == 0;
        seat.empty = seat.bot;
        seat.name = keep(name);
        seat.figure = txt(s, "figure");
        seat.tier = txt(s, "tier");
        seat.canSit = flag(s, "canSit");
        seat.reconnecting = flag(s, "reconnecting");
        const Json claim = at(s, "claim");
        if (claim.isObject()) {
          seat.script = keep(dotted({text(claim, "name"), base::cat(text(claim, "levelLabel"), " ", text(claim, "shortHash")),
                                     flag(claim, "verified") ? std::string() : std::string("Unverified")}));
        }
        return seat;
      });
      return team;
    });
    r.watching = txt(model, "watching");
    r.lastResult = txt(model, "result");
    // lobby.ts has one status line for home and room; the session keeps its text with the home part of the frame. In
    // the room it says why a start was refused ("Take a seat before you start.").
    r.error = txt(homePart, "error");
    const Json own = at(model, "picker");
    r.picker = picker(own.isObject() ? own : at(j, "picker"));
    r.picker.heading = txt(model, "pickerTitle");
    r.picker.note = txt(model, "pickerDescription");
    return r;
  }

  /** The settings and key bindings (session/desk: already in the seam's shape, field for field). */
  view::Settings settings(const Json& j) {
    view::Settings out;
    if (!j.isObject()) return out;
    out.keysNote = txt(j, "keysNote");
    out.settings = each<view::Setting>(list(j, "settings"), [&](const Json& row) {
      view::Setting setting;
      setting.id = txt(row, "id");
      setting.category = txt(row, "category");
      setting.label = txt(row, "label");
      setting.kind = named(text(row, "kind"), {"Toggle", "Choice", "Slider", "Key", "Action"}, view::SettingKind::Toggle);
      setting.on = flag(row, "on");
      setting.value = real(row, "value");
      setting.min = real(row, "min");
      setting.max = real(row, "max", 1);
      setting.step = real(row, "step");
      setting.valueText = txt(row, "valueText");
      setting.choices = each<view::Choice>(list(row, "choices"), [&](const Json& c) {
        view::Choice choice;
        choice.id = txt(c, "id");
        choice.label = txt(c, "label");
        choice.tip = txt(c, "tip");
        choice.selected = flag(c, "selected");
        choice.enabled = !c["enabled"].isBool() || c["enabled"].asBool();
        return choice;
      });
      setting.key = txt(row, "key");
      setting.shift = flag(row, "shift");
      setting.action = txt(row, "action");
      return setting;
    });
    return out;
  }

  view::Loading loading(const Json& j) {
    view::Loading l;
    if (!j.isObject()) return l;
    l.phase = named(text(j, "phase"), {"Loading", "Countdown", "Go"}, view::LoadingPhase::Loading);
    l.map = txt(j, "map");
    l.mapName = txt(j, "mapName");
    l.mode = txt(j, "mode");
    l.seats = each<view::LoadingSeat>(list(j, "seats"), [&](const Json& s) {
      view::LoadingSeat seat;
      seat.seat = whole(s, "seat", view::kNoSeat);
      seat.name = txt(s, "name");
      seat.figure = txt(s, "figure");
      seat.team = named(text(s, "team"), {"A", "B", "Neutral"}, view::Team::A);
      seat.relation = named(text(s, "relation"), {"Self", "Ally", "Enemy", "Neutral"}, view::Relation::Ally);
      seat.progress = real(s, "progress");
      seat.ready = flag(s, "ready");
      seat.own = flag(s, "own");
      seat.bot = flag(s, "bot");
      seat.late = flag(s, "late");
      seat.label = txt(s, "label");
      return seat;
    });
    l.countdownEndsAt = displayTime(j, "countdownEndsAt");
    l.status = txt(j, "status");
    l.joiningLate = flag(j, "joiningLate");
    return l;
  }

  // ---- The sound: the reference's own shape with the browser's names (port/client/headless/audio.ts); seconds.

  static view::Bus bus(std::string_view name, view::Bus fallback) {
    return named(name, {"protected", "sfx", "bed", "music", "announcer", "voice"}, fallback);
  }

  view::Audio audio(const Json& j) {
    view::Audio a;
    if (!j.isObject()) return a;
    a.sounds = each<view::Sound>(list(j, "sounds"), [&](const Json& s) {
      view::Sound out;
      out.serial = count(s, "serial");
      out.id = txt(s, "id");
      out.positional = flag(s, "positional");
      out.pos = point(s);
      out.gain = real(s, "gain", 1.f);
      out.rate = real(s, "rate", 1.f);
      out.panScale = real(s, "panScale", 1.f);
      out.tiltDb = real(s, "tiltDb");
      out.delay = num(s, "delay");
      out.bus = bus(text(s, "bus"), view::Bus::Sfx);
      out.subBus = named(text(s, "subBus"), {"none", "ownCast", "incoming", "crowd", "ambient"}, view::SubBus::None);
      out.priority = whole(s, "priority");
      const std::string duck = text(s, "duck");
      out.duck = duck == "threat"              ? view::Duck::Threat
                 : duck == "personal"          ? view::Duck::PersonalImpact
                 : duck == "heavy"             ? view::Duck::HeavyImpact
                 : duck == "program"           ? view::Duck::ProgramImpact
                 : duck == "interrupt"         ? view::Duck::Interrupt
                 : duck == "incomingSkillshot" ? view::Duck::IncomingSkillshot
                                               : view::Duck::None;
      out.steals = count(s, "steals");
      return out;
    });
    a.loops = each<view::Loop>(list(j, "loops"), [&](const Json& l) {
      view::Loop out;
      out.key = count(l, "key");
      out.id = txt(l, "id");
      out.positional = flag(l, "positional");
      out.pos = point(l);
      out.gain = real(l, "gain", 1.f);
      out.rate = real(l, "rate", 1.f);
      out.bus = bus(text(l, "bus"), view::Bus::Bed);
      out.smoothing = real(l, "smoothing", 0.08f);
      return out;
    });
    a.lines = each<view::Line>(list(j, "lines"), [&](const Json& l) {
      view::Line out;
      out.serial = count(l, "serial");
      out.id = txt(l, "id");
      out.kind = named(text(l, "kind"), {"announcer", "figure", "preview"}, view::LineKind::Announcer);
      out.positional = flag(l, "positional");
      out.pos = point(l);
      out.gain = real(l, "gain", 1.f);
      return out;
    });
    const Json music = at(j, "music");
    a.music.mode = named(text(music, "mode"), {"silent", "menu", "match", "matchEnd"}, view::MusicMode::Silent);
    a.music.intensity = named(text(music, "intensity"), {"base", "calm", "objective", "core"}, view::MusicIntensity::Base);
    a.music.lowpassHz = real(music, "lowpassHz", 18000.f);
    a.music.bassCarveDb = real(music, "bassCarveDb");
    a.music.stinger = txt(music, "stinger");
    a.music.bedLift = real(music, "bedLift", 1.f);
    a.master = real(j, "master", 1.f);
    const Items gains = list(j, "busGain");
    const Items fast = list(j, "busFast");
    for (std::size_t i = 0; i < static_cast<std::size_t>(view::kBusCount); ++i) {
      if (i < gains.size() && gains[i].isNumber()) a.busGain[i] = static_cast<float>(gains[i].asNumber());
      if (i < fast.size() && fast[i].isBool()) a.busFast[i] = fast[i].asBool();
    }
    const Items sub = list(j, "subBusDb");
    for (std::size_t i = 0; i < std::size(a.subBusDb); ++i) {
      if (i < sub.size() && sub[i].isNumber()) a.subBusDb[i] = static_cast<float>(sub[i].asNumber());
    }
    a.limiterThresholdDb = real(j, "limiterThresholdDb", -6.f);
    a.limiterRatio = real(j, "limiterRatio", 12.f);
    a.mono = flag(j, "mono");
    return a;
  }

  // ---- Scripts: the tile of the menu (client/scripts/panel.cpp) and the HUD's chip, panel and overlay
  // (client/scripts/matchScripts.cpp), both written in the seam's own shape.

  view::ScriptLevel scriptLevel(const Json& j) {
    view::ScriptLevel l;
    l.id = txt(j, "id");
    l.label = txt(j, "label");
    l.tip = txt(j, "tip");
    return l;
  }

  view::ScriptEditor scriptEditor(const Json& j) {
    view::ScriptEditor e;
    e.open = flag(j, "open");
    e.serial = count(j, "serial");
    if (!e.open) return e;
    e.title = txt(j, "title");
    e.readOnly = flag(j, "readOnly");
    e.name = txt(j, "name");
    e.description = txt(j, "description");
    e.params = txt(j, "params");
    e.levels = each<view::Choice>(list(j, "levels"), [&](const Json& c) {
      view::Choice out;
      out.id = txt(c, "id");
      out.label = txt(c, "label");
      out.tip = txt(c, "tip");
      out.selected = flag(c, "selected");
      out.enabled = flag(c, "enabled", true);
      return out;
    });
    e.tabs = each<view::ScriptTab>(list(j, "tabs"), [&](const Json& t) {
      view::ScriptTab out;
      out.file = txt(t, "file");
      out.label = txt(t, "label");
      out.current = flag(t, "current");
      out.error = flag(t, "error");
      return out;
    });
    e.removeModule = txt(j, "removeModule");
    e.text = txt(j, "text");
    e.lines = whole(j, "lines", 1);
    e.errorLine = whole(j, "errorLine");
    e.errorTip = txt(j, "errorTip");
    e.goToLine = whole(j, "goToLine");
    e.status = txt(j, "status");
    e.statusKind = named(text(j, "statusKind"), {"Plain", "Ok", "Bad"}, view::ScriptStatus::Plain);
    return e;
  }

  view::ScriptsTile scripts(const Json& j) {
    view::ScriptsTile s;
    if (!j.isObject()) return s;
    s.note = txt(j, "note");
    s.chosen = txt(j, "chosen");
    s.level = txt(j, "level");
    s.locked = flag(j, "locked");
    s.badge = scriptLevel(at(j, "badge"));
    s.loaded = flag(j, "loaded");
    s.loadError = txt(j, "loadError");
    s.roomLevel = scriptLevel(at(j, "roomLevel"));
    s.roomText = txt(j, "roomText");
    const Json locked = at(j, "lockedBox");
    s.lockedBox.shown = flag(locked, "shown");
    s.lockedBox.hasPackage = flag(locked, "hasPackage");
    s.lockedBox.name = txt(locked, "name");
    s.lockedBox.level = scriptLevel(at(locked, "level"));
    s.lockedBox.hash = txt(locked, "hash");
    s.lockedBox.text = txt(locked, "text");
    const Json chosen = at(j, "chosenBox");
    s.chosenBox.shown = flag(chosen, "shown");
    s.chosenBox.name = txt(chosen, "name");
    s.chosenBox.version = txt(chosen, "version");
    s.chosenBox.level = scriptLevel(at(chosen, "level"));
    s.chosenBox.description = txt(chosen, "description");
    s.chosenBox.facts = each<view::ScriptFact>(list(chosen, "facts"), [&](const Json& f) {
      view::ScriptFact out;
      out.key = txt(f, "key");
      out.value = txt(f, "value");
      out.tip = txt(f, "tip");
      out.mono = flag(f, "mono");
      return out;
    });
    s.chosenBox.problems =
        each<view::Text>(list(chosen, "problems"), [&](const Json& p) { return keep(p.isString() ? p.asString() : std::string()); });
    s.chosenBox.refusal = txt(chosen, "refusal");
    s.chosenBox.fits = txt(chosen, "fits");
    s.chosenBox.later = txt(chosen, "later");
    s.message = txt(j, "message");
    s.messageBad = flag(j, "messageBad");
    s.storageProblem = txt(j, "storageProblem");
    s.rows = each<view::ScriptRow>(list(j, "rows"), [&](const Json& r) {
      view::ScriptRow out;
      out.id = txt(r, "id");
      out.group = txt(r, "group");
      out.name = txt(r, "name");
      out.badge = flag(r, "badge");
      out.level = scriptLevel(at(r, "level"));
      out.takes = txt(r, "takes");
      out.description = txt(r, "description");
      out.hash = txt(r, "hash");
      out.hashTip = txt(r, "hashTip");
      out.chosen = flag(r, "chosen");
      out.canUse = flag(r, "canUse", true);
      out.useTip = txt(r, "useTip");
      out.example = flag(r, "example");
      return out;
    });
    s.ownNone = txt(j, "ownNone");
    s.editor = scriptEditor(at(j, "editor"));
    s.aboutOpen = flag(j, "aboutOpen");
    s.aboutRoom = txt(j, "aboutRoom");
    s.enforcement = txt(j, "enforcement");
    return s;
  }

  void scriptHud(const Json& j, view::Hud& h) {
    if (!j.isObject()) return;
    const Json overlay = at(j, "overlay");
    h.script.running = flag(overlay, "running");
    h.script.paused = flag(overlay, "paused");
    h.script.chip = txt(overlay, "chip");
    h.script.ground = each<view::ScriptShape>(list(overlay, "ground"), [&](const Json& g) {
      view::ScriptShape out;
      out.shape = shapeOf(text(g, "shape"));
      out.from = vec(g, "from");
      out.to = vec(g, "to");
      out.radius = real(g, "radius");
      out.width = real(g, "width");
      out.rgb = count(g, "rgb");
      return out;
    });
    h.script.texts = each<view::ScriptText>(list(overlay, "texts"), [&](const Json& t) {
      view::ScriptText out;
      out.anchor = named(text(t, "anchor"), {"Map", "Top", "Centre", "Bottom"}, view::ScriptText::Anchor::Map);
      out.pos = vec(t, "pos");
      out.text = txt(t, "text");
      out.rgb = count(t, "rgb");
      return out;
    });
    const Json panel = at(j, "panel");
    view::ScriptPanel& p = h.scriptPanel;
    p.name = txt(panel, "name");
    p.state = txt(panel, "state");
    p.mood = named(text(panel, "mood"), {"Running", "Paused", "Halted"}, view::ScriptPanel::Mood::Running);
    p.info = txt(panel, "info");
    p.error = txt(panel, "error");
    p.movement = flag(panel, "movement", true);
    p.attack = flag(panel, "attack", true);
    p.programs = flag(panel, "programs", true);
    p.shop = flag(panel, "shop", true);
    p.canSwitch = flag(panel, "canSwitch", true);
    p.hash = txt(panel, "hash");
    p.pauseLabel = txt(panel, "pauseLabel");
    p.lastWindow = real(panel, "lastWindow");
    p.instructions = txt(panel, "instructions");
    p.timing = txt(panel, "timing");
    p.priority = txt(panel, "priority");
    p.log = each<view::Text>(list(panel, "log"), [&](const Json& line) { return keep(line.isString() ? line.asString() : std::string()); });
  }

  // ---- The frame.

  void frame(const Json& j, view::Frame& f) {
    f.screen = named(text(j, "screen"), {"Boot", "Home", "Room", "Loading", "Match", "Result"}, view::Screen::Boot);
    f.now = num(j, "now");
    clock.begin(f.now, has(j, "now"), clientNowMs);
    f.delta = num(j, "delta");
    f.tick = whole(j, "tick");
    f.serverTick = whole(j, "serverTick");
    f.ping = real(j, "ping");
    f.connected = flag(j, "connected");

    const Json map = at(j, "map");
    f.map.id = txt(map, "id");
    f.map.mode = txt(map, "mode");
    f.map.width = real(map, "width");
    f.map.height = real(map, "height");
    f.map.viewerIsB = flag(map, "viewerIsB");

    const Json own = at(j, "self");
    ownTeam = text(own, "team");
    ownEntity = whole(own, "entity", view::kNoEntity);
    const int ownSeat = whole(own, "seat", view::kNoSeat);
    f.players = each<view::Player>(list(j, "players"), [&](const Json& p) {
      view::Player out;
      out.seat = whole(p, "seat", view::kNoSeat);
      out.team = named(text(p, "team"), {"A", "B", "Neutral"}, view::Team::A);
      out.relation = relationOf(text(p, "relation"));
      out.name = txt(p, "name");
      out.figure = txt(p, "figure");
      out.bot = flag(p, "bot");
      out.entity = whole(p, "entity", view::kNoEntity);
      if (own.isObject() && out.seat == ownSeat) ownFigure = text(p, "figure");
      return out;
    });
    f.programs = each<view::ProgramLook>(list(j, "programs"), [&](const Json& p) {
      view::ProgramLook out;
      out.id = txt(p, "id");
      out.owner = whole(p, "owner", view::kNoSeat);
      out.name = txt(p, "name");
      out.icon = txt(p, "icon");
      out.shape = shapeOf(text(p, "shape"));
      out.range = real(p, "range");
      out.length = real(p, "length");
      out.width = real(p, "width");
      out.angle = real(p, "angle");
      out.radius = real(p, "radius");
      out.look = named(text(p, "look"), {"Kinetic", "Tech", "Override"}, view::DamageType::Kinetic);
      out.harmless = flag(p, "harmless");
      out.ultimate = flag(p, "ultimate");
      out.blink = flag(p, "blink");
      out.hasShield = flag(p, "hasShield");
      out.hasHeal = flag(p, "hasHeal");
      out.stages = whole(p, "stages", 1);
      out.castSeconds = num(p, "castSeconds");
      return out;
    });

    const Json hudPart = at(j, "hud");
    f.self = self(own, at(hudPart, "bar"));

    std::vector<view::Entity> entities;
    for (const Json& e : list(j, "entities")) entities.push_back(entity(e));
    // Frame::find searches by id; the reference writes them in that order, and a frame that does not is put right.
    const auto byId = [](const view::Entity& a, const view::Entity& b) {
      return a.id < b.id;
    };
    if (!std::is_sorted(entities.begin(), entities.end(), byId)) std::stable_sort(entities.begin(), entities.end(), byId);
    f.entities = keepList(std::move(entities));
    f.structures = each<view::Structure>(list(j, "structures"), [&](const Json& s) { return structure(s); });
    f.zones = each<view::Zone>(list(j, "zones"), [&](const Json& z) { return zone(z); });
    f.objectives = each<view::Objective>(list(j, "objectives"), [&](const Json& o) { return objective(o); });
    f.camps = each<view::Camp>(list(j, "camps"), [&](const Json& c) { return camp(c); });

    const Json fog = at(j, "fog");
    f.fog.cols = whole(fog, "cols");
    f.fog.rows = whole(fog, "rows");
    f.fog.cell = real(fog, "cell", 1.f);
    f.fog.value = each<float>(list(fog, "value"), [](const Json& v) { return v.isNumber() ? static_cast<float>(v.asNumber()) : 0.f; });
    f.fog.revision = count(fog, "revision");

    std::vector<view::Event> events;
    for (const Json& e : list(j, "events")) {
      view::Event beat;
      if (event(e, beat)) events.push_back(beat);
    }
    f.events = keepList(std::move(events));

    const Json sound = at(j, "audio");
    f.hud = hud(hudPart, sound);
    scriptHud(at(j, "scriptHud"), f.hud);
    f.result = result(hudPart);
    f.shop = shop(at(j, "shop"), hudPart, at(j, "editor"));
    f.editor = editor(at(j, "editor"));
    f.orders = orders(at(j, "orders"));
    f.orderEditor = orderEditor(at(j, "orderEditor"));
    f.home = home(at(j, "home"));
    f.scripts = scripts(at(j, "scripts"));
    f.lan = lan(at(j, "lan"));
    f.room = room(at(j, "room"), at(j, "home"), f.lan);
    f.loading = loading(at(j, "loading"));
    f.settings = settings(at(j, "settings"));
    f.audio = audio(sound);
  }
};

}  // namespace

// ---- The display clock (seamFrame.h).

namespace {
/** More than this between how far the display clock ran and how far the client's ran, in seconds: it jumped. */
constexpr double kClockJump = 1.0;
/** An instant not seen for this long (client milliseconds) is forgotten; seen again, it is placed anew. */
constexpr double kForgetMs = 30000.0;
}  // namespace

void DisplayClock::begin(double frameNow, bool hasNow, std::optional<double> clientNowMs) {
  frameNow_ = frameNow;
  clientNowMs_ = clientNowMs;
  if (!clientNowMs.has_value() || !hasNow) {
    // The menus, a loading screen before the match's first view, or no client clock: no display clock runs.
    placed_.clear();
    running_ = false;
    linked_ = false;
    return;
  }
  const double clientMs = *clientNowMs;
  if (!linked_) {
    // The first frame with a display clock: taken as running, so that its placements already last; the next frame
    // says whether it does.
    running_ = true;
  } else if (clientMs > lastClientMs_) {
    // The display clock follows the server's ticks: it runs about as fast as the client's, stands before the match
    // clock starts (the countdown) and can jump when the timeline catches up. Only while it runs do placements last.
    const double ran = frameNow - lastFrameNow_;
    const double expected = (clientMs - lastClientMs_) / 1000.0;
    running_ = ran > 0 && std::abs(ran - expected) <= kClockJump;
  }
  if (!running_) {
    placed_.clear();
  } else {
    for (auto it = placed_.begin(); it != placed_.end();) {
      it = clientMs - it->second.seenMs > kForgetMs ? placed_.erase(it) : std::next(it);
    }
  }
  linked_ = true;
  lastFrameNow_ = frameNow;
  lastClientMs_ = clientMs;
}

double DisplayClock::place(double ms) {
  if (ms == 0) return 0;
  if (!clientNowMs_.has_value()) return ms / 1000.0;
  const double clientMs = *clientNowMs_;
  const double fresh = frameNow_ + (ms - clientMs) / 1000.0;
  if (!running_) return fresh;
  const auto it = placed_.try_emplace(ms, Placed{fresh, clientMs}).first;
  it->second.seenMs = clientMs;
  return it->second.display;
}

const view::Frame& SeamFrame::fill(const base::Json& frame) {
  return fill(frame, base::none, std::nullopt);
}

void SeamFrame::attachMatch(const Match& match) {
  const base::Ref<sim::MapData> map = match.match->map;
  const base::Ref<sim::Grid> grid = match.nav->grid;
  if (worldMapIdentity_ != map.identity()) {
    worldMapIdentity_ = map.identity();
    ++worldRevision_;
    world_ = view::World{};
    worldId_ = map->id;
    worldName_ = map->name;
    world_.map = worldId_;
    world_.name = worldName_;
    world_.width = static_cast<float>(map->width);
    world_.height = static_cast<float>(map->height);
    world_.revision = worldRevision_;
    world_.cols = static_cast<int>(grid->cols);
    world_.rows = static_cast<int>(grid->rows);
    world_.cell = static_cast<float>(grid->cell);

    const auto openCount = static_cast<std::size_t>(grid->open.length());
    worldOpen_.resize(openCount);
    for (std::size_t i = 0; i < openCount; ++i) {
      worldOpen_[i] = static_cast<std::uint8_t>(grid->open[static_cast<double>(i)]);
    }
    world_.open = view::List<std::uint8_t>(worldOpen_.data(), worldOpen_.size());

    worldBrush_.clear();
    worldBrush_.reserve(static_cast<std::size_t>(map->cover.length()));
    for (const base::Ref<sim::MapCover>& cover : map->cover) {
      view::BrushBed bed;
      bed.pos = view::Vec2{static_cast<float>(cover->x), static_cast<float>(cover->y)};
      bed.width = static_cast<float>(cover->w);
      bed.depth = static_cast<float>(cover->h);
      worldBrush_.push_back(bed);
    }
    world_.brush = view::List<view::BrushBed>(worldBrush_.data(), worldBrush_.size());

    worldLanePoints_.clear();
    worldLanes_.clear();
    worldLanePoints_.reserve(static_cast<std::size_t>(map->lanes.length()));
    worldLanes_.reserve(static_cast<std::size_t>(map->lanes.length()));
    for (const base::Ref<sim::MapLane>& lane : map->lanes) {
      std::vector<view::Vec2> points;
      points.reserve(static_cast<std::size_t>(lane->waypoints.length()));
      for (const base::Ref<sim::Point>& p : lane->waypoints) {
        points.push_back(view::Vec2{static_cast<float>(p->x), static_cast<float>(p->y)});
      }
      worldLanePoints_.push_back(std::move(points));
    }
    for (const std::vector<view::Vec2>& points : worldLanePoints_) {
      view::LanePath path;
      path.waypoints = view::List<view::Vec2>(points.data(), points.size());
      worldLanes_.push_back(path);
    }
    world_.lanes = view::List<view::LanePath>(worldLanes_.data(), worldLanes_.size());

    worldBases_.clear();
    worldBases_.reserve(static_cast<std::size_t>(map->bases.length()));
    for (const base::Ref<sim::MapBase>& base : map->bases) {
      view::BaseArea area;
      area.team = base->team == sim::TeamName::A ? view::Team::A : view::Team::B;
      area.pos = view::Vec2{static_cast<float>(base->x), static_cast<float>(base->y)};
      area.radius = static_cast<float>(base->r);
      area.home = base->home.has() ? view::Vec2{static_cast<float>((*base->home)->x), static_cast<float>((*base->home)->y)} : area.pos;
      area.homeRadius = base->home.has() ? static_cast<float>((*base->home)->r) : area.radius;
      worldBases_.push_back(area);
    }
    world_.bases = view::List<view::BaseArea>(worldBases_.data(), worldBases_.size());
  }
  frame_.world = &world_;

  // The JSON frame carries only the fog's sum and revision (frame.cpp leaves out the 36,000 numbers); read the
  // eased visibility grid directly from the match's FogField so the minimap and world see the real fog of war.
  const base::Ref<FogField> fog = match.fog;
  const int cols = static_cast<int>(fog->cols);
  const int rows = static_cast<int>(fog->rows);
  const auto n = static_cast<std::size_t>(fog->value.length());
  if (cols > 0 && rows > 0 && n == static_cast<std::size_t>(cols) * static_cast<std::size_t>(rows)) {
    if (fogIdentity_ != fog.identity() || fogVersion_ != fog->version || fogValues_.size() != n) {
      fogIdentity_ = fog.identity();
      fogVersion_ = fog->version;
      ++fogRevision_;
      fogValues_.resize(n);
      for (std::size_t i = 0; i < n; ++i) {
        fogValues_[i] = static_cast<float>(fog->value[static_cast<double>(i)]);
      }
    }
    frame_.fog.cols = cols;
    frame_.fog.rows = rows;
    frame_.fog.cell = 1.f;
    frame_.fog.value = view::List<float>(fogValues_.data(), fogValues_.size());
    frame_.fog.revision = fogRevision_;
  }
}

const view::Frame& SeamFrame::fill(const base::Json& frame, const base::Null<base::Ref<Match>>& match, std::optional<double> clientNowMs) {
  // The old frame's views point into the storage that is emptied here: it is replaced first.
  frame_ = view::Frame{};
  strings_.clear();
  lists_.clear();
  Mapper mapper{strings_, lists_, std::string(), view::kNoEntity, std::string(), {}, base::Json(), clock_, clientNowMs, base::Json(), base::Json()};
  mapper.frame(frame, frame_);
  if (match.has()) {
    attachMatch(**match);
  } else {
    frame_.world = nullptr;
    fogIdentity_ = nullptr;
  }
  return frame_;
}

}  // namespace cl::client
