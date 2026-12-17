// Area delivery blocks (del.line_area, del.cone, del.circle, del.nova).
#include "sim/programs/blocks/delArea.h"
#include "sim/context.h"
#include "sim/math/trig.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/programs/zones.h"

namespace cl::sim {

static base::Array<base::Ref<Entity>> rectUnits(base::Ref<FxCtx> c, double range, double width, base::Array<base::Ref<Entity>> units);

/** Units an area is assumed to touch at most. Used only for the bound on effect resolutions per activation. */
constexpr double AREA_UNITS = 8;

static base::Array<base::Ref<Entity>> rectUnits(base::Ref<FxCtx> c, double range, double width, base::Array<base::Ref<Entity>> units) {
  const base::Array<base::Ref<Entity>> out{};
  for (const auto& u : units) {
    const double rx = u->x - c->x;
    const double ry = u->y - c->y;
    const double along = rx * c->dx + ry * c->dy;
    const double across = base::abs(rx * c->dy - ry * c->dx);
    if (along >= -u->radius && along <= range + u->radius && across <= width / 2 + u->radius) out.push(u);
  }
  return out;
}

base::Ref<BlockSpec> delLineArea() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "del.line_area",
      .axis = "del",
      .tier = 1,
      .category = Category::delivery,
      .status = BlockStatus::done,
      .summary = "Instant rectangle from the owner along the aim. Hits everything inside at once.",
      .note = "Its only warning is the wind-up of the cast. Walls do not stop it.",
      .params =
          {
              {"range", metres(1, 30, "Length of the rectangle.")},
              {"width", metres(0.5, 8, "Width of the rectangle.")},
              {"side", SIDE()},
              {"affects", AFFECTS()},
          },
      .slots = {{"effects", unitSlot("what happens to each unit inside", true)}},
      .multiplicity = [=](base::Ref<CNode> /*n*/, std::string /*slot*/, base::Array<base::Ref<CNode>> /*nodes*/) { return AREA_UNITS; },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto o = ownerOf(rt, x);
            const double extra = n->atCast && o->kind == EntityKind::operative ? base::max(0, o->radius - rt->ctx->rules->operative->radius) : 0;
            const double range = n->p["range"].asNumber() + extra;
            const double width = n->p["width"].asNumber();
            const auto near = unitsInCircle(rt, c->x + (c->dx * range) / 2, c->y + (c->dy * range) / 2, range / 2 + width);
            runOnUnits(rt, x, n, "effects", c, rectUnits(c, range, width, near));
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double extra = n->atCast ? base::max(0, pr->stats->radius - pr->rules->operative->radius) : 0;
            const double range = n->p["range"].asNumber() + extra;
            const double width = n->p["width"].asNumber();
            const double safe = areaSafe(pr, width / 2, env->cast);
            const double area = range * width;
            return pr->slot(n, "effects",
                            deliver(pr, n, env, reach(pr, range) * areaEase(pr, area), safe, areaTargets(pr, area), areaDrones(pr, area), range));
          },
      .aim = AimKind::point,
  });
  return value;
}

base::Ref<BlockSpec> delCone() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "del.cone",
      .axis = "del",
      .tier = 1,
      .category = Category::delivery,
      .status = BlockStatus::done,
      .summary = "Instant sector in front of the owner, given by range and opening angle.",
      .note = "A unit is inside if its centre is within range plus its radius and within the angle. Angles are whole degrees.",
      .params =
          {
              {"range", metres(1, 20, "Radius of the sector.")},
              {"angle", base::make<ParamSpecNumber>(
                            {.kind = ParamSpecTag::number, .min = 10, .max = 180, .integer = true, .unit = "degrees", .doc = "Full opening angle."})},
              {"side", SIDE()},
              {"affects", AFFECTS()},
          },
      .slots = {{"effects", unitSlot("what happens to each unit inside", true)}},
      .multiplicity = [=](base::Ref<CNode> /*n*/, std::string /*slot*/, base::Array<base::Ref<CNode>> /*nodes*/) { return AREA_UNITS; },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto o = ownerOf(rt, x);
            const double extra = n->atCast && o->kind == EntityKind::operative ? base::max(0, o->radius - rt->ctx->rules->operative->radius) : 0;
            const double range = n->p["range"].asNumber() + extra;
            const double cos = cosDeg(n->p["angle"].asNumber() / 2);
            const base::Array<base::Ref<Entity>> inside{};
            for (const auto& u : unitsInCircle(rt, c->x, c->y, range)) {
              const double rx = u->x - c->x;
              const double ry = u->y - c->y;
              const double d = base::sqrt(rx * rx + ry * ry);
              if (d < 1e-6 || (rx * c->dx + ry * c->dy) / d >= cos) inside.push(u);
            }
            runOnUnits(rt, x, n, "effects", c, inside);
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double extra = n->atCast ? base::max(0, pr->stats->radius - pr->rules->operative->radius) : 0;
            const double range = n->p["range"].asNumber() + extra;
            const double half = n->p["angle"].asNumber() / 2;
            const double at = (2 * range) / 3;
            const double sideways = half >= 90 ? range : (at * sinDeg(half)) / base::max(0.05, cosDeg(half));
            const double exit = base::min(sideways, range - at);
            const double area = (range * range * 3.14159265 * n->p["angle"].asNumber()) / 360;
            return pr->slot(n, "effects",
                            deliver(pr, n, env, reach(pr, range) * areaEase(pr, area), areaSafe(pr, exit, env->cast), areaTargets(pr, area),
                                    areaDrones(pr, area), range));
          },
      .aim = AimKind::point,
  });
  return value;
}

base::Ref<BlockSpec> delCircle() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "del.circle",
      .axis = "del",
      .tier = 1,
      .category = Category::delivery,
      .status = BlockStatus::done,
      .summary = "Circle at a target point, instant or after a visible delay.",
      .note = "With a delay the area is shown as a telegraph that both teams can see where they have vision. Below another delivery the circle lies "
              "where that delivery hit.",
      .params =
          {
              {"range", metres(0, 40, "Cast range of the centre; a point further away is pulled in to the range.")},
              {"radius", metres(0.5, 8, "Radius of the circle.")},
              {"delay", seconds(0, 5, "Time between the cast and the hit.", 0)},
              {"side", SIDE()},
              {"affects", AFFECTS()},
          },
      .slots =
          {
              {"effects", unitSlot("what happens to each unit inside")},
              {"atPoint", placeSlot("what happens at the centre, once (a zone, for example)")},
          },
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string)> err) {
            if (n->kids["effects"].length() + n->kids["atPoint"].length() == 0) err("a circle needs something in effects or atPoint");
          },
      .multiplicity = [=](base::Ref<CNode> /*n*/, std::string slot,
                          base::Array<base::Ref<CNode>> /*nodes*/) { return slot == "effects" ? AREA_UNITS : 1; },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto [px, py] = aimPoint(n, c, n->p["range"].asNumber());
            const auto k = childCtx(c);
            k->sx = c->x;
            k->sy = c->y;
            k->x = px;
            k->y = py;
            k->targetId = 0;
            const double delay = ticksOf(rt, n->p["delay"].asNumber());
            if (delay > 0) {
              spawnZone(rt, x, n, k,
                        base::make<ZoneOptions>({.mode = ZoneOptionsMode::telegraph,
                                                 .radius = n->p["radius"].asNumber(),
                                                 .ticks = delay + 1,
                                                 .first = delay,
                                                 .interval = 0,
                                                 .followId = 0,
                                                 .revealRange = 0}));
              return;
            }
            runOnUnits(rt, x, n, "effects", k, unitsInCircle(rt, px, py, n->p["radius"].asNumber()));
            run(rt, x, n, "atPoint", k);
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double radius = n->p["radius"].asNumber();
            const double delay = n->p["delay"].asNumber();
            const double safe = areaSafe(pr, radius, env->cast + delay);
            const double delayMul = 1 / (1 + pr->k("delayDiscount") * delay);
            const double effRange = n->p["range"].asNumber() + radius * 0.45;
            const double instantPrem = n->p.get("side").orElse(base::Json{}) == "ally" ? 1 : 1 + (pr->k("targetedPremium") - 1) * safe * safe * 0.85;
            const double rHit = (n->atCast ? reach(pr, effRange) : 1) * delayMul * instantPrem;
            const double area = 3.14159265 * radius * radius;
            const auto circleMax = n->atCast ? base::Opt<double>(n->p["range"].asNumber() + radius) : base::none;
            const auto hitEnv = deliver(pr, n, env, rHit * areaEase(pr, area), safe, areaTargets(pr, area), areaDrones(pr, area), circleMax);
            // An instant (delay 0) persistent object spawned in `atPoint` (e.g. wld.zone with first: 0) hits immediately
            // over its own radius; match rHit's effRange, instantPrem, and areaEase using max(radius, child zone radius)
            // so moving a large zone from `effects` to `atPoint` (or shrinking del.circle.radius) never discounts it (run-11).
            double childRadius = 0;
            for (const auto& k : n->kids.get("atPoint").orElse(base::Array<double>{})) {
              const auto child = pr->node(k);
              if (child->p.has("radius") && child->p["radius"].isNumber()) childRadius = base::max(childRadius, child->p["radius"].asNumber());
            }
            // Keep strictly monotonic in del.circle.radius even when radius <= childRadius while preventing radius-shrinking discounts.
            const double pointRadius = childRadius > 0 ? base::max(radius, childRadius) + 0.05 * radius : radius;
            const double pointSafe = areaSafe(pr, pointRadius, env->cast + delay);
            // Smoothly focus the instant-drop premium and extra radius reach onto near-instant zones (delay -> 0)
            // so telegraphed zones (delay >= 0.4 s) keep honest telegraph pricing while instant 4.5 m drops pay full price.
            const double inst = 1 / (1 + 5 * delay);
            const double pointInstantPrem =
                n->p.get("side").orElse(base::Json{}) == "ally" ? 1 : 1 + (pr->k("targetedPremium") - 1) * pointSafe * pointSafe * 0.85 * inst;
            const double pointEffRange = n->p["range"].asNumber() + pointRadius * 0.45 * inst;
            const double rPoint = (n->atCast ? reach(pr, pointEffRange) : 1) * delayMul * pointInstantPrem;
            const double pointArea = 3.14159265 * pointRadius * pointRadius;
            const auto pointEnv = deliver(pr, n, env, rPoint * areaEase(pr, pointArea), base::max(pointSafe, 0.72), 1, 1, circleMax);
            const double effects = pr->slot(n, "effects", hitEnv);
            return effects + pr->slot(n, "atPoint", pointEnv);
          },
      .aim = AimKind::point,
  });
  return value;
}

base::Ref<BlockSpec> delNova() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "del.nova",
      .axis = "del",
      .tier = 1,
      .category = Category::delivery,
      .status = BlockStatus::done,
      .summary = "Area around the owner, or around the place of the parent event (an explosion where a shot hit).",
      .params =
          {
              {"radius", metres(0.5, 12, "Radius of the area.")},
              {"side", SIDE()},
              {"affects", AFFECTS()},
          },
      .slots = {{"effects", unitSlot("what happens to each unit inside", true)}},
      .multiplicity = [=](base::Ref<CNode> /*n*/, std::string /*slot*/, base::Array<base::Ref<CNode>> /*nodes*/) { return AREA_UNITS; },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto o = ownerOf(rt, x);
            const double extra = n->atCast && o->kind == EntityKind::operative ? base::max(0, o->radius - rt->ctx->rules->operative->radius) : 0;
            const auto k = childCtx(c);
            k->targetId = 0;
            runOnUnits(rt, x, n, "effects", k, unitsInCircle(rt, c->x, c->y, n->p["radius"].asNumber() + extra));
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double extra = n->atCast ? base::max(0, pr->stats->radius - pr->rules->operative->radius) : 0;
            const double radius = n->p["radius"].asNumber() + extra;
            const double safe = n->atCast ? areaSafe(pr, radius / 2, env->cast) : 1;
            const double r = (n->atCast ? reach(pr, radius * pr->k("novaReach")) : 1) * areaEase(pr, 3.14159265 * radius * radius);
            const double area = 3.14159265 * radius * radius;
            return pr->slot(
                n, "effects",
                deliver(pr, n, env, r, safe, areaTargets(pr, area), areaDrones(pr, area), n->atCast ? base::Opt<double>(radius) : base::none));
          },
  });
  return value;
}

}  // namespace cl::sim
