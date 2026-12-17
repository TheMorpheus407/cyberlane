// The block register. Nothing is listed as done without tests: for every implemented block the files in
// test/blocks must contain a resolver test and a price test that carry its id in their names.
#include "sim/programs/registry.h"
#include "base/host.h"
#include "base/test.h"
#include "sim/context.h"

namespace cl::sim {

static std::string HERE() {
  static thread_local const std::string value = base::repoPath("packages/sim/test");
  return value;
}

static std::string BLOCK_TESTS() {
  static thread_local const std::string value = base::readDir(HERE() + "/blocks")
                                                    .filter([](std::string f) { return base::endsWith(f, ".test.ts"); })
                                                    .map([](std::string f) { return base::readTextFile(HERE() + "/blocks/" + f); })
                                                    .join("\n");
  return value;
}

static bool hasTest(std::string id, std::string kind) {
  return base::includes(BLOCK_TESTS(), base::cat("test(\"", id, " ", kind, ": "));
}

CL_TEST("register: every implemented block has a resolver test and a price test that name it") {
  const base::Array<std::string> missing;
  for (const auto& id : BLOCKS().keys()) {
    if (!hasTest(id, "resolver")) missing.push(base::cat(id, " resolver"));
    if (!hasTest(id, "price")) missing.push(base::cat(id, " price"));
  }
  test::deepEqual(missing, base::Array<std::string>{});
}

CL_TEST("register: block ids follow the survey's axes, and every block documents its parameters with domains") {
  const base::Array<std::string> axes = {"act", "res", "rch", "del", "hit", "dmg", "cc",  "def", "st", "vis",
                                         "mob", "trg", "stk", "cd",  "cnd", "wld", "ter", "frm", "msc"};
  for (const auto& [id, spec] : BLOCKS().entries()) {
    test::equal(spec->id, id);
    test::equal(base::split(id, ".")[0], spec->axis, id);
    test::ok(axes.includes(spec->axis), base::cat(id, ": axis"));
    test::ok(spec->label.has() && base::length(*spec->label) >= 3, base::cat(id, ": plain-word label"));
    test::ok(spec->counterplay.has() && base::length(*spec->counterplay) >= 15, base::cat(id, ": structured counterplay"));
    test::ok(base::length(spec->summary) > 20, base::cat(id, ": summary"));
    test::ok(spec->status == BlockStatus::done || (spec->status == BlockStatus::partial && base::includes(spec->note.orElse(""), "Missing")),
             base::cat(id, ": a partial block says what is missing"));
    for (const auto& [name, p] : spec->params.entries()) {
      const auto label = CL_GET(p, label);
      test::ok(label.has() && base::length(*label) >= 2, base::cat(id, ".", name, ": plain-word param label"));
      test::ok(base::length(CL_GET(p, doc)) > 5, base::cat(id, ".", name, ": doc"));
      if (const auto number = p.tryAs<ParamSpecNumber>())
        test::ok(number->min <= number->max && (!number->def.has() || (*number->def >= number->min && *number->def <= number->max)),
                 base::cat(id, ".", name, ": domain"));
      if (const auto enumeration = p.tryAs<ParamSpecEnum>())
        test::ok(enumeration->values.length() > 0 && (!enumeration->def.has() || enumeration->values.includes(*enumeration->def)),
                 base::cat(id, ".", name, ": enum"));
      if (const auto set = p.tryAs<ParamSpecSet>())
        test::ok(
            set->values.length() > 0 && set->def.orElse(base::Array<std::string>{}).every([&](std::string v) { return set->values.includes(v); }),
            base::cat(id, ".", name, ": set"));
    }
    for (const auto& [name, slot] : spec->slots.entries()) {
      test::ok(slot->label.has() && base::length(*slot->label) >= 2, base::cat(id, ".", name, ": plain-word slot label"));
      test::ok(slot->accepts.length() > 0 && base::length(slot->doc) > 5, base::cat(id, ".", name, ": slot"));
    }
    // Every block has a part in the runtime and a part in the price.
    const bool runs =
        spec->resolve.has() || spec->gain.has() || spec->category == Category::root ||
        base::Array<Category>{Category::charges, Category::recast, Category::stage, Category::hit, Category::trigger, Category::cost}.includes(
            spec->category);
    const bool priced = spec->price.has() || spec->value.has() || spec->rate.has() || spec->category == Category::charges;
    test::ok(runs, base::cat(id, ": resolver"));
    test::ok(priced, base::cat(id, ": price contribution"));
  }
}

CL_TEST("register: tier 1 of the survey is complete, and the register lists the rest with its state") {
  const base::Array<std::string> tier1 = {
      "act.active", "act.passive", "act.recast", "act.charges", "del.target_enemy", "del.target_ally", "del.line",          "del.line_area",
      "del.cone",   "del.circle",  "del.nova",   "del.attack",  "del.delay",        "hit.pierce",      "trg.on_attack_hit", "dmg.direct",
      "dmg.dot",    "cc.slow",     "cc.stun",    "cc.root",     "cc.knockback",     "cc.airborne",     "def.heal",          "def.shield",
      "st.buff",    "st.debuff",   "mob.dash",   "mob.blink",   "mob.leap",         "mob.haste",       "wld.zone",          "stk.stack",
  };
  const auto reg = blockRegister();
  const auto state = [&](std::string id) -> base::Opt<std::string> {
    const auto r = reg.find([&](base::Ref<RegisterEntry> r) { return r->id == id; });
    if (r) return base::str(r->state);
    return base::none;
  };
  for (const auto& id : tier1) test::equal(state(id), "done", id);
  // Done beyond tier 1: channels, the Uplink's teleport, and the returning shot that the catch source needs.
  test::equal(state("act.channel"), "done");
  test::equal(state("mob.teleport"), "partial");
  test::equal(state("hit.return"), "done");
  test::equal(base::Set<std::string>::from(reg.map([](base::Ref<RegisterEntry> r) { return r->id; })).size(), reg.length(), "no id twice");
  const base::Record<double> counts;
  for (const auto& r : reg) counts.set(base::str(r->state), counts.get(base::str(r->state)).orElse(0) + 1);
  test::ok(counts.get("done").orElse(base::NaN) >= 54, base::stringify(counts));
  for (const auto& r : reg)
    if (r->state == RegisterState::planned || r->state == RegisterState::partial)
      test::ok(base::length(r->note) > 5, base::cat(r->id, ": says what is missing"));
}

CL_TEST("register: the recharge sources cover every source the spec names, each with the five target classes where they apply") {
  const auto sources = BLOCKS().keys().filter([](std::string id) { return base::startsWith(id, "rch."); }).sort();
  test::deepEqual(sources, base::Array<std::string>{"rch.catch", "rch.cover", "rch.damage_taken", "rch.distance", "rch.hit", "rch.last_hit",
                                                    "rch.still", "rch.takedown", "rch.time"});
  for (const auto& id : base::Array<std::string>{"rch.hit", "rch.last_hit", "rch.damage_taken"}) {
    const auto p = BLOCKS()[id]->params["classes"];
    test::ok(CL_GET(p, kind) == ParamSpecTag::set);
    const auto pSet = p.as<ParamSpecSet>();
    test::deepEqual(pSet->values, base::Array<std::string>{"enemyOperative", "enemyDrone", "ownDrone", "neutral", "summon"});
    for (const auto& cls : pSet->values) {
      const std::string prefix = id == "rch.hit" ? "avail.hit" : id == "rch.last_hit" ? "avail.lastHit" : "avail.damageTaken";
      test::ok(DEFAULT_PRICING()->coefficients.get(base::cat(prefix, ".", cls)), base::cat(prefix, ".", cls, " has a coefficient"));
    }
  }
}

}  // namespace cl::sim
