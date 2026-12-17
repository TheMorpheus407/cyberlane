// Activation blocks: how a Program is set off (act.*) and what a use costs at run time (res.cost).
// The runtime (programs/runtime.ts) drives roots itself, so these blocks have no resolver of their own; they
// define parameters, structure and price.
#include "sim/programs/blocks/act.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/types.h"

namespace cl::sim {

static base::Ref<SlotSpec> CHARGES_SLOT();
static base::Ref<SlotSpec> COST_SLOT();
static base::Array<Category> CAST_KIDS();
static void checkSustained(base::Array<base::Ref<CNode>> nodes, base::Ref<CNode> n, std::string slot, base::Fn<void(std::string)> err);

static base::Ref<SlotSpec> CHARGES_SLOT() {
  static thread_local const auto value = base::make<SlotSpec>({.accepts = {Category::charges},
                                                               .many = false,
                                                               .required = true,
                                                               .target = SlotSpecTarget::none,
                                                               .doc = "act.charges: how many uses the Program holds and what restores them"});
  return value;
}

static base::Ref<SlotSpec> COST_SLOT() {
  static thread_local const auto value = base::make<SlotSpec>(
      {.accepts = {Category::cost}, .many = false, .target = SlotSpecTarget::none, .doc = "res.cost: what one use costs at run time"});
  return value;
}

static base::Array<Category> CAST_KIDS() {
  static thread_local const base::Array<Category> value = {Category::delivery, Category::action, Category::effect, Category::condition};
  return value;
}

base::Ref<BlockSpec> actActive() {
  static thread_local const auto value = base::make<BlockSpec>({
      .id = "act.active",
      .axis = "act",
      .tier = 1,
      .category = Category::root,
      .status = BlockStatus::done,
      .summary = "Manual cast. Spends one charge and the runtime cost; after the wind-up its children run.",
      .note = "During the wind-up the Operative neither moves nor attacks. A stun, a knock-up or a push interrupts it; charge and cost stay spent.",
      .params =
          {
              {"castTime", seconds(0, 3, "Wind-up between the command and the effect. The aim is fixed when the wind-up starts.", 0)},
          },
      .slots =
          {
              {"charges", CHARGES_SLOT()},
              {"cost", COST_SLOT()},
              {"recast", base::make<SlotSpec>({.accepts = {Category::recast},
                                               .many = false,
                                               .target = SlotSpecTarget::none,
                                               .doc = "act.recast: further casts inside a window"})},
              {"do", base::make<SlotSpec>(
                         {.accepts = CAST_KIDS(), .many = true, .required = true, .target = SlotSpecTarget::none, .doc = "what the cast does"})},
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const auto cast = n->p["castTime"].asNumber();
            const auto windup = 1 / (1 + pr->k("castWindupShare") * cast);
            const auto e = base::make<PriceEnv>(*scale(env, windup));
            e->siege = env->siege;
            e->cast = cast;
            const auto castPrice = pr->slot(n, "do", e);
            return castPrice + pr->slot(n, "recast", e);
          },
      .rootKind = ProgramKind::active,
  });
  return value;
}

/** Blocks below the always-on part must be able to last without an end. */
static void checkSustained(base::Array<base::Ref<CNode>> nodes, base::Ref<CNode> n, std::string slot, base::Fn<void(std::string)> err) {
  base::Fn<void(double)> visit;
  visit = [&](double k) {
    const auto c = nodes[k];
    if (!c->spec->sustainable.orElse(false)) {
      err(base::cat(c->block, " cannot be always on: \"", slot,
                    "\" takes del.self with st.buff, st.debuff, def.lifesteal, cc.slow or mob.haste, and wld.zone"));
      return;
    }
    // A zone is the end of the always-on part: what it does to the units inside is ordinary and finite.
    if (c->block == "wld.zone") return;
    for (const auto& name : c->kids.keys())
      for (const auto& g : c->kids[name]) visit(g);
  };
  for (const auto& k : n->kids.get(slot).orElse(base::Array<double>{})) visit(k);
}

base::Ref<BlockSpec> actPassive() {
  static thread_local const auto value = base::make<BlockSpec>({
      .id = "act.passive",
      .axis = "act",
      .tier = 1,
      .category = Category::root,
      .status = BlockStatus::done,
      .summary = "Daemon: no input. Either always on (`standing`), or fired by a trigger, or both.",
      .note = "A triggered Daemon may carry charges and costs; it then fires only while it has a charge (an internal cooldown).",
      .params = {},
      .slots =
          {
              {"trigger",
               base::make<SlotSpec>(
                   {.accepts = {Category::trigger}, .many = false, .target = SlotSpecTarget::none, .doc = "trg.*: the event that fires it"})},
              {"standing", base::make<SlotSpec>({.accepts = {Category::delivery, Category::effect, Category::action},
                                                 .many = true,
                                                 .target = SlotSpecTarget::none,
                                                 .doc = "what is always on while the owner lives"})},
              {"charges", base::make<SlotSpec>({.accepts = {Category::charges},
                                                .many = false,
                                                .target = SlotSpecTarget::none,
                                                .doc = "act.charges: optional limit on how often the trigger fires"})},
              {"cost", COST_SLOT()},
          },
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> nodes, base::Fn<void(std::string)> err) {
            if (n->kids["trigger"].length() == 0 && n->kids["standing"].length() == 0) err("a passive needs a \"trigger\" or something \"standing\"");
            if (n->kids["trigger"].length() > 0 && nodes[n->kids["trigger"][0]]->block == "trg.low_health" && n->kids["charges"].length() == 0) {
              err("trg.low_health requires act.charges (an internal cooldown)");
            }
            checkSustained(nodes, n, "standing", err);
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            pr->sustained = true;
            pr->holding = true;
            pr->slot(n, "standing", env);
            pr->sustained = false;
            pr->holding = false;
            return pr->slot(n, "trigger", env);
          },
      .rootKind = ProgramKind::passive,
  });
  return value;
}

base::Ref<BlockSpec> actChannel() {
  static thread_local const auto value = base::make<BlockSpec>({
      .id = "act.channel",
      .axis = "act",
      .tier = 2,
      .category = Category::root,
      .status = BlockStatus::done,
      .summary = "Sustained cast: the Operative stands still for the duration. Children run at the start, on an interval and at the end.",
      .note = "Interrupted by stun, knock-up, push or pull, by the owner's own move, attack, stop or cancel command, and by damage if "
              "`breaksOnDamage`. An interrupted channel does not run `onComplete`.",
      .params =
          {
              {"seconds", seconds(0.5, 10, "Length of the channel.")},
              {"interval", seconds(0.25, 5, "Time between two runs of `onTick`.", 1)},
              {"breaksOnDamage", base::make<ParamSpecBool>({.def = false, .doc = "Any damage to the owner ends the channel."})},
          },
      .slots =
          {
              {"charges", CHARGES_SLOT()},
              {"cost", COST_SLOT()},
              {"onStart",
               base::make<SlotSpec>({.accepts = CAST_KIDS(), .many = true, .target = SlotSpecTarget::none, .doc = "runs when the channel starts"})},
              {"onTick",
               base::make<SlotSpec>(
                   {.accepts = CAST_KIDS(), .many = true, .target = SlotSpecTarget::none, .doc = "runs every interval while the channel lasts"})},
              {"onComplete",
               base::make<SlotSpec>(
                   {.accepts = CAST_KIDS(), .many = true, .target = SlotSpecTarget::none, .doc = "runs if the channel reaches its end"})},
          },
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string)> err) {
            if (n->kids["onStart"].length() + n->kids["onTick"].length() + n->kids["onComplete"].length() == 0)
              err("a channel needs something in onStart, onTick or onComplete");
          },
      .multiplicity =
          [=](base::Ref<CNode> n, std::string slot, base::Array<base::Ref<CNode>> /*nodes*/) {
            return slot == "onTick" ? base::ceil(n->p["seconds"].asNumber() / n->p["interval"].asNumber()) : 1;
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const auto secs = n->p["seconds"].asNumber();
            // Standing still and being interruptible is the drawback of a channel; it lowers everything the channel does.
            double f = 1 - base::min(pr->k("channelCap"), pr->k("channelPerSecond") * secs);
            if (n->p["breaksOnDamage"].truthy()) f -= pr->k("channelBreaks");
            const auto scaled = scale(env, f);
            const auto ticks = base::floor(secs / n->p["interval"].asNumber());
            // onStart executes immediately before any channel commitment or cancellation, so it receives no channel discount.
            const auto startEnv = base::make<PriceEnv>(*env);
            startEnv->cast = 0;
            const auto start = pr->slot(n, "onStart", startEnv);
            const auto tickEnv = base::make<PriceEnv>(*scale(scaled, ticks));
            tickEnv->cast = 0;
            const auto tick = pr->slot(n, "onTick", tickEnv);
            // The end of a channel is announced by the whole channel.
            const auto doneEnv = base::make<PriceEnv>(*scaled);
            doneEnv->cast = secs;
            const auto done = pr->slot(n, "onComplete", doneEnv);
            return start + tick + done;
          },
      .rootKind = ProgramKind::channel,
  });
  return value;
}

base::Ref<BlockSpec> actToggle() {
  static thread_local const auto value = base::make<BlockSpec>({
      .id = "act.toggle",
      .axis = "act",
      .tier = 2,
      .category = Category::root,
      .status = BlockStatus::done,
      .summary = "On/off state. Switching on spends a charge and the cost; while on, `while` is in effect and the upkeep is paid every second.",
      .note = "Switches off by a second cast, when the upkeep cannot be paid, and on death. Programs with the same `group` are exclusive: switching "
              "one on switches the others off.",
      .params =
          {
              {"group", base::make<ParamSpecKey>({.def = "none", .doc = "Exclusive group; \"none\" for no group."})},
          },
      .slots =
          {
              {"charges", CHARGES_SLOT()},
              {"cost", COST_SLOT()},
              {"upkeep", base::make<SlotSpec>(
                             {.accepts = {Category::cost}, .many = false, .target = SlotSpecTarget::none, .doc = "res.cost per second while on"})},
              {"while", base::make<SlotSpec>({.accepts = {Category::delivery, Category::effect, Category::action},
                                              .many = true,
                                              .required = true,
                                              .target = SlotSpecTarget::none,
                                              .doc = "what is in effect while on"})},
          },
      .check = [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> nodes,
                   base::Fn<void(std::string)> err) { checkSustained(nodes, n, "while", err); },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            // A toggle is on for part of the time. Stat bonuses it holds are priced like always-on ones: a script
            // switches it on exactly when the stat matters.
            const auto up = pr->k("toggleUptime");
            pr->sustained = true;
            pr->holding = true;
            pr->slot(n, "while", scale(env, up));
            pr->sustained = false;
            pr->holding = false;
            return pr->k("toggleRearmBase") * (pr->g / (pr->g + 2));
          },
      .rootKind = ProgramKind::toggle,
  });
  return value;
}

base::Ref<BlockSpec> actCharges() {
  static thread_local const auto value = base::make<BlockSpec>({
      .id = "act.charges",
      .axis = "act",
      .tier = 1,
      .category = Category::charges,
      .status = BlockStatus::done,
      .summary = "Stored uses. Up to `max` charges; every source adds to one shared progress toward the next charge.",
      .note = "A newly bought Program starts empty. Charge state survives a rebuild only under the same id with an unchanged charges block.",
      .params =
          {
              {"max",
               base::make<ParamSpecNumber>({.min = 1, .max = 10, .def = 1, .integer = true, .unit = "", .doc = "Largest number of charges held."})},
          },
      .slots =
          {
              {"sources", base::make<SlotSpec>({.accepts = {Category::source},
                                                .many = true,
                                                .required = true,
                                                .target = SlotSpecTarget::none,
                                                .doc = "rch.*: what restores charges"})},
          },
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> nodes, base::Fn<void(std::string)> err) {
            const auto kids = n->kids["sources"];
            if (kids.length() > 0 && kids.every([&](double k) { return nodes[k]->spec->feedback.orElse(false) == true; })) {
              err("a Program that recharges only by catching its own shot never gets its first charge; add another source");
            }
          },
  });
  return value;
}

base::Ref<BlockSpec> actRecast() {
  static thread_local const auto value = base::make<BlockSpec>({
      .id = "act.recast",
      .axis = "act",
      .tier = 1,
      .category = Category::recast,
      .status = BlockStatus::done,
      .summary = "Multi-cast: after the first cast, each stage can be cast once inside the window without a charge or cost.",
      .params =
          {
              {"window", seconds(0.5, 15, "Time after a cast within which the next stage may be cast.")},
          },
      .slots =
          {
              {"stages", base::make<SlotSpec>({.accepts = {Category::stage},
                                               .many = true,
                                               .required = true,
                                               .target = SlotSpecTarget::none,
                                               .doc = "act.stage: one per further cast, in order"})},
          },
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string)> err) {
            if (n->kids["stages"].length() > 4) err("at most 4 further casts");
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const auto w = n->p["window"].asNumber();
            const auto flex = 1 + (0.08 * (w - 2)) / (w + 4);
            return pr->slot(n, "stages", scale(env, flex));
          },
  });
  return value;
}

base::Ref<BlockSpec> actStage() {
  static thread_local const auto value = base::make<BlockSpec>({
      .id = "act.stage",
      .axis = "act",
      .tier = 1,
      .category = Category::stage,
      .status = BlockStatus::done,
      .summary = "One further cast of act.recast. Part of that block; not in the survey as an id of its own.",
      .params = {},
      .slots =
          {
              {"do", base::make<SlotSpec>(
                         {.accepts = CAST_KIDS(), .many = true, .required = true, .target = SlotSpecTarget::none, .doc = "what this cast does"})},
          },
      .price = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) { return pr->slot(n, "do", env); },
  });
  return value;
}

base::Ref<BlockSpec> resCost() {
  static thread_local const auto value = base::make<BlockSpec>({
      .id = "res.cost",
      .axis = "res",
      .tier = 1,
      .category = Category::cost,
      .status = BlockStatus::done,
      .summary = "Runtime cost of one use in Integrity, Bandwidth, Energy and Credits (res.health_cost is the Integrity part).",
      .note = "Integrity paid as a cost is not damage: shields do not take it and it cannot kill (the cast is refused if it would). Credits per use "
              "are taken from the owner's Credits; a use is refused without them (reason noCredits), and the owner is told privately. Credits are "
              "only spent this way, never created. Credits cannot be an upkeep.",
      .params =
          {
              {"integrity", base::make<ParamSpecNumber>({.min = 0, .max = 2000, .def = 0, .unit = "Integrity", .doc = "Integrity paid per use."})},
              {"bandwidth", base::make<ParamSpecNumber>({.min = 0, .max = 1000, .def = 0, .unit = "Bandwidth", .doc = "Bandwidth paid per use."})},
              {"energy", base::make<ParamSpecNumber>({.min = 0, .max = 500, .def = 0, .unit = "Energy", .doc = "Energy paid per use."})},
              {"credits",
               base::make<ParamSpecNumber>({.min = 0, .max = 2000, .def = 0, .integer = true, .unit = "Credits", .doc = "Credits paid per use."})},
          },
      .slots = {},
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string)> err) {
            if (n->slot == "upkeep" && n->p["credits"].asNumber() > 0) err("Credits cannot be an upkeep: they are paid per use");
          },
      // The discount one use earns, in value units. The price function caps the total (price.ts).
      .value =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) {
            return (n->p["integrity"].asNumber() * pr->k("integrityCostValue") + n->p["bandwidth"].asNumber() * pr->k("bandwidthValue") +
                    n->p["energy"].asNumber() * pr->k("energyValue"));
          },
  });
  return value;
}

}  // namespace cl::sim
