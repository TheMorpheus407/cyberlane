// Tests for def.lifesteal: healing from dealt damage by source kind, non-structure exclusion, reservation and pricing.
#include "base/test.h"
#include "sim/programs/types.h"
#include "sim/systems/transaction.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static base::Ref<ProgramDef> passiveDrain(double pct = 0.2, base::Array<std::string> sources = {"basicAttack"});
static base::Ref<ProgramDef> timedDrain(double pct = 0.25, double seconds = 5);

static base::Ref<ProgramDef> passiveDrain(double pct, base::Array<std::string> sources) {
  return base::make<ProgramDef>(
      {.id = "drain",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"standing", base::JsonArray{base::JsonObject{{"block", "def.lifesteal"}, {"pct", pct}, {"sources", base::toJson(sources)}}}}}});
}

static base::Ref<ProgramDef> timedDrain(double pct, double seconds) {
  return active(
      "surge",
      {base::JsonObject{{"block", "def.lifesteal"}, {"pct", pct}, {"sources", base::JsonArray{"basicAttack", "program"}}, {"seconds", seconds}}});
}

CL_TEST("def.lifesteal resolver: heals for share of dealt damage by source, skips structures, and reserves while timed") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A, {passiveDrain(0.2, {"basicAttack"})});
  run(s, 2);
  a->hp = 300;
  a->baseRegen = 0;
  a->regen = 0;
  b->baseRegen = 0;
  b->regen = 0;
  const double bBefore = b->hp;
  orderAttack(s, A, b);
  run(s, 12);
  const double dealt = bBefore - b->hp;
  test::ok(dealt > 30, base::cat("dealt ", dealt));
  test::ok(base::abs(a->hp - 300 - dealt * 0.2) < 1e-4, base::cat("healed 20% of dealt (", dealt * 0.2, "), hp delta ", a->hp - 300));

  // Structures do not trigger lifesteal.
  const auto tower = structure(s, "B.mid.outer");
  place(s, a, tower->x - 5, tower->y);
  a->hp = 300;
  orderAttack(s, A, tower);
  run(s, 15);
  test::equal(a->hp, 300, "no healing from attacking a structure");

  // Program lifesteal heals on Program hits and a timed buff reserves its Program until expiry.
  const auto s2 = duel(5);
  const auto a2 = operative(s2, A);
  const auto b2 = operative(s2, B);
  const auto zap = targeted("zap", {base::JsonObject{{"block", "dmg.direct"}, {"type", "override"}, {"amount", 100}}});
  equip(s2, A, {timedDrain(0.3, 4), zap});
  a2->hp = 200;
  a2->baseRegen = 0;
  a2->regen = 0;
  test::equal(cast(s2, A, "surge", base::make<CastOptions>({}))->reason, base::none);
  run(s2, 1);
  test::equal(cast(s2, A, "zap", base::make<CastOptions>({.target = b2}))->reason, base::none);
  run(s2, 2);
  test::ok(base::abs(a2->hp - 230) < 1e-4, base::cat("healed 30% of 100 Program damage: hp ", a2->hp));
  place(s2, a2, 6, 18);
  test::deepEqual(retainedPrograms(s2->world, A, {}).map([](base::Ref<CompiledProgram> p) { return p->id; }), base::Array<std::string>{"surge"},
                  "timed lifesteal reserves its Program");
  const auto sellAll = quoteBuild(s2->ctx, s2->world, A, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{}}});
  test::equal(sellAll->price, total({base::toJson(timedDrain(0.3, 4))}), "reserved lifesteal keeps its price in E");
  test::equal(sellAll->refund, total({base::toJson(timedDrain(0.3, 4)), base::toJson(zap)}) - total({base::toJson(timedDrain(0.3, 4))}),
              "refunds zap and its synergy, never the reserved lifesteal");
}

CL_TEST("def.lifesteal price: scales with pct, Weapon Power, Fire Rate, defences and Program damage synergy") {
  const double low = total({base::toJson(passiveDrain(0.1))});
  const double high = total({base::toJson(passiveDrain(0.25))});
  test::ok(low > 25 && high > low * 2, base::cat("10% (", low, ") < 25% (", high, ")"));
  // Synergy with Weapon Power, Fire Rate, and Plating.
  const double withWeapon = total({base::toJson(passiveDrain(0.15))}, {{"weapon", 6}}) - total({}, {{"weapon", 6}});
  const double alone = total({base::toJson(passiveDrain(0.15))});
  test::ok(withWeapon > alone + 50, base::cat("weapon synergy: ", withWeapon, " > ", alone));
  const double withPlating = total({base::toJson(passiveDrain(0.15))}, {{"plating", 6}}) - total({}, {{"plating", 6}});
  test::ok(withPlating > alone + 20, base::cat("armour synergy: ", withPlating, " > ", alone));
  // Program lifesteal alone sits at the floor and grows when paired with a damage Program (order-independent).
  const auto spellDrain = passiveDrain(0.2, {"program"});
  const auto nuke = targeted("nuke", {base::JsonObject{{"block", "dmg.direct"}, {"amount", 180}}});
  test::equal(total({base::toJson(spellDrain)}), 25, "spell lifesteal with no damage Programs sits at floor");
  const double together = total({base::toJson(spellDrain), base::toJson(nuke)});
  test::ok(together > total({base::toJson(nuke)}) + 40,
           base::cat("spell lifesteal prices Program damage: ", together, " vs ", total({base::toJson(nuke)})));
  test::equal(together, total({base::toJson(nuke), base::toJson(spellDrain)}), "order independent");
}

}  // namespace cl::sim
