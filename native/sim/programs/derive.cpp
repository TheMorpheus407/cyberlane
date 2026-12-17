// Deriving current stats and status flags for dirty entities in O(dirty + statuses).
#include "sim/programs/derive.h"

#include "sim/content/rules.h"
#include "sim/context.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/programs/uptime.h"
#include "sim/types.h"
#include "sim/world/entity.h"

namespace cl::sim {

static bool deriveFromList(base::Ref<Rt> rt, base::Ref<Entity> e, base::Array<base::Ref<Status>> list, bool filterTarget, bool skipStandingDaemon);
static base::Array<base::Ref<Status>> EMPTY_STATUSES();

static bool deriveFromList(base::Ref<Rt> rt, base::Ref<Entity> e, base::Array<base::Ref<Status>> list, bool filterTarget, bool skipStandingDaemon) {
  double slow = 0;
  double haste = 0;
  double cc = 0;
  double prot = 0;
  double dmgRedPct = 0;
  double dmgRedFlat = 0;
  double hpFloor = 0;
  double healCut = 0;
  double stealth = 0;
  double stealthRadius = base::Infinity;
  double trueSight = 0;
  std::string disguise = "";
  bool terrainPass = false;
  double shield = 0;
  double weaponPower = 0;
  double compute = 0;
  double plating = 0;
  double firewall = 0;
  double fireRate = 0;
  double regen = 0;
  double revealed = 0;
  double resBoost = 0;
  double rechargeBoost = 0;
  double lsAtk = 0;
  double lsProg = 0;
  double lsDaemon = 0;
  double lsDot = 0;
  double count = 0;
  bool seenBreak = false;
  bool usedStandingDaemon = false;
  bool hasActiveImmunity = false;
  bool hasActiveHardCc = false;
  Team monsterTeam = TEAM_NEUTRAL;

  for (double i = 0; i < list.length(); i++) {
    const auto s = list[i];
    if (filterTarget && s->targetId != e->id) continue;
    count++;
    const auto isOwnStandingDaemon = s->exec->standing && s->exec->kind == ExecKind::daemon && s->exec->ownerId == e->id;
    if (isOwnStandingDaemon) {
      if (skipStandingDaemon || seenBreak) continue;
      usedStandingDaemon = true;
    }
    const auto isHostile = s->exec->team != e->team;
    if (s->kind == StatusKind::invulnerable || s->kind == StatusKind::untargetable || s->kind == StatusKind::health_floor ||
        s->kind == StatusKind::reviving || (s->kind == StatusKind::stasis && !isHostile)) {
      hasActiveImmunity = true;
    }
    if (isHostile && (HARD_CC_UPTIME_KINDS().has(s->kind) || s->kind == StatusKind::stasis)) {
      hasActiveHardCc = true;
    }
    switch (s->kind) {
      case StatusKind::slow:
        if (s->value > slow) slow = s->value;
        break;
      case StatusKind::haste:
        if (s->value > haste) haste = s->value;
        break;
      case StatusKind::stun:
        cc = base::bitOr(cc, CC_STUN);
        break;
      case StatusKind::root:
        cc = base::bitOr(cc, CC_ROOT);
        break;
      case StatusKind::airborne:
        cc = base::bitOr(cc, CC_AIRBORNE);
        break;
      case StatusKind::shield:
        shield += s->value;
        break;
      case StatusKind::reveal:
        // Value 2: the owner gave itself away (vis.reveal inside del.self), so it is the other team that sees.
        revealed = base::bitOr(revealed, base::shl(1, s->value == 2 ? 1 - s->exec->team : s->exec->team));
        break;
      case StatusKind::silence:
        cc = base::bitOr(cc, CC_SILENCE);
        break;
      case StatusKind::vulnerable:
        cc = base::bitOr(cc, CC_VULNERABLE);
        break;
      case StatusKind::lifesteal: {
        const auto src = s->stat;
        if (base::includes(src, "basicAttack")) lsAtk += s->value;
        if (base::includes(src, "program")) lsProg += s->value;
        if (base::includes(src, "daemon")) lsDaemon += s->value;
        if (base::includes(src, "dot")) lsDot += s->value;
        break;
      }
      case StatusKind::buff:
      case StatusKind::debuff: {
        const auto v = s->kind == StatusKind::buff ? s->value : -s->value;
        if (s->stat == "weaponPower")
          weaponPower += v;
        else if (s->stat == "compute")
          compute += v;
        else if (s->stat == "plating")
          plating += v;
        else if (s->stat == "firewall")
          firewall += v;
        else if (s->stat == "fireRate")
          fireRate += v;
        else if (s->stat == "regen")
          regen += v;
        // Boost shares from st.boost (programs/blocks/obj.ts).
        else if (s->stat == "resourceRegen")
          resBoost += v;
        else if (s->stat == "recharge")
          rechargeBoost += v;
        break;
      }
      case StatusKind::spell_shield:
        if (s->value > 0 || (s->stacks > 0 && s->next == rt->world->tick)) prot = base::bitOr(prot, PROT_SPELL_SHIELD);
        break;
      case StatusKind::stasis:
      case StatusKind::reviving:
        prot = base::bitOr(prot, base::bitOr(base::bitOr(PROT_STASIS, PROT_INVULNERABLE), PROT_UNTARGETABLE));
        break;
      case StatusKind::time_stop:
        cc = base::bitOr(cc, CC_STUN);
        break;
      case StatusKind::invulnerable:
        prot = base::bitOr(prot, PROT_INVULNERABLE);
        break;
      case StatusKind::untargetable:
        prot = base::bitOr(prot, PROT_UNTARGETABLE);
        break;
      case StatusKind::damage_reduction:
        if (s->stat == "flat")
          dmgRedFlat += s->value;
        else if (s->value > dmgRedPct)
          dmgRedPct = s->value;
        break;
      case StatusKind::health_floor:
        prot = base::bitOr(prot, PROT_HEALTH_FLOOR);
        if (s->value > hpFloor) hpFloor = s->value;
        break;
      case StatusKind::evasion:
        if (s->value >= 0) prot = base::bitOr(prot, PROT_EVASION);
        break;
      case StatusKind::cc_immune:
        prot = base::bitOr(prot, PROT_CC_IMMUNE);
        break;
      case StatusKind::taunt:
      case StatusKind::forced_attack:
        cc = base::bitOr(cc, CC_TAUNT);
        break;
      case StatusKind::commandeer:
        monsterTeam = s->exec->team;
        break;
      case StatusKind::fear:
        cc = base::bitOr(cc, CC_FEAR);
        if (s->value > slow) slow = s->value;
        break;
      case StatusKind::charm:
        cc = base::bitOr(cc, CC_CHARM);
        if (s->value > slow) slow = s->value;
        break;
      case StatusKind::blind:
        cc = base::bitOr(cc, CC_BLIND);
        break;
      case StatusKind::disarm:
        cc = base::bitOr(cc, CC_DISARM);
        break;
      case StatusKind::sleep:
        cc = base::bitOr(cc, CC_SLEEP);
        break;
      case StatusKind::suppress:
        cc = base::bitOr(cc, CC_SUPPRESS);
        break;
      case StatusKind::ground:
        cc = base::bitOr(cc, CC_GROUND);
        break;
      case StatusKind::polymorph:
        cc = base::bitOr(cc, CC_POLYMORPH);
        if (s->value > slow) slow = s->value;
        break;
      case StatusKind::break_:
        cc = base::bitOr(cc, CC_BREAK);
        seenBreak = true;
        break;
      case StatusKind::heal_reduction:
        if (s->value > healCut) healCut = s->value;
        break;
      case StatusKind::stealth:
        stealth = 2;
        break;
      case StatusKind::camouflage:
        if (stealth < 2) stealth = 1;
        if (s->value < stealthRadius) stealthRadius = s->value;
        break;
      case StatusKind::true_sight:
        if (s->value > trueSight) trueSight = s->value;
        break;
      case StatusKind::disguise:
        disguise = s->stat;
        break;
      case StatusKind::terrain_pass:
        terrainPass = true;
        break;
      default:
        break;
    }
  }
  // If cc.break appeared after an own standing Daemon status in list order, redo once skipping standing Daemons.
  if (!skipStandingDaemon && seenBreak && usedStandingDaemon) return true;

  e->statusCount = count;
  if (e->kind == EntityKind::neutral && e->campId >= 0 && e->team != monsterTeam) {
    e->team = monsterTeam;
    e->targetId = 0;
  }
  e->cc = cc;
  e->prot = prot;
  e->dmgRedPct = base::min(0.8, base::max(0, dmgRedPct));
  e->dmgRedFlat = base::max(0, dmgRedFlat);
  e->hpFloor = base::min(0.5, base::max(0, hpFloor));
  e->healCut = base::min(0.85, base::max(0, healCut));
  e->stealth = stealth;
  e->stealthRadius = stealth == 1 && stealthRadius < base::Infinity ? stealthRadius : 0;
  e->trueSight = trueSight;
  if (e->disguise != "" && disguise == "") clearDisguiseAliases(rt->world, e);
  e->disguise = disguise;
  e->terrainPass = terrainPass;
  e->shield = shield;
  e->revealed = revealed;
  e->resBoost = base::max(0, resBoost);
  // Cap total recharge acceleration at +125% (2.25x recharge speed) so stacked haste and boosts stay bounded.
  e->rechargeBoost = base::min(1.25, base::max(0, e->baseRechargeHaste + rechargeBoost));
  const auto lr = rt->ctx->rules->lifesteal;
  e->lifestealAtk = base::min(0.8, base::max(0, e->baseLifesteal * lr->basicAttack + lsAtk));
  e->lifestealProg = base::min(0.8, base::max(0, e->baseLifesteal * lr->program + lsProg));
  e->lifestealDaemon = base::min(0.8, base::max(0, e->baseLifesteal * lr->daemon + lsDaemon));
  e->lifestealDot = base::min(0.8, base::max(0, e->baseLifesteal * lr->dot + lsDot));
  // The sortie out of the own base counts as a haste: the strongest haste applies, they do not add up.
  // What is derived in this step moves the unit in the next one, hence tick + 1.
  if (rt->world->tick + 1 < e->sortieUntil && rt->ctx->rules->sortie->haste > haste) haste = rt->ctx->rules->sortie->haste;
  e->speed = e->baseSpeed * (1 - base::min(0.95, slow)) * (1 + haste);
  // Disguised Operatives move no faster than the mimicked Drone archetype so velocity never betrays the disguise.
  if (disguise != "") {
    const auto types = rt->ctx->rules->drones->types;
    const auto key = base::enumFrom<DroneType>(disguise);
    const base::Opt<base::Ref<DroneRules>> match = key.has() ? types.get(*key) : base::none;
    const auto droneRule = match ? match : rt->ctx->rules->drones->types.get(DroneType::melee);
    if (droneRule && e->speed > droneRule->speed) e->speed = droneRule->speed;
  }
  // Trim future reserved uptime ticks when a protected status ended early (e.g., stealth broke on attack or CC cleansed).
  const auto now = rt->world->tick;
  if (!hasActiveImmunity && e->uptime.has(UptimeBucket::immunity)) trimUptimeAt(e, UptimeBucket::immunity, now);
  if (stealth < 2 && e->uptime.has(UptimeBucket::stealth)) trimUptimeAt(e, UptimeBucket::stealth, now);
  if (trueSight <= 0 && e->uptime.has(UptimeBucket::true_sight)) trimUptimeAt(e, UptimeBucket::true_sight, now);
  if (dmgRedPct <= 0 && dmgRedFlat <= 0 && e->uptime.has(UptimeBucket::damage_reduction)) trimUptimeAt(e, UptimeBucket::damage_reduction, now);
  if (!hasActiveHardCc && e->uptime.has(UptimeBucket::cc_received)) trimUptimeAt(e, UptimeBucket::cc_received, now);
  e->atkDamage = base::max(0, e->baseAtkDamage + weaponPower);
  e->compute = base::max(0, e->baseCompute + compute);
  e->plating = e->basePlating + plating;
  e->firewall = e->baseFirewall + firewall;
  e->regen = base::max(0, e->baseRegen + regen);
  // Structures keep the attack interval their own rules set (the Core's changes with its Gates).
  if (e->kind != EntityKind::structure && e->baseAps > 0) {
    e->atkCooldown = cooldownTicks(rt->ctx->rules->tickRate, base::max(0.1, e->baseAps + fireRate));
  }
  return false;
}

/** Derives a unit's current stats and flags from its base stats and its statuses. */
void deriveStats(base::Ref<Rt> rt, base::Ref<Entity> e) {
  const auto list = rt->world->statuses;
  if (deriveFromList(rt, e, list, true, false)) deriveFromList(rt, e, list, true, true);
}

static base::Array<base::Ref<Status>> EMPTY_STATUSES() {
  static thread_local const base::Array<base::Ref<Status>> value = {};
  return value;
}

/** Derives the stats of every unit whose statuses changed. Uses one linear status pass when several units are dirty. */
void flushDirty(base::Ref<Rt> rt) {
  const auto d = rt->world->statusDirty;
  if (d.length() == 0) return;
  if (d.length() == 1) {
    const auto e = getEntity(rt->world, d[0]);
    d.setLength(0);
    if (e) deriveStats(rt, *e);
    return;
  }
  // Id order, so that nothing depends on the order in which statuses were touched.
  d.sort([](double a, double b) { return a - b; });
  if (d.length() <= 2) {
    for (double i = 0; i < d.length(); i++) {
      const auto e = getEntity(rt->world, d[i]);
      if (e) deriveStats(rt, *e);
    }
    d.setLength(0);
    return;
  }
  const base::Map<double, base::Array<base::Ref<Status>>> byTarget;
  for (double i = 0; i < d.length(); i++) byTarget.set(d[i], {});
  const auto list = rt->world->statuses;
  for (double i = 0; i < list.length(); i++) {
    const auto bucket = byTarget.get(list[i]->targetId);
    if (bucket) bucket->push(list[i]);
  }
  for (double i = 0; i < d.length(); i++) {
    const auto e = getEntity(rt->world, d[i]);
    if (!e) continue;
    const auto mine = byTarget.get(d[i]).orElse(EMPTY_STATUSES());
    if (deriveFromList(rt, *e, mine, false, false)) deriveFromList(rt, *e, mine, false, true);
  }
  d.setLength(0);
}

}  // namespace cl::sim
