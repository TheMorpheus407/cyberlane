#include <string>

#include "base/test.h"
#include "sim/programs/registry.h"
#include "sim/programs/validate.h"
#include "tests/sim/programs.h"

namespace cl::sim {
namespace {

using base::Json;
using base::JsonArray;
using base::JsonObject;

Json shield() {
  return JsonObject{{"block", "def.shield"}, {"amount", 50}, {"seconds", 2}};
}

Json heal() {
  return JsonObject{{"block", "def.heal"}, {"amount", 50}};
}

Json castAction(Json action) {
  return base::toJson(active("support", {action}));
}

void rejectedAt(Json def, const std::string& path) {
  const auto result = compileProgram(def, BLOCKS(), scene()->ctx->rules->programs);
  test::ok(!result->ok, path);
  test::ok(!result->program.has(), path);
  test::equal(result->errors.length(), 1, result->errors.join("\n"));
  const auto& reason = result->errors[0];
  test::ok(reason.find(path) != std::string::npos, reason);
  test::match(reason, "enem|hostile", reason);
}

void accepted(Json def) {
  const auto result = compileProgram(def, BLOCKS(), scene()->ctx->rules->programs);
  test::ok(result->ok, result->errors.join("\n"));
  test::ok(result->program.has());
  test::equal(result->errors.length(), 0);
}

CL_TEST("A trap cannot shield the enemy that triggered it") {
  rejectedAt(castAction(JsonObject{{"block", "wld.trap"}, {"radius", 1}, {"onTrigger", JsonArray{shield()}}}),
             "root.do[0].onTrigger[0] (def.shield)");
}

CL_TEST("An enemy zone cannot heal its occupants") {
  rejectedAt(castAction(JsonObject{{"block", "wld.zone"}, {"radius", 1}, {"side", "enemy"}, {"effects", JsonArray{heal()}}}),
             "root.do[0].effects[0] (def.heal)");
}

CL_TEST("A grapple cannot shield its victim after a valid damage effect") {
  rejectedAt(castAction(JsonObject{{"block", "mob.grapple"}, {"onHit", JsonArray{HIT_50(), shield()}}}), "root.do[0].onHit[1] (def.shield)");
}

CL_TEST("A tether retains the enemy target for onHold") {
  const Json tether = JsonObject{{"block", "cc.tether"}, {"onHold", JsonArray{heal()}}};
  rejectedAt(base::toJson(targeted("support", {tether})), "root.do[0].effects[0].onHold[0] (def.heal)");
}

CL_TEST("A trap can damage its victim and shield its owner") {
  const Json self = JsonObject{{"block", "del.self"}, {"effects", JsonArray{shield()}}};
  accepted(castAction(JsonObject{{"block", "wld.trap"}, {"radius", 1}, {"onTrigger", JsonArray{self, HIT_50()}}}));
}

CL_TEST("A self delivery does not redirect the next effect on a trap victim") {
  const Json self = JsonObject{{"block", "del.self"}, {"effects", JsonArray{shield()}}};
  rejectedAt(castAction(JsonObject{{"block", "wld.trap"}, {"radius", 1}, {"onTrigger", JsonArray{self, heal()}}}),
             "root.do[0].onTrigger[1] (def.heal)");
}

CL_TEST("Zones that reach allies can heal them") {
  for (const auto* side : {"ally", "any"}) {
    accepted(castAction(JsonObject{{"block", "wld.zone"}, {"radius", 1}, {"side", side}, {"effects", JsonArray{heal()}}}));
  }
}

CL_TEST("Hit and damage triggers can shield the owner while damaging the enemy") {
  for (const auto* block : {"trg.on_attack_hit", "trg.on_damage_taken"}) {
    const Json trigger = JsonObject{{"block", block}, {"effects", JsonArray{HIT_50(), shield()}}};
    accepted(JsonObject{{"id", "support"}, {"root", JsonObject{{"block", "act.passive"}, {"trigger", trigger}}}});
  }
}

CL_TEST("Adding a stack to an enemy cannot shield the stack holder") {
  const Json stack = JsonObject{{"block", "stk.stack"}, {"key", "mark"}, {"onAdd", JsonArray{shield()}}};
  rejectedAt(base::toJson(targeted("support", {stack})), "root.do[0].effects[0].onAdd[0] (def.shield)");
}

CL_TEST("Adding a stack to the owner on an enemy hit can shield the owner") {
  const Json stack = JsonObject{{"block", "stk.stack"}, {"key", "mark"}, {"on", "self"}, {"onAdd", JsonArray{shield()}}};
  accepted(base::toJson(targeted("support", {stack})));
}

CL_TEST("Reaching a stack threshold on an enemy cannot heal that enemy") {
  const Json stack = JsonObject{{"block", "stk.stack"}, {"key", "mark"}, {"threshold", 2}, {"onThreshold", JsonArray{heal()}}};
  rejectedAt(base::toJson(targeted("support", {stack})), "root.do[0].effects[0].onThreshold[0] (def.heal)");
}

CL_TEST("Consuming stacks on an enemy cannot heal that enemy") {
  const Json stack = JsonObject{{"block", "stk.stack"}, {"key", "mark"}, {"op", "consume"}, {"onConsume", JsonArray{heal()}}};
  rejectedAt(base::toJson(targeted("support", {stack})), "root.do[0].effects[0].onConsume[0] (def.heal)");
}

}  // namespace
}  // namespace cl::sim
