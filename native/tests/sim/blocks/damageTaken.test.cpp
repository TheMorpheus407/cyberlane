// Tests for trg.on_damage_taken: reactive retaliation on the attacker, anti-loop reflect source, and pricing.
#include "base/test.h"
#include "sim/programs/types.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static base::Ref<ProgramDef> thorns(double flat = 20, double plating = 0.25, base::Array<std::string> sources = {"basicAttack"});

static base::Ref<ProgramDef> thorns(double flat, double plating, base::Array<std::string> sources) {
  return base::make<ProgramDef>({
      .id = "thorns",
      .root =
          base::JsonObject{
              {"block", "act.passive"},
              {"trigger",
               base::JsonObject{
                   {"block", "trg.on_damage_taken"},
                   {"sources", base::toJson(sources)},
                   {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                   {"effects", base::JsonArray{base::JsonObject{
                                   {"block", "dmg.direct"},
                                   {"type", "override"},
                                   {"amount", base::JsonObject{{"flat", flat}, {"plating", plating}}},
                               }}},
               }},
          },
  });
}

CL_TEST("trg.on_damage_taken resolver: hits the attacker back with reflect damage and never loops between two thorns") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  // Both Operatives wear Thorns: B's hit triggers A's Thorns, which deals sourceKind "reflect" and must NOT re-trigger B's Thorns.
  equip(s, A, {thorns(20, 0.5, {"basicAttack", "program", "daemon"})});
  equip(s, B, {thorns(20, 0.5, {"basicAttack", "program", "daemon"})});
  a->baseRegen = 0;
  a->regen = 0;
  b->baseRegen = 0;
  b->regen = 0;
  const double a0 = a->hp;
  const double b0 = b->hp;
  orderAttack(s, B, a);
  run(s, 15);
  // A has 20 plating -> thorns deals 20 + 0.5*20 = 30 Override back to B.
  const double bLost = b0 - b->hp;
  const double aLost = a0 - a->hp;
  test::ok(base::abs(bLost - 30) < 1e-4, base::cat("attacker took exactly one thorns hit of 30, got ", bLost));
  // A took only B's single basic attack (50 * 100/120 = 41.667), no second reflect bounce from B's Thorns.
  test::ok(base::abs(aLost - (50 * 100) / 120.0) < 1e-3, base::cat("defender took only basic attack (", aLost, "), no reflect loop"));
}

CL_TEST("trg.on_damage_taken price: grows with reflected damage, sources and Plating scaling") {
  const double low = total({base::toJson(thorns(10, 0, {"basicAttack"}))});
  const double high = total({base::toJson(thorns(30, 0, {"basicAttack"}))});
  const double moreSources = total({base::toJson(thorns(10, 0, {"basicAttack", "program", "drone"}))});
  test::ok(low > 25 && high > low * 2, base::cat("more damage costs more: ", low, " vs ", high));
  test::ok(moreSources > low * 1.5, base::cat("more incoming sources costs more: ", moreSources, " vs ", low));
  const auto scaled = thorns(10, 0.4, {"basicAttack"});
  const double cross = total({base::toJson(scaled)}, {{"plating", 6}}) - total({}, {{"plating", 6}}) - total({base::toJson(scaled)});
  test::ok(cross > 40, base::cat("Plating scaling creates a positive cross term: ", cross));
}

}  // namespace cl::sim
