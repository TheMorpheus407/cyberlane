// A helpful effect must have a possible recipient in its own delivery.
#include "base/test.h"
#include "sim/programs/registry.h"
#include "sim/programs/validate.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static base::Json shieldEffect() {
  return base::JsonObject{{"block", "def.shield"}, {"amount", 50}, {"seconds", 2}};
}

static base::Json healEffect() {
  return base::JsonObject{{"block", "def.heal"}, {"amount", 50}};
}

static void expectUnreachable(base::Ref<ProgramDef> def, const std::string& effect, const std::string& delivery) {
  const auto result = compileProgram(base::toJson(def), BLOCKS(), scene()->ctx->rules->programs);
  test::ok(!result->ok && !result->program, def->id + " should be rejected");
  for (const auto& reason : result->errors) {
    if (reason.find(def->id) != std::string::npos && reason.find(effect) != std::string::npos && reason.find(delivery) != std::string::npos) return;
  }
  test::ok(false, "Expected one reason naming " + def->id + ", " + effect + " and " + delivery + ", got " + result->errors.join(" | "));
}

CL_TEST("validate: an enemy target cannot receive a shield or a heal, even alongside damage") {
  expectUnreachable(targeted("ward", {shieldEffect()}), "def.shield", "del.target_enemy");
  expectUnreachable(targeted("pulse", {HIT_50(), healEffect()}), "def.heal", "del.target_enemy");
  compiled(base::toJson(targeted("strike", {HIT_50()})));
}

CL_TEST("validate: a shield can reach an ally or the owner, including after an enemy hit") {
  const base::Json ally = base::JsonObject{{"block", "del.target_ally"}, {"range", 10}, {"effects", base::JsonArray{shieldEffect()}}};
  const base::Json self = base::JsonObject{{"block", "del.self"}, {"effects", base::JsonArray{shieldEffect()}}};
  compiled(base::toJson(active("ward", {ally})));
  compiled(base::toJson(active("ward", {self})));
  compiled(base::toJson(targeted("guard", {HIT_50(), self})));
  compiled(base::toJson(active("mend", {healEffect()})));
}

CL_TEST("validate: a nova defaults to enemies and can opt into reaching allies") {
  const base::JsonObject nova{{"block", "del.nova"}, {"radius", 3}, {"effects", base::JsonArray{healEffect()}}};
  expectUnreachable(active("pulse", {nova}), "def.heal", "del.nova");
  nova.set("side", "ally");
  compiled(base::toJson(active("pulse", {nova})));
  nova.set("side", "any");
  nova.set("effects", base::JsonArray{HIT_50(), healEffect()});
  compiled(base::toJson(active("pulse", {nova})));
}

CL_TEST("validate: an explicitly enemy-only projectile cannot shield the unit it hits") {
  const base::JsonObject line{{"block", "del.line"}, {"range", 12},     {"width", 1},
                              {"speed", 30},         {"side", "enemy"}, {"onHit", base::JsonArray{shieldEffect()}}};
  expectUnreachable(active("bolt", {line}), "def.shield", "del.line");
  line.set("side", "ally");
  compiled(base::toJson(active("bolt", {line})));
}

}  // namespace cl::sim
