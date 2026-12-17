// What the client knows about a Program: its definition compiled with the core's own validator (so it reads the
// same normalised tree the server runs), plus what casting and drawing need from it: what a cast must name, the
// cast range, the shape a preview shows, the damage type that picks the hologram pattern, and the runtime cost.
// Pure (no DOM, no three.js), so that tests run it in Node.
#include "client/programs/model.h"

#include "sim/content/rules.h"
#include "sim/programs/registry.h"
#include "sim/programs/validate.h"

namespace cl::client {

static base::Array<std::string> CAST_SLOTS();
static base::Array<base::Ref<sim::CNode>> kidsOf(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n, base::Array<std::string> slots);
static CastShape shapeOf(base::Ref<sim::CompiledProgram> prog, double stage = 0);
static DamageLook lookOf(base::Ref<sim::CompiledProgram> prog);

static base::Array<std::string> CAST_SLOTS() {
  static thread_local const base::Array<std::string> value = {"do", "onStart", "onTick", "onComplete", "while"};
  return value;
}

static base::Array<base::Ref<sim::CNode>> kidsOf(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n, base::Array<std::string> slots) {
  const base::Array<base::Ref<sim::CNode>> out;
  for (const auto& s : slots)
    for (const auto& k : n->kids.get(s).orElse({})) out.push(prog->nodes[k]);
  return out;
}

/** The first node of the cast level that has a shape to show, in tree order (deliveries and movement first). */
static CastShape shapeOf(base::Ref<sim::CompiledProgram> prog, double stage) {
  const auto root = prog->nodes[0];
  const auto stages = prog->recast != base::none ? prog->recast->kids.get("stages").orElse({}) : base::Array<double>{};
  const auto level =
      stage > 0 && stages.get(stage - 1).has() ? kidsOf(prog, prog->nodes[stages[stage - 1]], {"do"}) : kidsOf(prog, root, CAST_SLOTS());
  // Delays only defer what is below them: look through them.
  const base::Array<base::Ref<sim::CNode>> flat;
  base::Fn<void(base::Ref<sim::CNode>)> visit;
  visit = [&](base::Ref<sim::CNode> n) {
    if (n->block == "del.delay")
      for (const auto& k : kidsOf(prog, n, {"then"})) visit(k);
    else
      flat.push(n);
  };
  for (const auto& n : level) visit(n);
  for (const auto& n : flat) {
    const auto p = n->p;
    if (n->block == "del.line" || n->block == "del.line_area") {
      return base::make<CastShapeLine>({.length = p["range"].asNumber(), .width = p["width"].asNumber()});
    }
    if (n->block == "del.cone") {
      return base::make<CastShapeCone>({.range = p["range"].asNumber(), .angle = p["angle"].asNumber()});
    }
    if (n->block == "del.circle") {
      return base::make<CastShapeCircle>(
          {.range = p["range"].asNumber(), .radius = p["radius"].asNumber(), .delay = p.get("delay").orElse(0).asNumber()});
    }
    if (n->block == "wld.trap") {
      return base::make<CastShapeCircle>({.range = p["range"].asNumber(), .radius = p["radius"].asNumber(), .delay = 0});
    }
    if (n->block == "del.nova") {
      return base::make<CastShapeNova>({.radius = p["radius"].asNumber()});
    }
    if (n->block == "wld.zone") {
      return base::make<CastShapeNova>({.radius = p["radius"].asNumber()});
    }
    if (n->block == "del.target_enemy") {
      return base::make<CastShapeTarget>({.range = p["range"].asNumber(), .side = CastShapeTargetSide::enemy});
    }
    if (n->block == "del.target_ally") {
      return base::make<CastShapeTarget>({.range = p["range"].asNumber(), .side = CastShapeTargetSide::ally});
    }
    if (n->block == "mob.dash" || n->block == "mob.leap") {
      return base::make<CastShapeMove>({.distance = p["distance"].asNumber(), .blink = false});
    }
    if (n->block == "mob.blink") {
      return base::make<CastShapeMove>({.distance = p["distance"].asNumber(), .blink = true});
    }
  }
  return base::make<CastShapeSelf>({});
}

/** Damage type of the Program: of its first damage block in tree order, "none" if it deals no damage. */
static DamageLook lookOf(base::Ref<sim::CompiledProgram> prog) {
  for (const auto& n : prog->nodes) {
    if (n->block == "dmg.direct" || n->block == "dmg.dot") {
      const auto t = n->p.get("type").orElse(base::Json{});
      return t == "kinetic" || t == "tech" || t == "override" ? *base::enumFrom<DamageLook>(t.asString()) : DamageLook::tech;
    }
  }
  return DamageLook::none;
}

/**
 * The Uplink every Operative holds without buying it (balance round 2: `innateUplink` in the balance of the match),
 * or null where the switch is off, the block is missing or its definition has no id. It is in nobody's build; its
 * state (charges, fill) is in the own view's `self.programs` under its id.
 */
base::Null<base::Json> innateUplinkDef(base::Ref<sim::BalanceData> balance) {
  const auto data = balance->innateUplink;
  if (data == base::none || !data->enabled) return base::none;
  const auto def = data->definition;
  return def.isObject() && def["id"].isString() ? base::Null<base::Json>(def) : base::none;
}

ProgramBook::ProgramBook(base::Ref<sim::BalanceData> balance)
    : settings(sim::compileRules(balance)->programs), uplink([&]() -> base::Null<base::Ref<ProgramInfo>> {
        const auto def = innateUplinkDef(balance);
        return def.has() ? this->info(*def) : base::none;
      }()) {}

/**
 * The Program a player holds under `id`: one of its build (`build`, the public definitions), else the innate
 * Uplink, which every player holds and nobody's build lists. Null if neither has the id.
 */
base::Null<base::Ref<ProgramInfo>> ProgramBook::held(base::Opt<base::Array<base::Ref<sim::ProgramDef>>> build, base::Null<std::string> id) {
  if (id == base::none) return base::none;
  const auto def = build ? build->find([&](base::Ref<sim::ProgramDef> d) { return d->id == *id; }) : base::none;
  if (def) return this->info(base::toJson(*def));
  return this->uplink != base::none && this->uplink->id == *id ? this->uplink : base::none;
}

/** The info of a definition, or null if the core's validator refuses it. */
base::Null<base::Ref<ProgramInfo>> ProgramBook::info(base::Json def) {
  const auto key = base::stringify(def);
  const auto hit = this->cache.get(key);
  if (hit.has()) return *hit;
  const auto r = sim::compileProgram(def, sim::BLOCKS(), this->settings);
  base::Null<base::Ref<ProgramInfo>> out = base::none;
  if (r->program) {
    const auto prog = *r->program;
    const auto aim = prog->aims[0];
    const auto stages = prog->aims.map([&](base::Ref<sim::CastAim> a, double i) {
      return base::make<StageInfo>({.aim = *base::enumFrom<StageInfoAim>(base::str(a->kind)), .castRange = a->range, .shape = shapeOf(prog, i)});
    });
    out = base::make<ProgramInfo>({
        .def = base::castJson<base::Ref<sim::ProgramDef>>(def),
        .prog = prog,
        .id = prog->id,
        .name = prog->name,
        .kind = prog->kind,
        .aim = *base::enumFrom<ProgramInfoAim>(base::str(aim->kind)),
        .castRange = aim->range,
        .shape = stages[0]->shape,
        .stages = stages,
        .recastWindow = prog->recast != base::none ? prog->recast->p["window"].asNumber() : 0,
        .look = lookOf(prog),
        .cost = base::make<ProgramInfoCost>(
            {.integrity = prog->cost->integrity, .bandwidth = prog->cost->bandwidth, .energy = prog->cost->energy, .credits = prog->cost->credits}),
        .castSeconds = prog->castSeconds,
        .maxCharges = prog->maxCharges,
        .recall = prog->nodes.some([&](base::Ref<sim::CNode> n) { return n->block == "mob.teleport"; }),
    });
  }
  if (this->cache.size() > 400) this->cache.clear();
  this->cache.set(key, out);
  return out;
}

/** Checks a definition: the core's messages, empty if it is valid. */
base::Array<std::string> ProgramBook::errors(base::Json def) {
  return sim::compileProgram(def, sim::BLOCKS(), this->settings)->errors;
}

}  // namespace cl::client
