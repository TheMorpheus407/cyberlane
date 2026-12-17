// Wave 7 Terrain & World Object blocks: wld.wall, wld.enclosure, wld.pickup, wld.smoke, ter.brush.
// Temporary walls stop what their two blocking properties say (programs/blocking.ts) without mutating the static
// nav grid; smoke and brush integrate directly with server-side fog in systems/vision.ts.
#include "sim/programs/blocks/terrain.h"
#include "sim/math/trig.h"
#include "sim/programs/api.h"
#include "sim/programs/blocking.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/programs/zones.h"
#include "sim/types.h"

namespace cl::sim {

base::Ref<BlockSpec> wldWall() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "wld.wall",
      .axis = "wld",
      .tier = 2,
      .category = Category::action,
      .status = BlockStatus::done,
      .summary = "Raises a temporary wall across the cast aim for `seconds`. What it stops is bought: movement and projectiles, each for nobody, "
                 "everyone or only the enemy team.",
      .note = "Counterplay: leaps, blinks, portals and mob.terrain_pass cross the wall; areas, novas and cones reach over it; when `integrity` > 0 "
              "enemies can break segments with basic attacks, and stopped projectiles wear the segment they hit.",
      .params =
          {
              {"range", metres(2, 16, "Cast range to the centre of the wall.", 9)},
              {"width", metres(2, 8, "Total span of the wall perpendicular to the aim.", 4)},
              {"seconds", seconds(1.5, 8, "Duration of the wall.", 4)},
              {"integrity", base::make<ParamSpecNumber>({.min = 0,
                                                         .max = 1000,
                                                         .def = 0,
                                                         .unit = "Integrity",
                                                         .doc = "0 = indestructible for lifetime; above 0 each pillar can be destroyed."})},
              {"stopsMove", STOPS_MOVE_PARAM()},
              {"stopsShots", STOPS_SHOTS_PARAM()},
          },
      .slots = {},
      .check = [](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string)> err) { checkStopsSomething(n, err); },
      .multiplicity = [](base::Ref<CNode> n, std::string /*slot*/,
                         base::Array<base::Ref<CNode>> /*nodes*/) { return base::max(3, base::ceil(n->p["width"].asNumber() / 1.1)); },
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            if (!claimSingleSpawn(rt, x, n, c)) return;
            const auto [px, py] = aimPoint(n, c, n->p["range"].asNumber());
            const double width = n->p["width"].asNumber();
            const double ticks = ticksOf(rt, n->p["seconds"].asNumber());
            const double hp = n->p["integrity"].asNumber();
            const double perpX = -c->dy;
            const double perpY = c->dx;
            const double count = base::max(3, base::ceil(width / 1.1));
            enforceZoneCap(rt, x->seat, x->prog->id, n->idx, 0);
            const double pillarR = 0.65;
            for (double i = 0; i < count; i++) {
              const double t = count == 1 ? 0 : (i / (count - 1) - 0.5) * width;
              const auto k = childCtx(c);
              k->x = px + perpX * t;
              k->y = py + perpY * t;
              spawnZone(rt, x, n, k,
                        base::make<ZoneOptions>({.mode = ZoneOptionsMode::wall,
                                                 .radius = pillarR,
                                                 .ticks = ticks,
                                                 .first = 0,
                                                 .interval = 0,
                                                 .followId = 0,
                                                 .revealRange = 0,
                                                 .hp = hp,
                                                 .stopsMove = base::enumFrom<Stops>(n->p["stopsMove"].asString()),
                                                 .stopsShots = base::enumFrom<Stops>(n->p["stopsShots"].asString())}));
            }
          },
      .value =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) {
            const double width = n->p["width"].asNumber();
            const double secs = n->p["seconds"].asNumber();
            const double hp = n->p["integrity"].asNumber();
            const double durable = hp > 0 ? 0.62 + 0.28 * (hp / (hp + 300)) : 1;
            return pr->k("wallPerSecond") * secs * (width / 4) * reach(pr, n->p["range"].asNumber()) * durable * stopsFactor(pr, n);
          },
      .aim = AimKind::point,
  });
  return value;
}

base::Ref<BlockSpec> wldEnclosure() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "wld.enclosure",
      .axis = "wld",
      .tier = 2,
      .category = Category::action,
      .status = BlockStatus::done,
      .summary = "Raises a circular ring of temporary walls around the target point. What the ring stops is bought: movement and projectiles, each "
                 "for nobody, everyone or only the enemy team.",
      .note = "Counterplay: leaps, blinks, portals and mob.terrain_pass escape the ring; areas, novas and cones reach over it; when `integrity` > 0 "
              "enemies can break a pillar to walk out, and stopped projectiles wear the pillar they hit.",
      .params =
          {
              {"range", metres(0, 14, "Cast range to the centre of the ring.", 8)},
              {"radius", metres(2.5, 6, "Interior radius of the ring.", 3.5)},
              {"seconds", seconds(1.5, 6, "Duration of the enclosure.", 3.5)},
              {"integrity",
               base::make<ParamSpecNumber>(
                   {.min = 0, .max = 1000, .def = 0, .unit = "Integrity", .doc = "0 = indestructible; above 0 pillars can be attacked and broken."})},
              {"stopsMove", STOPS_MOVE_PARAM()},
              {"stopsShots", STOPS_SHOTS_PARAM()},
          },
      .slots = {},
      .check = [](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string)> err) { checkStopsSomething(n, err); },
      .multiplicity = [](base::Ref<CNode> /*n*/, std::string /*slot*/, base::Array<base::Ref<CNode>> /*nodes*/) { return 10; },
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            if (!claimSingleSpawn(rt, x, n, c)) return;
            const auto [px, py] = aimPoint(n, c, n->p["range"].asNumber());
            const double radius = n->p["radius"].asNumber();
            const double ticks = ticksOf(rt, n->p["seconds"].asNumber());
            const double hp = n->p["integrity"].asNumber();
            const double count = 10;
            enforceZoneCap(rt, x->seat, x->prog->id, n->idx, 0);
            const double pillarR = base::max(0.55, (radius * 3.14159265) / count);
            for (double i = 0; i < count; i++) {
              const double ang = i * 36;
              const auto k = childCtx(c);
              k->x = px + cosDeg(ang) * radius;
              k->y = py + sinDeg(ang) * radius;
              spawnZone(rt, x, n, k,
                        base::make<ZoneOptions>({.mode = ZoneOptionsMode::wall,
                                                 .radius = pillarR,
                                                 .ticks = ticks,
                                                 .first = 0,
                                                 .interval = 0,
                                                 .followId = 0,
                                                 .revealRange = 0,
                                                 .hp = hp,
                                                 .stopsMove = base::enumFrom<Stops>(n->p["stopsMove"].asString()),
                                                 .stopsShots = base::enumFrom<Stops>(n->p["stopsShots"].asString())}));
            }
          },
      .value =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) {
            const double radius = n->p["radius"].asNumber();
            const double secs = n->p["seconds"].asNumber();
            const double hp = n->p["integrity"].asNumber();
            const double durable = hp > 0 ? 0.62 + 0.28 * (hp / (hp + 300)) : 1;
            return pr->k("enclosurePerSecond") * secs * (0.7 + 0.3 * (radius / 3.5)) * reach(pr, base::max(4, n->p["range"].asNumber())) * durable *
                   stopsFactor(pr, n);
          },
      .aim = AimKind::point,
  });
  return value;
}

base::Ref<BlockSpec> wldPickup() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "wld.pickup",
      .axis = "wld",
      .tier = 2,
      .category = Category::action,
      .status = BlockStatus::done,
      .summary = "Drops a ground pickup orb; the first matching Operative to step onto it consumes it and triggers `onPickup`.",
      .note = "Counterplay: visible to enemies who can zone the pickup point or contest `who: any` pickups.",
      .params =
          {
              {"range", metres(0, 14, "Placement range from the caster.", 6)},
              {"radius", metres(0.8, 2.5, "Collection radius.", 1.2)},
              {"seconds", seconds(3, 30, "Lifetime before the pickup vanishes.", 10)},
              {"who",
               base::make<ParamSpecEnum>({.values = {"self", "ally", "any"}, .def = "ally", .doc = "Which Operatives may collect the pickup."})},
          },
      .slots =
          {
              {"onPickup", unitSlot("what happens to the Operative that collects the pickup", true)},
          },
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            if (!claimSingleSpawn(rt, x, n, c)) return;
            enforceZoneCap(rt, x->seat, x->prog->id, n->idx, 2);
            const auto [px, py] = aimPoint(n, c, n->p["range"].asNumber());
            const base::Ref<FxCtx> k = childCtx(c);
            k->x = px;
            k->y = py;
            spawnZone(rt, x, n, k,
                      base::make<ZoneOptions>({
                          .mode = ZoneOptionsMode::pickup,
                          .radius = n->p["radius"].asNumber(),
                          .ticks = ticksOf(rt, n->p["seconds"].asNumber()),
                          .first = 3,
                          .interval = 1,
                          .followId = 0,
                          .revealRange = 0,
                          .pickupWho = base::enumFrom<ZoneOptionsPickupWho>(n->p["who"].asString()),
                      }));
          },
      .price =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const std::string who = n->p["who"].asString();
            // A pickup can be dropped at the owner's own feet and collected after 3 ticks (0.1 s), so it never heavily
            // discounts self-heals or self-buffs; longer range, larger radius, and longer lifetime add value monotonically.
            const double factor = who == "any" ? 0.85 : who == "ally" ? 1.0 : 0.94;
            const double rangeScale = 1 + 0.18 * (n->p["range"].asNumber() / 14);
            const double radScale = 0.96 + 0.06 * (n->p["radius"].asNumber() / 1.2);
            const double durScale = 0.95 + 0.08 * (n->p["seconds"].asNumber() / (n->p["seconds"].asNumber() + 6));
            return pr->slot(n, "onPickup", scale(env, factor * rangeScale * radScale * durScale));
          },
      .aim = AimKind::point,
  });
  return value;
}

base::Ref<BlockSpec> wldSmoke() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "wld.smoke",
      .axis = "wld",
      .tier = 2,
      .category = Category::action,
      .status = BlockStatus::done,
      .summary = "Deploys a vision-blocking smoke cloud that cuts sight lines passing through or into it.",
      .note = "Counterplay: units standing inside the same cloud see each other; vis.true_sight, wld.sensor and vis.reveal pierce smoke; untargeted "
              "skillshots and areas still hit inside.",
      .params =
          {
              {"range", metres(0, 16, "Placement range from the caster.", 8)},
              {"radius", metres(2, 6, "Radius of the smoke cloud.", 3.5)},
              {"seconds", seconds(2, 10, "Duration of the smoke cloud.", 4)},
          },
      .slots = {},
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            if (!claimSingleSpawn(rt, x, n, c)) return;
            enforceZoneCap(rt, x->seat, x->prog->id, n->idx, 1);
            const auto [px, py] = aimPoint(n, c, n->p["range"].asNumber());
            const auto k = childCtx(c);
            k->x = px;
            k->y = py;
            spawnZone(rt, x, n, k,
                      base::make<ZoneOptions>({
                          .mode = ZoneOptionsMode::smoke,
                          .radius = n->p["radius"].asNumber(),
                          .ticks = ticksOf(rt, n->p["seconds"].asNumber()),
                          .first = 0,
                          .interval = 0,
                          .followId = 0,
                          .revealRange = 0,
                      }));
          },
      .value =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) {
            return pr->k("smokePerSecond") * n->p["seconds"].asNumber() * (n->p["radius"].asNumber() / 3.5) *
                   reach(pr, base::max(4, n->p["range"].asNumber()));
          },
      .aim = AimKind::point,
  });
  return value;
}

base::Ref<BlockSpec> terBrush() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "ter.brush",
      .axis = "ter",
      .tier = 2,
      .category = Category::action,
      .status = BlockStatus::done,
      .summary = "Grows a temporary patch of cover brush that hides any unit standing inside it from outside vision.",
      .note = "Counterplay: stepping into the brush reveals everyone inside; vis.true_sight, wld.sensor and vis.reveal see inside; capped at "
              "`maxActive` patches.",
      .params =
          {
              {"range", metres(1, 14, "Placement range from the caster.", 8)},
              {"radius", metres(1.5, 4, "Radius of the cover brush patch.", 2.5)},
              {"seconds", seconds(10, 60, "Lifetime of the brush patch.", 25)},
              {"maxActive",
               base::make<ParamSpecNumber>(
                   {.min = 1, .max = 3, .def = 2, .integer = true, .unit = "patches", .doc = "Maximum active brush patches from this Program."})},
          },
      .slots = {},
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto o = ownerOf(rt, x);
            if (!o->alive || !claimSingleSpawn(rt, x, n, c)) return;
            const auto live = zonesOfNode(rt, x->seat, x->prog->id, n->idx);
            for (double i = 0; i + n->p["maxActive"].asNumber() <= live.length(); i++) live[i]->removed = true;
            const auto [px, py] = aimPoint(n, c, n->p["range"].asNumber());
            const auto k = childCtx(c);
            k->x = px;
            k->y = py;
            spawnZone(rt, x, n, k,
                      base::make<ZoneOptions>({
                          .mode = ZoneOptionsMode::brush,
                          .radius = n->p["radius"].asNumber(),
                          .ticks = ticksOf(rt, n->p["seconds"].asNumber()),
                          .first = 0,
                          .interval = 0,
                          .followId = 0,
                          .revealRange = 0,
                      }));
          },
      .value =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) {
            const double secs = n->p["seconds"].asNumber();
            const double radius = n->p["radius"].asNumber();
            const double maxActive = n->p["maxActive"].asNumber();
            return pr->k("brushBase") * (secs / (secs + 15)) * (radius / 2.5) * (1 + (maxActive - 1) * 0.45) * reach(pr, n->p["range"].asNumber());
          },
      .aim = AimKind::point,
  });
  return value;
}

}  // namespace cl::sim
