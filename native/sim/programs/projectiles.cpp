// Travelling skillshots and homing projectiles; what stops them is in interception.ts.
#include "sim/programs/projectiles.h"

#include "sim/context.h"
#include "sim/programs/api.h"
#include "sim/programs/charges.h"
#include "sim/programs/exec.h"
#include "sim/programs/interception.h"
#include "sim/programs/move.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/status.h"
#include "sim/programs/statusHooks.h"
#include "sim/programs/types.h"
#include "sim/types.h"
#include "sim/world/entity.h"
#include "sim/world/grid.h"
#include "sim/world/spatial.h"

namespace cl::sim {

static void enforceSeatProjectileCap(base::Ref<Rt> rt, double seat);
static void endShot(base::Ref<Rt> rt, base::Ref<Entity> p, base::Ref<ShotObject> shot);
static void bounceOn(base::Ref<Rt> rt, base::Ref<Entity> p, base::Ref<ShotObject> shot, base::Ref<Entity> u);
static void moveBounceLeg(base::Ref<Rt> rt, base::Ref<Entity> p, base::Ref<ShotObject> shot);
static void moveShot(base::Ref<Rt> rt, base::Ref<Entity> p, base::Ref<ShotObject> shot);
static void moveHoming(base::Ref<Rt> rt, base::Ref<Entity> p);

static void enforceSeatProjectileCap(base::Ref<Rt> rt, double seat) {
  if (seat < 0) return;
  const base::Array<base::Ref<Entity>> live{};
  for (const auto& e : rt->world->entities) {
    if (e->kind == EntityKind::projectile && !e->removed && e->obj != base::none && CL_GET(*e->obj, exec)->seat == seat) live.push(e);
  }
  while (live.length() >= MAX_PROJECTILES_PER_SEAT) {
    (*live.shift())->removed = true;
  }
}

/** Launches a travelling shot from the context's place along its direction. */
base::Ref<Entity> spawnShot(const base::Ref<Rt> rt, const base::Ref<Exec> x, const base::Ref<CNode> n, const base::Ref<FxCtx> c,
                            const base::Ref<ShotOptions> o) {
  enforceSeatProjectileCap(rt, x->seat);
  const double perTick = o->speed / rt->ctx->rules->tickRate;
  const auto e = addEntity(rt->world, EntityKind::projectile, "program", x->team, c->x, c->y);
  e->radius = o->width / 2;
  e->speed = perTick;
  e->srcId = x->ownerId;
  const auto shot = base::make<ShotObject>({
      .type = ProgObjectTag::shot,
      .exec = x,
      .node = n->idx,
      .c = childCtx(c),
      .vx = c->dx * perTick,
      .vy = c->dy * perTick,
      .speed = perTick,
      .left = o->range,
      .travelled = 0,
      .hits = {},
      .hitsLeft = o->maxHits,
      .falloff = o->falloff,
      .returning = false,
      .returns = o->returns,
      .backHits = o->backHits,
      .backMul = o->backMul,
  });
  if (o->bounces.has()) {
    shot->bouncesLeft = o->bounces;
    shot->bounceRange = o->bounceRange;
  }
  if (o->stickDelay.has()) {
    shot->stickDelay = o->stickDelay;
    shot->stickNode = o->stickNode;
  }
  if (o->grapple.orElse(false)) {
    shot->grapple = true;
    shot->grappleTerrain = o->grappleTerrain.orElse(false);
    shot->grapplePullSpeed = o->grapplePullSpeed.orElse(32);
  }
  shot->c->sx = c->x;
  shot->c->sy = c->y;
  e->obj = ProgObject(shot);
  return e;
}

/**
 * Launches a shot that follows a unit and cannot be walked out of (spec v3 section 7, homing). What is cast on a
 * body arrives: the shot has no range and no lifetime of its own. It ends when it hits, when
 * its target is gone (dead, removed, untargetable or in stasis when the shot would move), at a projectile
 * barrier, or with the borrowed copy that fired it.
 */
base::Ref<Entity> spawnHoming(const base::Ref<Rt> rt, const base::Ref<Exec> x, const base::Ref<CNode> n, const base::Ref<FxCtx> c,
                              const base::Ref<Entity> target, double speed) {
  enforceSeatProjectileCap(rt, x->seat);
  const auto e = addEntity(rt->world, EntityKind::projectile, "homing", x->team, c->x, c->y);
  e->radius = 0.15;
  e->speed = speed / rt->ctx->rules->tickRate;
  e->srcId = x->ownerId;
  e->targetId = target->id;
  e->obj = ProgObject(
      base::make<HomingObject>({.type = ProgObjectTag::homing, .exec = x, .node = n->idx, .c = childCtx(c), .until = capUntil(rt, x, FOREVER)}));
  if (e->obj->as<HomingObject>()->until <= rt->world->tick) e->removed = true;
  return e;
}

static void endShot(base::Ref<Rt> rt, base::Ref<Entity> p, base::Ref<ShotObject> shot) {
  const auto node = shot->exec->prog->nodes[shot->node];
  const auto c = childCtx(shot->c);
  c->targetId = 0;
  c->x = p->x;
  c->y = p->y;
  c->dist = shot->travelled;
  run(rt, shot->exec, node, "onEnd", c);
  p->removed = true;
}

namespace {

struct MoveShotCand {
  base::Ref<Entity> e;
  double t;
};
CL_FIELDS(MoveShotCand, e, t);

}  // namespace

/**
 * A ricocheting shot (hit.bounce) has just hit `u`: it picks the nearest unit it has not hit within its bounce
 * range and flies at it, or ends. The leg to the picked unit is launched at a body, so it
 * arrives: the shot's entity carries the unit as its target and moveBounceLeg follows it.
 */
static void bounceOn(base::Ref<Rt> rt, base::Ref<Entity> p, base::Ref<ShotObject> shot, base::Ref<Entity> u) {
  const auto node = shot->exec->prog->nodes[shot->node];
  p->x = u->x;
  p->y = u->y;
  p->targetId = 0;
  if (shot->bouncesLeft.orElse(0) > 0 && shot->bounceRange.orElse(0) > 0) {
    const auto near = unitsInCircle(rt, u->x, u->y, *shot->bounceRange);
    base::Opt<base::Ref<Entity>> best = base::none;
    double bestD2 = base::Infinity;
    for (double j = 0; j < near.length(); j++) {
      const auto candUnit = near[j];
      if (shot->hits.indexOf(candUnit->id) >= 0 || !accepts(shot->exec, node, candUnit)) continue;
      if (candUnit->team != shot->exec->team && !seenByTeam(candUnit, shot->exec->team)) continue;
      const double dx = candUnit->x - u->x;
      const double dy = candUnit->y - u->y;
      const double d2 = dx * dx + dy * dy;
      if (d2 < bestD2 || (d2 == bestD2 && best.has() && candUnit->id < best->id)) {
        best = candUnit;
        bestD2 = d2;
      }
    }
    if (best) {
      shot->bouncesLeft = shot->bouncesLeft.orElse(0) - 1;
      const double dx = best->x - u->x;
      const double dy = best->y - u->y;
      const double dist = base::sqrt(dx * dx + dy * dy);
      if (dist > 1e-6) {
        shot->vx = (dx / dist) * shot->speed;
        shot->vy = (dy / dist) * shot->speed;
      }
      shot->left = dist;
      p->targetId = best->id;
      return;
    }
  }
  endShot(rt, p, shot);
}

/**
 * Moves a ricocheting shot on its leg to the unit it picked. The leg follows that unit wherever it goes and hits
 * it alone: distance, terrain and other units on the way do not end it. It ends where it is (onEnd) when the
 * unit is gone (dead, removed, untargetable, in stasis, or no longer accepted), and a projectile barrier
 * destroys it like every Program shot.
 */
static void moveBounceLeg(base::Ref<Rt> rt, base::Ref<Entity> p, base::Ref<ShotObject> shot) {
  const auto node = shot->exec->prog->nodes[shot->node];
  const auto t = liveUnit(rt, p->targetId);
  if (!t || base::bitAnd(t->prot, base::bitOr(PROT_UNTARGETABLE, PROT_STASIS)) != 0 || !accepts(shot->exec, node, *t)) {
    p->targetId = 0;
    endShot(rt, p, shot);
    return;
  }
  const double dx = t->x - p->x;
  const double dy = t->y - p->y;
  const double d = base::sqrt(dx * dx + dy * dy);
  const bool arrives = d - t->radius - p->radius <= shot->speed;
  const double nx = arrives ? t->x : p->x + (dx / d) * shot->speed;
  const double ny = arrives ? t->y : p->y + (dy / d) * shot->speed;
  if (stopsProjectile(rt->world, p->team, p->targetId, p->x, p->y, nx, ny, p->radius, 80)) {
    p->removed = true;
    return;
  }
  if (!arrives) {
    shot->vx = (dx / d) * shot->speed;
    shot->vy = (dy / d) * shot->speed;
    p->x = nx;
    p->y = ny;
    shot->travelled += shot->speed;
    shot->left = d - shot->speed;
    return;
  }
  const auto c = childCtx(shot->c);
  c->targetId = t->id;
  c->x = t->x;
  c->y = t->y;
  c->dist = shot->travelled + d;
  run(rt, shot->exec, node, "onHit", c);
  shot->hits.push(t->id);
  shot->c->mul *= shot->falloff;
  shot->hitsLeft--;
  shot->travelled = c->dist;
  bounceOn(rt, p, shot, *t);
}

/**
 * Moves one travelling shot by one tick and resolves what it touches on the way: a swept circle against every
 * unit, nearest first, ties by id. Walls stop it.
 */
static void moveShot(base::Ref<Rt> rt, base::Ref<Entity> p, base::Ref<ShotObject> shot) {
  const auto world = rt->world;
  const auto node = shot->exec->prog->nodes[shot->node];
  if (p->targetId != 0 && !shot->returning) {
    moveBounceLeg(rt, p, shot);
    return;
  }
  double vx = shot->vx;
  double vy = shot->vy;
  if (shot->returning) {
    const auto o = getEntity(world, shot->exec->ownerId);
    if (!o || !o->alive) {
      p->removed = true;
      return;
    }
    const double dx = o->x - p->x;
    const double dy = o->y - p->y;
    const double d = base::sqrt(dx * dx + dy * dy);
    if (d <= shot->speed + o->radius) {
      p->x = o->x;
      p->y = o->y;
      p->removed = true;
      noteCatch(rt, shot->exec->seat, shot->exec->prog->id);
      return;
    }
    vx = (dx / d) * shot->speed;
    vy = (dy / d) * shot->speed;
  }
  double step = shot->speed;
  bool last = false;
  if (!shot->returning && step >= shot->left) {
    step = shot->left;
    last = true;
  }
  const double f = shot->speed > 0 ? step / shot->speed : 0;
  const double x0 = p->x;
  const double y0 = p->y;
  double x1 = x0 + vx * f;
  double y1 = y0 + vy * f;
  bool blocked = false;
  if (!lineClear(rt->ctx->grid, rt->ctx->grid->open, x0, y0, x1, y1)) {
    x1 = x0;
    y1 = y0;
    blocked = true;
  }
  if (!blocked && stopsProjectile(world, p->team, 0, x0, y0, x1, y1, p->radius, 80)) {
    p->removed = true;
    return;
  }
  const double segX = x1 - x0;
  const double segY = y1 - y0;
  const double len2 = segX * segX + segY * segY;
  const double reach = base::sqrt(len2) / 2 + p->radius + MAX_UNIT_RADIUS;
  const auto found = queryRadius(world->spatial, (x0 + x1) / 2, (y0 + y1) / 2, reach, world->queryScratch);
  const base::Array<base::Ref<MoveShotCand>> cand{};
  for (double i = 0; i < found.length(); i++) {
    const auto u = found[i];
    if (!isUnit(u) || shot->hits.indexOf(u->id) >= 0 || !accepts(shot->exec, node, u)) continue;
    double t = len2 > 0 ? ((u->x - x0) * segX + (u->y - y0) * segY) / len2 : 0;
    t = base::max(0, base::min(1, t));
    const double cx = x0 + segX * t - u->x;
    const double cy = y0 + segY * t - u->y;
    const double r = p->radius + u->radius;
    if (cx * cx + cy * cy <= r * r) cand.push(base::make<MoveShotCand>({.e = u, .t = t}));
  }
  cand.sort([](base::Ref<MoveShotCand> a, base::Ref<MoveShotCand> b) { return base::truthyOr(a->t - b->t, a->e->id - b->e->id); });
  for (double i = 0; i < cand.length(); i++) {
    const auto u = cand[i]->e;
    const auto c = childCtx(shot->c);
    c->targetId = u->id;
    c->x = u->x;
    c->y = u->y;
    c->dist = shot->travelled + base::sqrt(len2) * cand[i]->t;
    run(rt, shot->exec, node, "onHit", c);
    shot->hits.push(u->id);
    if (shot->grapple.orElse(false)) {
      const auto o = getEntity(world, shot->exec->ownerId);
      if (o && o->alive && !disabled(*o) && base::bitAnd(o->cc, base::bitOr(CC_ROOT, CC_GROUND)) == 0) {
        const double dx = u->x - o->x;
        const double dy = u->y - o->y;
        const double d = base::sqrt(dx * dx + dy * dy);
        const double travel = base::max(0, d - o->radius - u->radius);
        if (d > 1e-6 && travel > 0.1) displace(rt, *o, dx / d, dy / d, travel, shot->grapplePullSpeed.orElse(32), DISP_DASH, u->id, true);
      }
      p->removed = true;
      return;
    }
    if (shot->stickDelay.orElse(0) > 0 && shot->stickNode.has()) {
      p->x = x0 + segX * cand[i]->t;
      p->y = y0 + segY * cand[i]->t;
      shot->travelled = c->dist;
      if (controllable(u)) {
        const double d = ticksOf(rt, *shot->stickDelay);
        addStatus(rt, shot->exec, shot->exec->prog->nodes[*shot->stickNode], u, StatusKind::stick,
                  base::make<StatusOptions>({.value = shot->node, .ticks = d, .interval = d, .c = c}));
        p->removed = true;
      } else {
        endShot(rt, p, shot);
      }
      return;
    }
    shot->c->mul *= shot->falloff;
    shot->hitsLeft--;
    if (shot->bouncesLeft.has()) {
      shot->travelled = c->dist;
      bounceOn(rt, p, shot, u);
      return;
    }
    if (shot->hitsLeft <= 0) {
      p->x = x0 + segX * cand[i]->t;
      p->y = y0 + segY * cand[i]->t;
      shot->travelled = c->dist;
      endShot(rt, p, shot);
      return;
    }
  }
  p->x = x1;
  p->y = y1;
  shot->travelled += base::sqrt(len2);
  if (!shot->returning) shot->left -= step;
  if (blocked || (last && !shot->returns)) {
    if (blocked && shot->grapple.orElse(false) && shot->grappleTerrain.orElse(false)) {
      const auto o = getEntity(world, shot->exec->ownerId);
      if (o && o->alive && !disabled(*o) && base::bitAnd(o->cc, base::bitOr(CC_ROOT, CC_GROUND)) == 0) {
        const auto [lx, ly] = landingPoint(rt, *o, x1, y1);
        const double dx = lx - o->x;
        const double dy = ly - o->y;
        const double d = base::sqrt(dx * dx + dy * dy);
        if (d > 0.2) displace(rt, *o, dx / d, dy / d, d, shot->grapplePullSpeed.orElse(32), DISP_DASH, 0, true);
      }
      p->removed = true;
      return;
    }
    endShot(rt, p, shot);
    return;
  }
  if (last) {
    shot->returning = true;
    shot->hits = base::Array<double>{};
    shot->hitsLeft = shot->backHits;
    shot->c->mul = shot->backMul;
    shot->falloff = 1;
  }
}

static void moveHoming(base::Ref<Rt> rt, base::Ref<Entity> p) {
  const auto obj = p->obj;
  if (!obj || !obj->is<HomingObject>()) return;
  const auto objHoming = obj->as<HomingObject>();
  const auto t = liveUnit(rt, p->targetId);
  if (!t || base::bitAnd(t->prot, base::bitOr(PROT_UNTARGETABLE, PROT_STASIS)) != 0) {
    p->removed = true;
    return;
  }
  const double dx = t->x - p->x;
  const double dy = t->y - p->y;
  const double d = base::sqrt(dx * dx + dy * dy);
  const double nx = d - t->radius <= p->speed ? t->x : p->x + (dx / d) * p->speed;
  const double ny = d - t->radius <= p->speed ? t->y : p->y + (dy / d) * p->speed;
  if (stopsProjectile(rt->world, p->team, p->targetId, p->x, p->y, nx, ny, p->radius, 80)) {
    p->removed = true;
    return;
  }
  if (d - t->radius <= p->speed) {
    p->x = t->x;
    p->y = t->y;
    p->removed = true;
    const auto c = hitCtx(objHoming->c, *t);
    c->dist = 0;
    run(rt, objHoming->exec, objHoming->exec->prog->nodes[objHoming->node], "effects", c);
  } else {
    p->x = nx;
    p->y = ny;
  }
}

/** Moves every Program shot by one tick. Runs right after the basic-attack projectiles. */
void movePrograms(base::Ref<Rt> rt) {
  const auto list = rt->world->entities;
  const double n = list.length();
  for (double i = 0; i < n; i++) {
    const auto p = list[i];
    if (p->kind != EntityKind::projectile || p->removed || p->obj == base::none) continue;
    if (CL_GET(*p->obj, exec)->expiresAt.has() && rt->world->tick >= *CL_GET(*p->obj, exec)->expiresAt) {
      p->removed = true;
      continue;
    }
    if (const auto shot = p->obj->tryAs<ShotObject>())
      moveShot(rt, p, *shot);
    else if (p->obj->is<HomingObject>())
      moveHoming(rt, p);
  }
}

}  // namespace cl::sim
