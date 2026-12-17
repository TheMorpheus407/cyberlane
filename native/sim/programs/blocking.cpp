// What a Program-built field object stops (blocking is an effect one buys).
// Two properties, movement and projectiles, each with the same three states; a Wall or an Enclosure carries
// both, a projectile barrier is the fixed case (nothing, enemy), every other object stops nothing.
#include "sim/programs/blocking.h"

#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"

namespace cl::sim {

base::Array<Stops> STOPS_VALUES() {
  static thread_local const base::Array<Stops> value = {Stops::none, Stops::all, Stops::enemy};
  return value;
}

ParamSpec STOPS_MOVE_PARAM() {
  static thread_local const ParamSpec value = base::make<ParamSpecEnum>({
      .kind = ParamSpecTag::enum_,
      .values = STOPS_VALUES().map([](Stops v) { return base::str(v); }),
      .def = std::string("all"),
      .doc = "Whose walking, dashes and pushes it stops: nobody's, everyone's (the owner's team included), or only the enemy team's.",
  });
  return value;
}

ParamSpec STOPS_SHOTS_PARAM() {
  static thread_local const ParamSpec value = base::make<ParamSpecEnum>({
      .kind = ParamSpecTag::enum_,
      .values = STOPS_VALUES().map([](Stops v) { return base::str(v); }),
      .def = std::string("none"),
      .doc = "Whose Program projectiles it stops (line, homing and returning shots; basic attacks are targeted and pass): nobody's, everyone's, or "
             "only the enemy team's.",
  });
  return value;
}

/** True when an object with this state stops something that belongs to `team`. */
bool stopsTeam(base::Opt<Stops> state, double objectTeam, double team) {
  if (state == base::none || *state == Stops::none) return false;
  return *state == Stops::all || team != objectTeam;
}

void checkStopsSomething(base::Ref<CNode> n, base::Fn<void(std::string message)> err) {
  if (n->p.get("stopsMove").orElse(base::Json{}) == "none" && n->p.get("stopsShots").orElse(base::Json{}) == "none") {
    err("stopsMove and stopsShots are both none: an object that stops nothing does nothing; choose all or enemy for one of them");
  }
}

/**
 * Price multiplier of the two properties together, relative to the object that stops everyone's movement and
 * no projectile (the Wall before the ruling, factor 1). The parts add: each is paid for on its own, and the
 * pair (enemy, enemy) carries a factor on top.
 */
double stopsFactor(base::Ref<Pricer> pr, base::Ref<CNode> n) {
  const base::Json move = n->p.get("stopsMove").orElse(base::Json{});
  const base::Json shots = n->p.get("stopsShots").orElse(base::Json{});
  const double m = move == "all" ? 1 : move == "enemy" ? pr->k("stopsMoveEnemy") : 0;
  const double s = shots == "all" ? pr->k("stopsShotsAll") : shots == "enemy" ? pr->k("stopsShotsEnemy") : 0;
  // Stopping only the enemy twice is more than its parts: whoever is held behind such an object can neither
  // leave nor shoot back, while the owner's team does both (measured on the Enclosure, balance round 3).
  const double both = move == "enemy" && shots == "enemy" ? pr->k("stopsBothEnemy") : 1;
  return (m + s) * both;
}

}  // namespace cl::sim
