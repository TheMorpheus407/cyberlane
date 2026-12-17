// Wave 6 Mobility blocks: mob.grapple, mob.return, mob.swap, mob.terrain_pass, mob.carry_ally, mob.portal.
// All six belong to the mobility axis (blocked by cc.ground) and state explicit counterplay.
#include "sim/programs/blocks/mobility.h"
#include "sim/content/rules.h"
#include "sim/context.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/blocks/del.h"
#include "sim/programs/move.h"
#include "sim/programs/projectiles.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/status.h"
#include "sim/programs/statusHooks.h"
#include "sim/programs/types.h"
#include "sim/programs/zones.h"
#include "sim/types.h"

namespace cl::sim {

base::Ref<BlockSpec> mobGrapple() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "mob.grapple",
      .axis = "mob",
      .tier = 2,
      .category = Category::action,
      .status = BlockStatus::done,
      .summary = "Fires a grappling hook; hitting an enemy unit or a wall (when `terrain` is on) pulls the caster rapidly to the impact point.",
      .note = "Counterplay: dodge the hook, block with a projectile barrier, body-block with a Drone, or root/ground/stun the caster before the hook "
              "lands.",
      .params =
          {
              {"range", metres(3, 20, "Maximum hook flight distance.", 10)},
              {"width", metres(0.3, 1.5, "Width of the hook.", 0.6)},
              {"speed", base::make<ParamSpecNumber>(
                            {.kind = ParamSpecTag::number, .min = 18, .max = 60, .def = 32, .unit = "m/s", .doc = "Outbound speed of the hook."})},
              {"pullSpeed", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                         .min = 16,
                                                         .max = 50,
                                                         .def = 30,
                                                         .unit = "m/s",
                                                         .doc = "Speed at which the caster zips to the latch point."})},
              {"terrain",
               base::make<ParamSpecBool>(
                   {.kind = ParamSpecTag::bool_, .def = true, .doc = "If true, hitting a wall latches and pulls the caster to the wall."})},
              {"side", base::make<ParamSpecEnum>({.kind = ParamSpecTag::enum_,
                                                  .values = base::Array<std::string>{"enemy"},
                                                  .def = "enemy",
                                                  .doc = "Units the hook latches onto."})},
              {"affects", base::make<ParamSpecSet>({.kind = ParamSpecTag::set,
                                                    .values = base::Array<std::string>{"operative", "drone", "neutral"},
                                                    .def = base::Array<std::string>{"operative", "drone", "neutral"},
                                                    .doc = "Unit classes the hook can latch onto."})},
          },
      .slots =
          {
              {"onHit", unitSlot("optional effect on the unit latched onto")},
          },
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto o = ownerOf(rt, x);
            if (!o->alive || disabled(o) || base::bitAnd(o->cc, base::bitOr(CC_ROOT, CC_GROUND)) != 0) return;
            spawnShot(rt, x, n, c,
                      base::make<ShotOptions>({
                          .speed = n->p["speed"].asNumber(),
                          .range = n->p["range"].asNumber(),
                          .width = n->p["width"].asNumber(),
                          .maxHits = 1,
                          .falloff = 1,
                          .returns = false,
                          .backHits = 0,
                          .backMul = 1,
                          .grapple = true,
                          .grappleTerrain = n->p["terrain"] == true,
                          .grapplePullSpeed = n->p["pullSpeed"].asNumber(),
                      }));
          },
      .price =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double range = n->p["range"].asNumber();
            const double speed = n->p["speed"].asNumber();
            const double width = n->p["width"].asNumber();
            const double pullSpeed = n->p["pullSpeed"].asNumber();
            const double safe = lineSafeDistance(pr, speed, width, env->cast, range) / range;
            const double terrainMul = n->p["terrain"].truthy() ? 1.25 : 0.85;
            const double quick = speedFactor(pullSpeed, 0.7);
            const double shotMul = (1 + pr->k("lineWidthBonus") * width) * (1 + pr->k("lineSpeedBonus") * (speed / (speed + 20) - 0.35));
            const double mob =
                pr->k("mobilityPerMetre") * range * pr->k("grappleFactor") * terrainMul * quick * shotMul * (0.4 + 0.6 * safe) * env->w;
            const auto hitEnv = deliver(pr, n, env, reach(pr, range) * shotMul, safe, 1);
            return mob + pr->slot(n, "onHit", hitEnv);
          },
      .aim = AimKind::point,
      .groundMobility = true,
  });
  return value;
}

base::Ref<BlockSpec> mobReturn() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "mob.return",
      .axis = "mob",
      .tier = 2,
      .category = Category::action,
      .status = BlockStatus::done,
      .summary = "Drops a return anchor at the caster's position; casting again (or when `seconds` expires if `auto` is on) teleports the caster "
                 "back to it.",
      .note = "Counterplay: visible status on the owner; enemies can camp the anchor point, ground/stun the owner, or finish them before return.",
      .params =
          {
              {"seconds", seconds(1.5, 10, "Time window before the return anchor expires (or auto-returns).", 4)},
              {"auto", base::make<ParamSpecBool>(
                           {.kind = ParamSpecTag::bool_, .def = true, .doc = "If true, automatically snaps the caster back when the window ends."})},
          },
      .slots = {},
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> /*c*/, base::Ref<Exec> x) {
            const auto o = ownerOf(rt, x);
            if (!o->alive || disabled(o) || base::bitAnd(o->cc, CC_GROUND) != 0) return;
            const auto key = base::cat(x->seat, ":ret:", x->prog->id);
            const auto existing = findStatus(rt, o->id, key);
            if (existing && existing->ax.has() && existing->ay.has()) {
              const auto [lx, ly] = landingPoint(rt, o, *existing->ax, *existing->ay);
              removeStatuses(rt, [&](base::Ref<Status> s) { return s == *existing; });
              relocate(rt, o, lx, ly, true);
              return;
            }
            const double d = ticksOf(rt, n->p["seconds"].asNumber());
            addStatus(rt, x, n, o, StatusKind::return_anchor,
                      base::make<StatusOptions>({
                          .value = 1,
                          .ticks = d,
                          .key = key,
                          .interval = n->p["auto"] == true ? d : 0,
                          .ax = o->x,
                          .ay = o->y,
                      }));
          },
      .value =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv>) {
            const double secs = n->p["seconds"].asNumber();
            return pr->k("returnBase") + pr->k("returnPerSecond") * secs;
          },
      .pulse =
          [](base::Ref<Rt> rt, base::Ref<CNode> /*n*/, base::Ref<Status> s, base::Ref<Entity> t) {
            if (!t->alive || disabled(t) || base::bitAnd(t->cc, CC_GROUND) != 0 || base::bitAnd(t->prot, PROT_STASIS) != 0) return;
            if (!s->ax.has() || !s->ay.has()) return;
            const auto [lx, ly] = landingPoint(rt, t, *s->ax, *s->ay);
            relocate(rt, t, lx, ly);
          },
  });
  return value;
}

base::Ref<BlockSpec> mobSwap() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "mob.swap",
      .axis = "mob",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Instantly swaps the positions of the caster and the targeted unit (enemy, ally, or camp monster within its leash).",
      .note = "Works on camp monsters when the caster's position is inside the camp leash, and on the marching Wrecker mech; pit Wrecker and Relay "
              "are excluded. Counterplay: spell shield, CC immunity, stasis, untargetability, or grounding the caster blocks hostile swaps.",
      .params = {},
      .slots = {},
      .check =
          [](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string)> err) {
            if (!n->hasUnit) err("mob.swap needs a target unit; put it inside del.target_enemy or del.target_ally");
          },
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> /*n*/, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto o = ownerOf(rt, x);
            const auto t = liveUnit(rt, c->targetId);
            if (!o->alive || !t || !controllable(*t) || t->id == o->id) return;
            // Pit boss Wrecker (campId < 0), marching Wrecker mech, and Relay (inert) are excluded; camp monsters stay inside camp leash.
            if (isObjectiveBoss(*t) || isMarchingWrecker(*t)) return;
            if (t->kind == EntityKind::neutral) {
              const double leash = rt->ctx->rules->camps->leash;
              const double ldx = o->x - t->homeX;
              const double ldy = o->y - t->homeY;
              if (ldx * ldx + ldy * ldy > leash * leash) return;
            }
            if (disabled(o) || base::bitAnd(o->cc, CC_GROUND) != 0 || base::bitAnd(o->prot, PROT_STASIS) != 0) return;
            if (t->team != x->team) {
              if (base::bitAnd(t->prot, base::bitOr(base::bitOr(PROT_STASIS, PROT_CC_IMMUNE), PROT_UNTARGETABLE)) != 0) return;
              if (consumeSpellShield(rt, *t, x)) return;
            }
            const double ox = o->x;
            const double oy = o->y;
            const double tx = t->x;
            const double ty = t->y;
            const auto [olx, oly] = landingPoint(rt, o, tx, ty);
            const auto [tlx, tly] = landingPoint(rt, *t, ox, oy);
            relocate(rt, o, olx, oly, true);
            relocate(rt, *t, tlx, tly);
          },
      .value = [](base::Ref<Pricer> pr, base::Ref<CNode>, base::Ref<PriceEnv>) { return pr->k("swapBase"); },
  });
  return value;
}

base::Ref<BlockSpec> mobTerrainPass() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "mob.terrain_pass",
      .axis = "mob",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Allows the unit to walk directly through walls and other unit bodies for a duration.",
      .note = "Counterplay: unit remains visible, targetable, slowable and killable; if the effect ends while inside a wall, the unit snaps cleanly "
              "to the nearest open ground.",
      .helpful = true,
      .params =
          {
              {"seconds", seconds(1, 10, "Duration of terrain phasing.", 3)},
          },
      .slots = {},
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            addStatus(rt, x, n, *t, StatusKind::terrain_pass,
                      base::make<StatusOptions>({.value = 1, .ticks = holdTicks(rt, c, n->p["seconds"].asNumber())}));
          },
      .value =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            if (pr->sustained) return pr->k("terrainPassSustained");
            return pr->k("terrainPassBase") + pr->k("terrainPassPerSecond") * appliedSeconds(pr, n->p["seconds"].asNumber(), env);
          },
      .sustainable = true,
  });
  return value;
}

base::Ref<BlockSpec> mobCarryAlly() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "mob.carry_ally",
      .axis = "mob",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Pulls a targeted allied Operative straight over walls and units to the caster's position.",
      .note = "Counterplay: silence, stun or ground the rescuer before cast, or punish both units at the rescuer's position.",
      .helpful = true,
      .params =
          {
              {"speed",
               base::make<ParamSpecNumber>(
                   {.kind = ParamSpecTag::number, .min = 15, .max = 60, .def = 32, .unit = "m/s", .doc = "Travel speed of the pulled ally."})},
          },
      .slots = {},
      .check =
          [](base::Ref<CNode> n, base::Array<base::Ref<CNode>> nodes, base::Fn<void(std::string)> err) {
            if (!n->hasUnit) {
              err("mob.carry_ally needs a target ally; put it inside del.target_ally");
              return;
            }
            // Where del.self holds it or a trigger runs it, its unit is the owner (a helpful effect a trigger runs is the
            // owner's): pulling the owner to itself does nothing. Conditions and delays hand on the unit of their place.
            auto cur = n;
            while (cur->parent >= 0) {
              const auto holder = nodes[cur->parent];
              if (holder->block == "del.self" || holder->spec->category == Category::trigger) {
                err("mob.carry_ally pulls an ally to its owner, and here its unit is the owner; put it inside del.target_ally");
                return;
              }
              const auto open = cur->slot.find('[');
              const auto ss = holder->spec->slots.get(open == std::string::npos ? cur->slot : cur->slot.substr(0, open));
              if (!ss || ss->target != SlotSpecTarget::inherit) return;
              cur = holder;
            }
          },
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto o = ownerOf(rt, x);
            const auto t = liveUnit(rt, c->targetId);
            if (!o->alive || !t || t->id == o->id || t->team != x->team || !controllable(*t)) return;
            if (base::bitAnd(o->cc, CC_GROUND) != 0 || base::bitAnd(t->cc, CC_GROUND) != 0 || base::bitAnd(t->prot, PROT_STASIS) != 0) return;
            const auto [lx, ly] = landingPoint(rt, *t, o->x, o->y);
            const double dx = lx - t->x;
            const double dy = ly - t->y;
            const double d = base::sqrt(dx * dx + dy * dy);
            if (d < 0.2) return;
            displace(rt, *t, dx / d, dy / d, d, n->p["speed"].asNumber(), DISP_LEAP);
          },
      .value = [](base::Ref<Pricer> pr, base::Ref<CNode> n,
                  base::Ref<PriceEnv>) { return pr->k("carryAllyBase") * speedFactor(n->p["speed"].asNumber(), 0.7); },
  });
  return value;
}

base::Ref<BlockSpec> mobPortal() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "mob.portal",
      .axis = "mob",
      .tier = 2,
      .category = Category::action,
      .status = BlockStatus::done,
      .summary = "Opens a linked pair of ground portals from the caster to a point within `range`; the pads arm after 0.5 s and then carry "
                 "Operatives standing on or stepping onto them to the other end. The pads stop nothing: bodies and projectiles pass over them.",
      .note = "Counterplay: visible ground rings (enemies can camp the exit), the 0.5 s before the pads arm, finite lifetime, 2 s per-unit cooldown, "
              "and grounded units cannot enter.",
      .params =
          {
              {"range", metres(4, 22, "Distance to the far portal.", 12)},
              {"radius", metres(1, 2.5, "Activation radius of each portal pad.", 1.2)},
              {"seconds", seconds(4, 20, "Lifetime of the portal pair.", 8)},
              {"twoWay",
               base::make<ParamSpecBool>(
                   {.kind = ParamSpecTag::bool_, .def = true, .doc = "If true, both pads teleport to each other; if false, only entry -> exit."})},
              {"bothTeams", base::make<ParamSpecBool>(
                                {.kind = ParamSpecTag::bool_, .def = false, .doc = "If true, enemy Operatives can also step through the portal."})},
          },
      .slots = {},
      .multiplicity = [](base::Ref<CNode>, std::string, base::Array<base::Ref<CNode>>) { return 2; },
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto o = ownerOf(rt, x);
            if (!o->alive) return;
            enforceZoneCap(rt, x->seat, x->prog->id, n->idx, 0);
            const double range = n->p["range"].asNumber();
            const double dx = c->ax - o->x;
            const double dy = c->ay - o->y;
            const double d = base::sqrt(dx * dx + dy * dy);
            const double tx = d <= range || d < 1e-6 ? c->ax : o->x + (dx / d) * range;
            const double ty = d <= range || d < 1e-6 ? c->ay : o->y + (dy / d) * range;
            const auto [ex, ey] = landingPoint(rt, o, tx, ty);
            const double ticks = ticksOf(rt, n->p["seconds"].asNumber());
            const double radius = n->p["radius"].asNumber();
            const auto bothTeams = n->p["bothTeams"] == true;
            // A pad arms only after a moment: a portal is a door one stands in or steps into, and both teams see it
            // before it carries anyone, the caster included.
            const double armTicks = ticksOf(rt, PORTAL_ARM_SECONDS);
            const auto entryCtx = childCtx(c);
            entryCtx->x = o->x;
            entryCtx->y = o->y;
            spawnZone(rt, x, n, entryCtx,
                      base::make<ZoneOptions>({
                          .mode = ZoneOptionsMode::portal,
                          .radius = radius,
                          .ticks = ticks,
                          .first = armTicks,
                          .interval = 1,
                          .followId = 0,
                          .revealRange = 0,
                          .destX = ex,
                          .destY = ey,
                          .bothTeams = bothTeams,
                      }));
            const auto exitCtx = childCtx(c);
            exitCtx->x = ex;
            exitCtx->y = ey;
            const auto exitOptions = base::make<ZoneOptions>({
                .mode = ZoneOptionsMode::portal,
                .radius = radius,
                .ticks = ticks,
                .first = armTicks,
                .interval = 1,
                .followId = 0,
                .revealRange = 0,
            });
            if (n->p["twoWay"] == true) {
              exitOptions->destX = o->x;
              exitOptions->destY = o->y;
              exitOptions->bothTeams = bothTeams;
            }
            spawnZone(rt, x, n, exitCtx, exitOptions);
          },
      .value =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv>) {
            const double range = n->p["range"].asNumber();
            const double secs = n->p["seconds"].asNumber();
            const double radius = n->p["radius"].asNumber();
            const double twoWay = n->p["twoWay"] == true ? 1.2 : 1;
            const double teamFactor = n->p["bothTeams"] == true ? 0.8 : 1;
            return ((pr->k("portalBase") + pr->k("mobilityPerMetre") * range * pr->k("portalRangeFactor")) * (secs / (secs + 6)) *
                    (0.85 + 0.15 * (radius / 1.2)) * twoWay * teamFactor);
          },
      .aim = AimKind::point,
  });
  return value;
}

}  // namespace cl::sim
