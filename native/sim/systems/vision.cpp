// Vision per team. Sources are a team's living Operatives, Drones and structures. A team sees an entity if one
// of its sources has it within vision range and in line of sight on the grid. A unit standing in a cover patch
// is seen only by sources standing in the same patch. Projectiles, pickups and zones are never hidden by cover.
//
// Programs add two things on top (M3): a unit under a reveal status is seen by the revealing team whatever fog
// and cover say, and a hidden trap is seen by the other team only from within its reveal range.
#include "sim/systems/vision.h"

#include "sim/systems/objectives.h"
#include "sim/world/entity.h"
#include "sim/world/spatial.h"

namespace cl::sim {

namespace {
struct CollectVisionZonesResult;
}

static bool hidesInCover(base::Ref<Entity> e);
static double hidingCover(base::Ref<World> world, base::Ref<Entity> e);
static bool readsCover(std::string kind);
static double maxVision(base::Ref<MatchContext> ctx);
static bool blockedBySmoke(base::Array<base::Ref<Entity>> smokes, double sx, double sy, double tx, double ty);
static bool inAnySmoke(base::Array<base::Ref<Entity>> smokes, double x, double y);
static base::Ref<CollectVisionZonesResult> collectVisionZones(base::Ref<World> world);
static void updateEntityCover(base::Ref<Grid> grid, double tick, base::Ref<Entity> e, base::Array<base::Ref<Entity>> brushes);
static double attachedOwnerId(base::Ref<Entity> e);
static double rawSeenBits(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e, double reach,
                          base::Array<base::Ref<Entity>> smokes, double relayOwner);
static double maskAttachedBits(base::Ref<World> world, base::Ref<Entity> e, double bits);
static void ensureTeamAliases(base::Ref<World> world, base::Ref<Entity> e, base::Array<base::Ref<Entity>> drawn,
                              base::Opt<base::Array<bool>> ownersShown = base::none);

static bool hidesInCover(base::Ref<Entity> e) {
  return e->kind == EntityKind::operative || e->kind == EntityKind::drone || e->kind == EntityKind::neutral;
}

/** True while an Operative's attack or cast keeps cover from hiding it (spec v3 section 7, concealment). */
bool exposedByAct(base::Ref<World> world, base::Ref<Entity> e) {
  return world->tick <= e->exposedUntil;
}

/** The cover patch that hides `e` right now, or -1: none, a kind cover does not hide, or exposed by an act. */
static double hidingCover(base::Ref<World> world, base::Ref<Entity> e) {
  return hidesInCover(e) && !exposedByAct(world, e) ? e->coverId : -1;
}

/**
 * True when an Operative is concealed from the other team right now: no source of the other team sees it, and it
 * is stealthed or camouflaged, or it stands in cover or smoke and did not just attack or cast. Its own team is told
 * this (the "hidden" display); that tells them that some enemy sees the Operative, never which source or where
 * (spec v3 section 7, concealment).
 */
bool hiddenFromEnemies(base::Ref<World> world, base::Ref<Entity> e) {
  if (e->kind != EntityKind::operative || !e->alive || e->removed) return false;
  const double enemyBit = e->team == 0 ? 2 : e->team == 1 ? 1 : 0;
  if (enemyBit == 0 || base::bitAnd(e->seenBy, enemyBit) != 0) return false;
  // Acting ends stealth by itself (statusHooks.ts); stealth bought by the act itself hides from its start.
  if (e->stealth > 0) return true;
  if (exposedByAct(world, e)) return false;
  if (e->coverId != -1) return true;
  for (const auto& sm : world->smokes) {
    if (!sm->alive || sm->removed) continue;
    const double dx = e->x - sm->x;
    const double dy = e->y - sm->y;
    if (dx * dx + dy * dy <= sm->radius * sm->radius) return true;
  }
  return false;
}

static bool readsCover(std::string kind) {
  return kind == "operative" || kind == "drone" || kind == "neutral" || kind == "sensor";
}

/**
 * The one rule by which a vision source sees a point: within its radius, the point not in a cover patch other than
 * the source's own, and line of sight over the wall grid. `targetCover` is the cover patch of what stands at the
 * point (-1 for none or for things cover does not hide). Pure, so that a client draws its fog by the same rule.
 */
bool sourceSees(base::Ref<Grid> grid, double sx, double sy, double radius, double sourceCover, double x, double y, double targetCover) {
  const double dx = sx - x;
  const double dy = sy - y;
  if (dx * dx + dy * dy > radius * radius) return false;
  if (targetCover != -1 && sourceCover != targetCover) return false;
  return lineClear(grid, grid->open, sx, sy, x, y);
}

/** Cover patch an entity counts as standing in for vision: living units and remote eyes (`sensor`) read cover. */
double visionCover(base::Ref<Grid> grid, std::string kind, bool alive, double x, double y) {
  return readsCover(kind) && alive ? coverAt(grid, x, y) : -1;
}

static double maxVision(base::Ref<MatchContext> ctx) {
  return ctx->visionReach;
}

static bool blockedBySmoke(base::Array<base::Ref<Entity>> smokes, double sx, double sy, double tx, double ty) {
  const double segX = tx - sx;
  const double segY = ty - sy;
  const double len2 = segX * segX + segY * segY;
  for (double i = 0; i < smokes.length(); i++) {
    const auto sm = smokes[i];
    const double r2 = sm->radius * sm->radius;
    const double sdx = sx - sm->x;
    const double sdy = sy - sm->y;
    const double tdx = tx - sm->x;
    const double tdy = ty - sm->y;
    // Two units inside the same smoke cloud can still see each other.
    if (sdx * sdx + sdy * sdy <= r2 && tdx * tdx + tdy * tdy <= r2) continue;
    double t = len2 > 0 ? ((sm->x - sx) * segX + (sm->y - sy) * segY) / len2 : 0;
    t = base::max(0, base::min(1, t));
    const double cx = sx + segX * t - sm->x;
    const double cy = sy + segY * t - sm->y;
    if (cx * cx + cy * cy <= r2) return true;
  }
  return false;
}

static bool inAnySmoke(base::Array<base::Ref<Entity>> smokes, double x, double y) {
  for (double i = 0; i < smokes.length(); i++) {
    const auto sm = smokes[i];
    const double dx = x - sm->x;
    const double dy = y - sm->y;
    if (dx * dx + dy * dy <= sm->radius * sm->radius) return true;
  }
  return false;
}

/**
 * True if any vision source of `team` sees the point occupied by `e`. Uses the spatial index of bodies.
 * With `within` above 0 the source must also stand that close (hidden traps).
 */
bool teamSees(base::Ref<MatchContext> ctx, base::Ref<World> world, double team, base::Ref<Entity> e, double reach, double within,
              base::Array<base::Ref<Entity>> smokes) {
  const auto index = world->spatial;
  const auto grid = ctx->grid;
  const double cover = hidingCover(world, e);
  // A unit that just attacked or cast is not hidden by smoke either (spec v3 section 7, concealment).
  const bool smokeHides = smokes.length() > 0 && e->kind != EntityKind::zone && !exposedByAct(world, e);
  const double c0 = bucketCol(index, e->x - reach);
  const double c1 = bucketCol(index, e->x + reach);
  const double r0 = bucketRow(index, e->y - reach);
  const double r1 = bucketRow(index, e->y + reach);
  for (double r = r0; r <= r1; r++) {
    for (double c = c0; c <= c1; c++) {
      const auto bucket = index->buckets[r * index->cols + c];
      const double count = index->counts[r * index->cols + c];
      for (double i = 0; i < count; i++) {
        const auto s = bucket[i];
        if (s->team != team || s->vision <= 0 || !s->alive || s->removed) continue;
        const double dx = s->x - e->x;
        const double dy = s->y - e->y;
        const double d2 = dx * dx + dy * dy;
        // Sensors (s.detects) and vis.true_sight see stealth, camouflage, cover, smoke and hidden traps; structures reveal stealth/camouflage.
        const bool detectsAll = s->detects || (s->trueSight > 0 && d2 <= s->trueSight * s->trueSight);
        const bool seesStealth = detectsAll || s->kind == EntityKind::structure;
        if (e->stealth == 2 && !seesStealth) continue;
        if (e->stealth == 1 && !seesStealth && (s->kind != EntityKind::operative || d2 > e->stealthRadius * e->stealthRadius)) continue;
        if (within > 0 && !detectsAll && d2 > within * within) continue;
        if (smokeHides && !detectsAll && blockedBySmoke(smokes, s->x, s->y, e->x, e->y)) continue;
        if (sourceSees(grid, s->x, s->y, s->vision, detectsAll ? cover : s->coverId, e->x, e->y, cover)) return true;
      }
    }
  }
  return false;
}

namespace {

struct CollectVisionZonesResult {
  base::Array<base::Ref<Entity>> smokes;
  base::Array<base::Ref<Entity>> brushes;
};
CL_FIELDS(CollectVisionZonesResult, smokes, brushes);

}  // namespace

static base::Ref<CollectVisionZonesResult> collectVisionZones(base::Ref<World> world) {
  const base::Array<base::Ref<Entity>> smokes{};
  const base::Array<base::Ref<Entity>> brushes{};
  const auto ws = world->smokes;
  for (double i = 0; i < ws.length(); i++) {
    const auto z = ws[i];
    if (z->alive && !z->removed) smokes.push(z);
  }
  const auto wb = world->brushes;
  for (double i = 0; i < wb.length(); i++) {
    const auto z = wb[i];
    if (z->alive && !z->removed) brushes.push(z);
  }
  return base::make<CollectVisionZonesResult>({.smokes = smokes, .brushes = brushes});
}

static void updateEntityCover(base::Ref<Grid> grid, double tick, base::Ref<Entity> e, base::Array<base::Ref<Entity>> brushes) {
  double cover = visionCover(grid, base::str(e->kind), e->alive, e->x, e->y);
  if (cover == -1 && e->alive && readsCover(base::str(e->kind)) && brushes.length() > 0) {
    for (double b = 0; b < brushes.length(); b++) {
      const auto br = brushes[b];
      const double dx = e->x - br->x;
      const double dy = e->y - br->y;
      if (dx * dx + dy * dy <= br->radius * br->radius) {
        cover = 10000 + br->id;
        break;
      }
    }
  }
  if (cover != e->coverId) {
    e->coverId = cover;
    e->coverSince = tick;
  }
}

static double attachedOwnerId(base::Ref<Entity> e) {
  const auto o = e->obj;
  if (!o) return 0;
  if (e->kind == EntityKind::zone && o->is<ZoneObject>() && o->as<ZoneObject>()->followId != 0) return o->as<ZoneObject>()->followId;
  if (e->kind == EntityKind::sensor && o->is<SensorObject>()) return e->srcId;
  return 0;
}

static double rawSeenBits(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e, double reach,
                          base::Array<base::Ref<Entity>> smokes, double relayOwner) {
  double bits = e->team == 0 ? 1 : e->team == 1 ? 2 : 0;
  if (!e->alive || e->removed) return bits;
  const double within = e->obj && e->obj->is<ZoneObject>() ? e->obj->as<ZoneObject>()->revealRange : 0;
  const double revealed = e->revealed;
  const bool smoked = smokes.length() > 0 && e->kind != EntityKind::zone && !exposedByAct(world, e) && inAnySmoke(smokes, e->x, e->y);
  const double relay = relayOwner >= 0 && e->team != relayOwner && within == 0 && e->stealth == 0 && !smoked && hidingCover(world, e) == -1 &&
                               inRelaySight(ctx, e->x, e->y)
                           ? base::shl(1, relayOwner)
                           : 0;
  if (e->team != 0 && (base::bitAnd(base::bitOr(revealed, relay), 1) != 0 || teamSees(ctx, world, 0, e, reach, within, smokes)))
    bits = base::bitOr(bits, 1);
  if (e->team != 1 && (base::bitAnd(base::bitOr(revealed, relay), 2) != 0 || teamSees(ctx, world, 1, e, reach, within, smokes)))
    bits = base::bitOr(bits, 2);
  return bits;
}

static double maskAttachedBits(base::Ref<World> world, base::Ref<Entity> e, double bits) {
  const double ownerId = attachedOwnerId(e);
  if (ownerId == 0) return bits;
  const auto owner = getEntity(world, ownerId);
  const double ownBit = e->team == 0 ? 1 : e->team == 1 ? 2 : 0;
  if (!owner || !owner->alive || owner->removed) return base::bitAnd(bits, ownBit);
  double masked = bits;
  for (double t = 0; t < 2; t++) {
    if (e->team == t) continue;
    if (!seenByTeam(*owner, t) || isDisguisedFrom(*owner, t)) masked = base::bitAnd(masked, base::bitNot(base::shl(1, t)));
  }
  return masked;
}

/**
 * `drawn`: one list for all entities looked at together (revealIllusion). `ownersShown`: by seat, whether the enemies saw
 * the player's Operative before this tick; absent: as they see it now.
 */
static void ensureTeamAliases(base::Ref<World> world, base::Ref<Entity> e, base::Array<base::Ref<Entity>> drawn,
                              base::Opt<base::Array<bool>> ownersShown) {
  if (!e->alive || e->removed) return;
  if (const double opp = e->team == 0 ? 1 : 0; e->alias[opp] == 0 && seenByTeam(e, opp) && isIllusion(e)) {
    const auto owner = getEntity(world, e->srcId);
    const bool shown = owner && (ownersShown.has() ? (*ownersShown)[owner->seat] : shownAsItself(*owner, opp));
    revealIllusion(world, e, opp, shown, drawn);
    return;
  }
  for (const double team : {0, 1}) {
    if (e->team == team || !seenByTeam(e, team)) continue;
    if (!isDisguisedFrom(e, team))
      grantOwnAlias(world, e, team);
    else if (e->disguiseAlias[team] == 0)
      grantDisguiseAlias(world, e, team);
  }
}

/**
 * Recomputes `coverId` and `seenBy` for a single relocated entity immediately so same-tick events (`emitHeal`,
 * automatic targeting, attached zones) reflect post-relocation visibility rather than stale pre-teleport bits.
 */
void refreshEntityVision(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e) {
  const auto collectVisionZonesResult = collectVisionZones(world);
  const base::Array<base::Ref<Entity>> smokes = collectVisionZonesResult->smokes;
  const base::Array<base::Ref<Entity>> brushes = collectVisionZonesResult->brushes;
  updateEntityCover(ctx->grid, world->tick, e, brushes);
  const double reach = maxVision(ctx);
  e->seenBy = rawSeenBits(ctx, world, e, reach, smokes, world->relay->owner);
  e->seenBy = maskAttachedBits(world, e, e->seenBy);
  const base::Array<base::Ref<Entity>> drawn;
  ensureTeamAliases(world, e, drawn);
  // Keep any following zones or orbiting sensors attached to `e` consistent with `e`'s new visibility.
  const auto list = world->entities;
  for (double i = 0; i < list.length(); i++) {
    const auto a = list[i];
    if (a->removed || attachedOwnerId(a) != e->id) continue;
    a->seenBy = maskAttachedBits(world, a, rawSeenBits(ctx, world, a, reach, smokes, world->relay->owner));
    ensureTeamAliases(world, a, drawn);
  }
}

/**
 * Recomputes `seenBy` for every entity from the positions at the end of the tick, and hands out a team's handle
 * for an entity the first time that team sees it. Expects the spatial index to be current.
 */
void updateVision(base::Ref<MatchContext> ctx, base::Ref<World> world) {
  const auto grid = ctx->grid;
  const auto list = world->entities;
  const double reach = maxVision(ctx);
  const auto collectVisionZonesResult = collectVisionZones(world);
  const base::Array<base::Ref<Entity>> smokes = collectVisionZonesResult->smokes;
  const base::Array<base::Ref<Entity>> brushes = collectVisionZonesResult->brushes;
  for (double i = 0; i < list.length(); i++) updateEntityCover(grid, world->tick, list[i], brushes);
  const auto ownersShown = world->players.map([&](base::Ref<Player> p) {
    const auto owner = getEntity(world, p->entityId);
    return owner && shownAsItself(*owner, p->team == 0 ? 1 : 0);
  });
  // The Relay (M5): its holder sees everything that stands in the trench area and is not hidden. Cover, stealth
  // and smoke hide from it as they do from any source outside the patch, and it does not reveal hidden traps.
  const double relayOwner = world->relay->owner;
  for (double i = 0; i < list.length(); i++) {
    const auto e = list[i];
    e->seenBy = rawSeenBits(ctx, world, e, reach, smokes, relayOwner);
  }
  // Mask attached world objects (following auras, orbiting sensors) to their owner's visibility and disguise state
  // BEFORE granting enemy aliases so hidden attached objects never advance the opponent's handle counter.
  const base::Array<base::Ref<Entity>> drawn;
  for (double i = 0; i < list.length(); i++) {
    const auto e = list[i];
    e->seenBy = maskAttachedBits(world, e, e->seenBy);
    ensureTeamAliases(world, e, drawn, ownersShown);
  }
  restoreRosterAliases(world);
}

}  // namespace cl::sim
