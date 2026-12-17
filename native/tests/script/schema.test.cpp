// The view as a script receives it, against the view the rules core builds: every field arrives, with the same
// value, and the schema knows every field the core sends. When the core gains a field, the second test names
// it; adding one line to src/schema.ts is the whole change.
#include "script/schema.h"
#include "base/test.h"
#include "bots/index.h"
#include "script/host.h"
#include "sim/context.h"
#include "sim/systems/commands.h"
#include "sim/systems/step.h"
#include "sim/view/types.h"
#include "sim/view/view.h"
#include "sim/world/world.h"
#include "tests/sim/helpers.h"

namespace cl::script {

/** The same text the Lua side writes for a value: sorted keys, numbers with six decimals. */
static std::string dump(base::Json v) {
  if (v.isNullish()) return "nil";
  if (v.isNumber()) return base::toFixed(v.asNumber(), 6);
  if (!v.isArray() && !v.isObject()) return base::str(v);
  const base::Array<std::string> keys;
  if (v.isArray()) {
    for (double i = 0; i < v.asArray().length(); i++) keys.push(base::str(i + 1));
  } else {
    for (const auto& k : v.asObject().keys()) {
      if (!v[k].isNullish()) keys.push(k);
    }
  }
  keys.sort();
  return "{" + keys.map([&](const std::string& k) { return k + "=" + dump(v.isArray() ? v[base::toNumber(k) - 1] : v[k]); }).join(",") + "}";
}

static const std::string DUMPER = R"lua(
local function dump(v)
  local t = type(v)
  if t == "table" then
    local keys = {}
    for k in pairs(v) do keys[#keys + 1] = tostring(k) end
    table.sort(keys)
    local parts = {}
    for i = 1, #keys do
      local k = keys[i]
      local x = v[k]
      if x == nil then x = v[tonumber(k)] end
      parts[i] = k .. "=" .. dump(x)
    end
    return "{" .. table.concat(parts, ",") .. "}"
  elseif t == "number" then
    return string.format("%.6f", v)
  end
  return tostring(v)
end
local HOST_MADE = { status = true, blocked = true, ping = true, say = true }
function on_window(view)
  -- Events the host makes itself are not in the core's view; they are left out of the comparison.
  local events = {}
  for i = 1, #view.events do
    if not HOST_MADE[view.events[i].type] then events[#events + 1] = view.events[i] end
  end
  view.events = events
  local text = dump(view)
  for i = 1, #text, 450 do print(string.sub(text, i, i + 449)) end
end
)lua";

struct Running {
  base::Fn<base::Ref<sim::PlayerView>(double)> views;
  base::Fn<void()> advance;
  base::Fn<base::Ref<ScriptInit>(double)> init;
  base::Fn<bool()> over;
};

/** A match of the build bots, window by window. */
static Running match(std::string mapId, std::string modeId, base::Array<std::string> types) {
  const auto map = sim::loadMap(mapId);
  const auto mode = sim::loadModes()[modeId];
  const auto ctx = sim::createContext(map, sim::loadBalance(), mode);
  const auto world = sim::createWorld(ctx, 7);
  const base::Array<std::string> lanes;
  if (mode->defaultBots.has()) {
    for (const auto& b : *mode->defaultBots) lanes.push(b->lane);
  }
  const auto init = [=](double seat) {
    const auto p = world->players[seat];
    return base::make<ScriptInit>({.seat = seat,
                                   .team = sim::teamName(p->team),
                                   .slot = p->slot,
                                   .teamSize = ctx->teamSize,
                                   .tickRate = ctx->rules->tickRate,
                                   .windowTicks = ctx->windowTicks,
                                   .map = map,
                                   .balance = ctx->balance,
                                   .mode = mode});
  };
  const auto bots = world->players.map([&](base::Ref<sim::Player> p) {
    const auto data = init(p->seat);
    return bots::createBot(types[base::mod(p->seat, types.length())],
                           base::make<bots::BotInit>({.seat = data->seat,
                                                      .team = data->team,
                                                      .slot = data->slot,
                                                      .teamSize = data->teamSize,
                                                      .seed = 7,
                                                      .tickRate = data->tickRate,
                                                      .windowTicks = data->windowTicks,
                                                      .map = data->map,
                                                      .balance = data->balance,
                                                      .mode = data->mode,
                                                      .lane = lanes.get(base::mod(p->seat, ctx->teamSize)).orElse("")}));
  });
  return {.views = [=](double seat) { return sim::buildPlayerView(ctx, world, seat); },
          .advance =
              [=] {
                for (double seat = 0; seat < ctx->seats; seat++) {
                  for (const auto& cmd : bots[seat]->onWindow(sim::buildPlayerView(ctx, world, seat)))
                    sim::submitCommand(ctx, world, seat, base::toJson(cmd));
                }
                for (double i = 0; i < ctx->windowTicks; i++) sim::step(ctx, world);
              },
          .init = init,
          .over = [=] { return world->winner != -1; }};
}

static base::Array<std::string> BUILDS() {
  static thread_local const base::Array<std::string> value = {"poke", "burst", "onhit", "tank", "assassin", "zone", "dodger", "augments"};
  return value;
}

CL_TEST("round trip: a script reads exactly the view the rules core built") {
  const auto m = match("backstreet", "2v2", {"zone", "burst", "poke", "tank"});
  const base::Array<std::string> log;
  const auto host = createScriptHost(base::make<HostOptions>(
      {.package = base::make<ScriptPackage>(
           {.manifest = base::JsonObject{{"name", "dumper"}, {"api", 1}, {"automation", "full"}}, .files = base::JsonObject{{"main.lua", DUMPER}}}),
       .init = m.init(1),
       .limits = base::make<HostLimitsPatch>({.instructionsPerWindow = 100000000}),
       .onLog = [=](std::string line) { log.push(line); }}));
  double compared = 0;
  double withZones = 0;
  double withCasting = 0;
  double withEffects = 0;
  for (double w = 0; w < 2400 && !m.over(); w++) {
    // Every eighth window, and every window in which something of the Program system is on screen.
    const auto view = m.views(1);
    const bool rich = view->zones.length() > 0 || view->entities.some([&](base::Ref<sim::EntityView> e) {
      return e->casting.has() || e->effects.length() > 0 || e->subtype == "program";
    });
    if (base::mod(w, 8) == 0 || rich) {
      log.setLength(0);
      const auto result = host->onWindow(view);
      const auto reason = host->haltReason();
      test::equal(reason, base::none, reason.has() ? (*reason)->detail : "");
      test::ok(result->log.length() < 200, "the dump fits into the log of a window");
      test::equal(log.join(""), dump(base::toJson(view)), base::cat("window ", w));
      compared++;
      if (view->zones.length() > 0) withZones++;
      if (view->entities.some([&](base::Ref<sim::EntityView> e) { return e->casting.has(); })) withCasting++;
      if (view->entities.some([&](base::Ref<sim::EntityView> e) { return e->effects.length() > 0; })) withEffects++;
    }
    m.advance();
  }
  test::ok(compared > 300, base::cat(compared, " windows compared"));
  test::ok(withZones > 0 && withCasting > 0 && withEffects > 0,
           base::cat("zones ", withZones, ", wind-ups ", withCasting, ", statuses ", withEffects));
}

CL_TEST("coverage: the schema knows every field and every event of real views") {
  const base::Set<std::string> unknown;
  const base::Set<std::string> eventTypes;
  for (const auto& [mapId, modeId, windows] :
       base::Array<std::tuple<std::string, std::string, double>>{{"district", "4v4", 3000}, {"backstreet", "1v1", 3000}}) {
    const auto m = match(mapId, modeId, BUILDS());
    for (double w = 0; w < windows && !m.over(); w++) {
      for (const double seat : base::Array<double>{0, mapId == "district" ? 5.0 : 1.0}) {
        const auto view = m.views(seat);
        if (base::mod(w, 5) == 0) {
          for (const auto& u : unknownFields(base::toJson(view))) unknown.add(u);
        }
        for (const auto& ev : view->events) eventTypes.add(base::str(CL_GET(ev, type)));
      }
      m.advance();
    }
  }
  test::deepEqual(unknown.values().toArray(), base::Array<std::string>{}, "fields the rules core sends and src/schema.ts does not describe");
  // The matches produce most event types; each of them has a struct.
  const auto known = base::Set<std::string>::from(EVENTS().map([&](base::Ref<Struct> e) { return e->name; }));
  for (const auto& t : eventTypes) test::ok(known.has(t), base::cat("event type ", t));
  test::ok(eventTypes.size() >= 12, eventTypes.values().toArray().sort().join(","));
}

CL_TEST("schema: every field has a description and a known kind") {
  const base::Set<std::string> names;
  for (const auto& s : STRUCTS()) {
    test::ok(base::length(s->doc) > 10, s->name);
    test::ok(!names.has(s->name), base::cat("struct ", s->name, " is listed once"));
    names.add(s->name);
    for (const auto& f : s->fields) {
      test::ok(base::length(f->doc) > 3, base::cat(s->name, ".", f->name, " has a description"));
      if (base::Array<FieldKind>{FieldKind::struct_, FieldKind::ostruct, FieldKind::list, FieldKind::olist}.includes(f->kind)) {
        test::ok(f->of.has() && static_cast<bool>(*f->of), base::cat(s->name, ".", f->name, " names its shape"));
      }
    }
  }
}

}  // namespace cl::script
