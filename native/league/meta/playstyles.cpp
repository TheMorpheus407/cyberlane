// The eleven example scripts as ways to play: a kit of Programs and a tactic that stay, and a purchase order that
// is free. A player rewrites the order of a script when prices change; the league does the same
// (meta/orders.ts), and this file is what both sides of that agree on.
//
// An order names Programs by their id in the script's kit. The kits live in Lua (content/scripts/bot-*/kit.lua)
// and are read from there through the script host, so that there is one source for every definition.

#include "league/meta/playstyles.h"

#include "bots/builds.h"
#include "bots/shop.h"
#include "league/content.h"
#include "league/host.h"
#include "script/host.h"
#include "script/node.h"
#include "sim/context.h"
#include "sim/programs/types.h"
#include "sim/view/view.h"
#include "sim/world/world.h"

namespace cl::league {

static base::Cell<base::Null<Kits>> kitsPromise();
static base::Record<base::Ref<sim::ProgramDef>> dumpKit(std::string name);
static std::string luaValue(base::Json v, std::string indent);

base::Array<std::string> PLAYSTYLES() {
  static thread_local const base::Array<std::string> value = {"needle", "lockdown", "stinger", "bulwark", "lunge", "mire",
                                                              "ghost",  "baseline", "snare",   "ram",     "carry"};
  return value;
}

base::Record<base::Array<std::string>> AUGMENTS_OF() {
  static thread_local const base::Record<base::Array<std::string>> value = {
      {"carry", {"weapon", "fireRate", "attackRange", "projectileSpeed", "critChance", "lifesteal", "kineticPen"}}};
  return value;
}

base::Record<base::Ref<Order>> HAND_ORDERS() {
  static thread_local const base::Record<base::Ref<Order>> value = {
      {"needle",
       base::make<Order>({.opening = {base::make<OrderStepProgram>({.program = "needle"}), base::make<OrderStepAugment>({.augment = "compute"}),
                                      base::make<OrderStepProgram>({.program = "lance"}), base::make<OrderStepAugment>({.augment = "compute"}),
                                      base::make<OrderStepAugment>({.augment = "integrity"}),
                                      base::make<OrderStepReplace>({.replace = "needle", .program = "bodkin", .at = 7000})},
                          .cycle = {"compute", "integrity", "compute", "bandwidth", "weapon", "plating"}})},
      {"lockdown",
       base::make<Order>({.opening = {base::make<OrderStepProgram>({.program = "spike"}), base::make<OrderStepProgram>({.program = "lock"}),
                                      base::make<OrderStepAugment>({.augment = "compute"}), base::make<OrderStepAugment>({.augment = "integrity"}),
                                      base::make<OrderStepReplace>({.replace = "lock", .program = "clamp", .at = 6000})},
                          .cycle = {"compute", "integrity", "compute", "weapon", "plating", "bandwidth"}})},
      {"stinger",
       base::make<Order>({.opening = {base::make<OrderStepProgram>({.program = "sting"}), base::make<OrderStepAugment>({.augment = "integrity"}),
                                      base::make<OrderStepAugment>({.augment = "fireRate"}), base::make<OrderStepProgram>({.program = "third"}),
                                      base::make<OrderStepAugment>({.augment = "fireRate"}), base::make<OrderStepAugment>({.augment = "integrity"}),
                                      base::make<OrderStepProgram>({.program = "quicken"})},
                          .cycle = {"fireRate", "weapon", "integrity", "fireRate", "plating", "weapon"}})},
      {"bulwark",
       base::make<Order>({.opening = {base::make<OrderStepProgram>({.program = "bulwark"}), base::make<OrderStepAugment>({.augment = "integrity"}),
                                      base::make<OrderStepProgram>({.program = "patch"}), base::make<OrderStepAugment>({.augment = "plating"})},
                          .cycle = {"integrity", "weapon", "plating", "integrity", "firewall", "weapon"}})},
      {"lunge",
       base::make<Order>({.opening = {base::make<OrderStepProgram>({.program = "lunge"}), base::make<OrderStepAugment>({.augment = "weapon"}),
                                      base::make<OrderStepProgram>({.program = "finish"}), base::make<OrderStepProgram>({.program = "slip"})},
                          .cycle = {"weapon", "weapon", "integrity", "mobility", "weapon", "fireRate"}})},
      {"mire",
       base::make<Order>({.opening = {base::make<OrderStepProgram>({.program = "pulse"}), base::make<OrderStepAugment>({.augment = "compute"}),
                                      base::make<OrderStepProgram>({.program = "mire"}), base::make<OrderStepAugment>({.augment = "integrity"})},
                          .cycle = {"compute", "integrity", "compute", "bandwidth", "plating", "weapon"}})},
      {"ghost", base::make<Order>({.opening = {}, .cycle = {"weapon", "integrity", "weapon", "fireRate", "plating"}})},
      {"baseline", base::make<Order>({.opening = {}, .cycle = {"weapon", "integrity", "weapon", "fireRate", "plating"}})},
      {"snare",
       base::make<Order>({.opening = {base::make<OrderStepProgram>({.program = "spear"}), base::make<OrderStepProgram>({.program = "snare"}),
                                      base::make<OrderStepAugment>({.augment = "compute"}), base::make<OrderStepAugment>({.augment = "integrity"}),
                                      base::make<OrderStepAugment>({.augment = "compute"})},
                          .cycle = {"compute", "integrity", "bandwidth", "compute", "plating", "weapon"}})},
      {"ram",
       base::make<Order>({.opening = {base::make<OrderStepProgram>({.program = "ram"}), base::make<OrderStepAugment>({.augment = "weapon"}),
                                      base::make<OrderStepProgram>({.program = "aegis"}), base::make<OrderStepAugment>({.augment = "fireRate"}),
                                      base::make<OrderStepAugment>({.augment = "integrity"}), base::make<OrderStepProgram>({.program = "stride"})},
                          .cycle = {"weapon", "fireRate", "integrity", "weapon", "plating", "fireRate"}})},
      {"carry", base::make<Order>({.opening = {}, .cycle = {"weapon", "fireRate", "weapon", "fireRate", "attackRange", "critChance"}})},
  };
  return value;
}

static base::Cell<base::Null<Kits>> kitsPromise() {
  static thread_local const base::Cell<base::Null<Kits>> value(base::none);
  return value;
}

const std::string DUMP = R"(
local cl = require("cyberlane")
local kit = require("kit")
function on_window(view)
  local names = {}
  for name, value in pairs(kit) do
    if type(value) == "table" and value.id and value.root then names[#names + 1] = name end
  end
  table.sort(names)
  local programs = {}
  for _, name in ipairs(names) do programs[#programs + 1] = kit[name] end
  cl.commit({ augments = {}, programs = programs })
end
)";

static base::Record<base::Ref<sim::ProgramDef>> dumpKit(std::string name) {
  const auto pkg = script::loadScript("bot-" + name);
  if (pkg->files["kit.lua"].isUndefined()) return {};
  const auto content = loadContent("backstreet", "1v1");
  const auto ctx = sim::createContext(content->map, content->balance, content->mode, content->pricing);
  const auto world = sim::createWorld(ctx, 1);
  const auto host = script::createScriptHost(base::make<script::HostOptions>({
      .package = base::make<script::ScriptPackage>({
          .manifest =
              base::JsonObject{
                  {"name", "kit-of-" + name}, {"api", 1}, {"automation", "full"}, {"main", "dump.lua"}, {"modules", base::JsonArray{"kit.lua"}}},
          .files = base::JsonObject{{"dump.lua", DUMP}, {"kit.lua", pkg->files["kit.lua"]}},
      }),
      .params = base::Json(base::JsonObject{}),
      .init = base::make<script::ScriptInit>({.seat = 0,
                                              .team = sim::teamName(0),
                                              .slot = 0,
                                              .teamSize = ctx->teamSize,
                                              .tickRate = ctx->rules->tickRate,
                                              .windowTicks = ctx->windowTicks,
                                              .map = content->map,
                                              .balance = ctx->balance,
                                              .mode = content->mode,
                                              .pricing = content->pricing}),
  }));
  const auto halted = [&]() -> base::Null<std::string> {
    const auto h = host->haltReason();
    return h == base::none ? base::Null<std::string>(base::none) : base::cat(h->message, " ", h->detail);
  };
  if (halted() != base::none) throw base::Error(base::cat("kit of ", name, ": ", *halted()));
  const auto result = host->onWindow(sim::buildPlayerView(ctx, world, 0));
  if (halted() != base::none) throw base::Error(base::cat("kit of ", name, ": ", *halted()));
  const base::Record<base::Ref<sim::ProgramDef>> out{};
  for (const auto& cmd : result->commands) {
    const auto commit = cmd.tryAs<sim::CommandCommit>();
    if (!commit) continue;
    const auto programs = commit->build["programs"];
    for (const auto& def : programs.isNullish() ? base::JsonArray{} : programs.asArray())
      out.set(def["id"].asString(), base::castJson<base::Ref<sim::ProgramDef>>(base::deepClone(def)));
  }
  return out;
}

/** The Programs of every example script, by script and Program id, read from the Lua kits. */
Kits loadKits() {
  if (kitsPromise().get() == base::none) {
    kitsPromise().set([&] {
      const Kits kits{};
      for (const auto& name : PLAYSTYLES()) kits.set(name, dumpKit(name));
      return kits;
    }());
  }
  return *kitsPromise().get();
}

/** Checks an order against a kit: every Program it names exists, a swap replaces what an earlier step bought. */
base::Array<std::string> orderProblems(base::Ref<Order> order, base::Record<base::Ref<sim::ProgramDef>> kit, base::Array<std::string> augments) {
  const base::Array<std::string> out{};
  const base::Set<std::string> owned{};
  for (const auto& step : order->opening) {
    if (const auto augment = step.tryAs<OrderStepAugment>()) {
      if (!augments.includes(augment->augment)) out.push(base::cat("unknown Augment \"", augment->augment, "\""));
    } else if (const auto replace = step.tryAs<OrderStepReplace>()) {
      if (!kit.get(replace->program)) out.push(base::cat("the kit has no Program \"", replace->program, "\""));
      if (!owned.has(replace->replace)) out.push(base::cat("\"", replace->replace, "\" is swapped out before it was bought"));
      owned.del(replace->replace);
      owned.add(replace->program);
    } else {
      const auto program = step.as<OrderStepProgram>();
      if (!kit.get(program->program)) out.push(base::cat("the kit has no Program \"", program->program, "\""));
      if (owned.has(program->program)) out.push(base::cat("\"", program->program, "\" is bought twice"));
      owned.add(program->program);
    }
  }
  if (order->cycle.length() == 0) out.push("the cycle is empty");
  for (const auto& id : order->cycle) {
    if (!augments.includes(id)) out.push(base::cat("unknown Augment \"", id, "\" in the cycle"));
  }
  return out;
}

/**
 * An order as a build a bot can play: the TypeScript tactic (`ts:<name>`), the generic script (`gen:<name>`) or
 * the script the order belongs to (`ord:<script>:<name>`). The Uplink is bought second, as the hand-written
 * orders do; where every Operative has one from the start that step is done before the match begins.
 */
base::Ref<bots::BuildSpec> specOf(std::string name, base::Ref<Order> order, base::Record<base::Ref<sim::ProgramDef>> kit) {
  const base::Array<bots::Step> opening{};
  const auto def = [&](std::string id) -> base::Ref<sim::ProgramDef> {
    const auto d = id == "uplink" ? base::Opt<base::Ref<sim::ProgramDef>>(bots::UPLINK()) : kit.get(id);
    if (!d) throw base::Error(base::cat("order \"", name, "\": the kit has no Program \"", id, "\""));
    return *d;
  };
  const auto steps = withUplink(order->opening);
  for (const auto& step : steps) {
    if (const auto augment = step.tryAs<OrderStepAugment>())
      opening.push(base::make<bots::StepAugment>({.augment = augment->augment}));
    else if (const auto replace = step.tryAs<OrderStepReplace>())
      opening.push(base::make<bots::StepReplace>({.replace = replace->replace, .program = def(replace->program), .at = replace->at}));
    else
      opening.push(base::make<bots::StepProgram>({.program = def(step.as<OrderStepProgram>()->program)}));
  }
  const bool buys = steps.some([&](OrderStep s) {
    return (s.is<OrderStepProgram>() && s.as<OrderStepProgram>()->program == "uplink") ||
           (s.is<OrderStepReplace>() && s.as<OrderStepReplace>()->program == "uplink");
  });
  return base::make<bots::BuildSpec>({.name = name,
                                      .idea = "a script's purchase order",
                                      .opening = opening,
                                      .kit = {},
                                      .plans = {order->cycle.slice()},
                                      .dodge = true,
                                      .uplink = buys ? base::Null<std::string>("uplink") : base::none});
}

/**
 * The steps of an order as a bot buys them: an order with Programs buys the Uplink second, as the hand-written
 * orders do. Where every Operative holds an Uplink from the start that step is done before the match begins;
 * where it has to be bought, an order of Augments alone goes without, as the two scripts without Programs do.
 */
base::Array<OrderStep> withUplink(base::Array<OrderStep> opening) {
  const auto out = opening.map([&](OrderStep s) -> OrderStep {
    if (const auto augment = s.tryAs<OrderStepAugment>()) return base::make<OrderStepAugment>(**augment);
    if (const auto replace = s.tryAs<OrderStepReplace>()) return base::make<OrderStepReplace>(**replace);
    return base::make<OrderStepProgram>(*s.as<OrderStepProgram>());
  });
  const bool programs = out.some([&](OrderStep s) { return s.is<OrderStepProgram>() || s.is<OrderStepReplace>(); });
  const bool has = out.some([&](OrderStep s) {
    return (s.is<OrderStepProgram>() && s.as<OrderStepProgram>()->program == "uplink") ||
           (s.is<OrderStepReplace>() && s.as<OrderStepReplace>()->program == "uplink");
  });
  if (programs && !has) out.splice(base::min(1, out.length()), 0, {base::make<OrderStepProgram>({.program = "uplink"})});
  return out;
}

std::string ORDER_FILE() {
  static thread_local const std::string value = joinPath(CONTENT_DIR(), "scripts", "orders.json");
  return value;
}

base::Ref<OrderFile> readOrderFile(std::string file) {
  if (!base::fileExists(file)) return base::make<OrderFile>({.note = "", .madeFor = {}, .orders = {}});
  return base::parse<base::Ref<OrderFile>>(base::readTextFile(file));
}

/** The order a script plays with in a team of this size: the optimised one if there is one, else the hand-written one. */
base::Ref<Order> orderFor(base::Ref<OrderFile> file, double teamSize, std::string name) {
  const auto size = file->orders.get(base::str(teamSize));
  const auto order = size ? (*size).get(name) : base::Opt<base::Ref<Order>>(base::none);
  return order ? *order : HAND_ORDERS()[name];
}

static std::string luaValue(base::Json v, std::string indent) {
  if (v.isString()) return base::stringify(v);
  if (v.isNumber()) return base::str(v.asNumber());
  if (v.isArray()) {
    if (v.asArray().every([&](base::Json x) { return x.isString(); }))
      return "{ " + v.asArray().map([&](base::Json x) { return base::stringify(x); }).join(", ") + " }";
    return "{\n" + v.asArray().map([&](base::Json x) { return indent + "  " + luaValue(x, indent + "  ") + ",\n"; }).join("") + indent + "}";
  }
  const auto o = v.asObject();
  // Step tables on one line; maps of names over several.
  const auto keys = o.keys();
  const bool flat = keys.every([&](std::string k) { return o[k].typeOf() != "object"; });
  const auto name = [&](std::string k) {
    return base::RegExp("^[A-Za-z_][A-Za-z0-9_]*$").test(k) ? k : base::cat("[", base::stringify(k), "]");
  };
  if (flat) return "{ " + keys.map([&](std::string k) { return base::cat(name(k), " = ", luaValue(o[k], indent)); }).join(", ") + " }";
  return "{\n" + keys.map([&](std::string k) { return base::cat(indent, "  ", name(k), " = ", luaValue(o[k], indent + "  "), ",\n"); }).join("") +
         indent + "}";
}

/** content/scripts/common/orders.lua: the same orders as a Lua module the scripts read. */
std::string ordersLua(base::Ref<OrderFile> file) {
  const base::Record<base::Record<base::Ref<Order>>> sizes{};
  for (const auto& size : file->orders.keys().sort()) {
    sizes.set(size, {});
    for (const auto& name : PLAYSTYLES()) {
      const auto order = file->orders[size].get(name);
      if (order) sizes[size].set(name, base::make<Order>({.opening = withUplink(order->opening), .cycle = order->cycle}));
    }
  }
  return base::Array<std::string>{
      "-- Purchase orders of the example bots, by team size and bot. WRITTEN BY THE LEAGUE: do not edit by hand.",
      "--",
      "-- `npm run orders` searches, for every bot, the order of purchases that wins most under the prices in",
      "-- content/pricing.json, and writes content/scripts/orders.json and this file from it. A bot without an entry",
      "-- for its team size plays the order written in its main.lua. A step names a Program of the bot's kit by id:",
      "-- { program = id }, { augment = id }, or { replace = id, program = id, at = credits } (swap one Program for",
      "-- another once build and purse together are worth `at` Credits).",
      "return " + luaValue(base::toJson(sizes), ""),
      "",
  }
      .join("\n");
}

}  // namespace cl::league
