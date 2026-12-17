// Deriving current stats and status flags for dirty entities in O(dirty + statuses).
import { cooldownTicks } from "../content/rules.ts";
import type { Entity } from "../types.ts";
import {
  CC_AIRBORNE,
  CC_BLIND,
  CC_BREAK,
  CC_CHARM,
  CC_DISARM,
  CC_FEAR,
  CC_GROUND,
  CC_POLYMORPH,
  CC_ROOT,
  CC_SLEEP,
  CC_STUN,
  CC_SUPPRESS,
  CC_TAUNT,
  PROT_CC_IMMUNE,
  PROT_EVASION,
  PROT_HEALTH_FLOOR,
  PROT_INVULNERABLE,
  PROT_SPELL_SHIELD,
  PROT_STASIS,
  PROT_UNTARGETABLE,
  TEAM_NEUTRAL,
} from "../types.ts";
import { clearDisguiseAliases, getEntity } from "../world/entity.ts";
import type { Rt, Status } from "./types.ts";
import { CC_SILENCE, CC_VULNERABLE } from "./types.ts";
import { HARD_CC_UPTIME_KINDS, trimUptimeAt } from "./uptime.ts";

function deriveFromList(rt: Rt, e: Entity, list: Status[], filterTarget: boolean, skipStandingDaemon: boolean): boolean {
  let slow = 0;
  let haste = 0;
  let cc = 0;
  let prot = 0;
  let dmgRedPct = 0;
  let dmgRedFlat = 0;
  let hpFloor = 0;
  let healCut = 0;
  let stealth = 0;
  let stealthRadius = Infinity;
  let trueSight = 0;
  let disguise = "";
  let terrainPass = false;
  let shield = 0;
  let weaponPower = 0;
  let compute = 0;
  let plating = 0;
  let firewall = 0;
  let fireRate = 0;
  let regen = 0;
  let revealed = 0;
  let resBoost = 0;
  let rechargeBoost = 0;
  let lsAtk = 0;
  let lsProg = 0;
  let lsDaemon = 0;
  let lsDot = 0;
  let count = 0;
  let seenBreak = false;
  let usedStandingDaemon = false;
  let hasActiveImmunity = false;
  let hasActiveHardCc = false;
  let monsterTeam: Entity["team"] = TEAM_NEUTRAL;

  for (let i = 0; i < list.length; i++) {
    const s = list[i];
    if (filterTarget && s.targetId !== e.id) continue;
    count++;
    const isOwnStandingDaemon = s.exec.standing && s.exec.kind === "daemon" && s.exec.ownerId === e.id;
    if (isOwnStandingDaemon) {
      if (skipStandingDaemon || seenBreak) continue;
      usedStandingDaemon = true;
    }
    const isHostile = s.exec.team !== e.team;
    if (s.kind === "invulnerable" || s.kind === "untargetable" || s.kind === "health_floor" || s.kind === "reviving" || (s.kind === "stasis" && !isHostile)) {
      hasActiveImmunity = true;
    }
    if (isHostile && (HARD_CC_UPTIME_KINDS.has(s.kind) || s.kind === "stasis")) {
      hasActiveHardCc = true;
    }
    switch (s.kind) {
      case "slow":
        if (s.value > slow) slow = s.value;
        break;
      case "haste":
        if (s.value > haste) haste = s.value;
        break;
      case "stun":
        cc |= CC_STUN;
        break;
      case "root":
        cc |= CC_ROOT;
        break;
      case "airborne":
        cc |= CC_AIRBORNE;
        break;
      case "shield":
        shield += s.value;
        break;
      case "reveal":
        // Value 2: the owner gave itself away (vis.reveal inside del.self), so it is the other team that sees.
        revealed |= 1 << (s.value === 2 ? 1 - s.exec.team : s.exec.team);
        break;
      case "silence":
        cc |= CC_SILENCE;
        break;
      case "vulnerable":
        cc |= CC_VULNERABLE;
        break;
      case "lifesteal": {
        const src = s.stat;
        if (src.includes("basicAttack")) lsAtk += s.value;
        if (src.includes("program")) lsProg += s.value;
        if (src.includes("daemon")) lsDaemon += s.value;
        if (src.includes("dot")) lsDot += s.value;
        break;
      }
      case "buff":
      case "debuff": {
        const v = s.kind === "buff" ? s.value : -s.value;
        if (s.stat === "weaponPower") weaponPower += v;
        else if (s.stat === "compute") compute += v;
        else if (s.stat === "plating") plating += v;
        else if (s.stat === "firewall") firewall += v;
        else if (s.stat === "fireRate") fireRate += v;
        else if (s.stat === "regen") regen += v;
        // Boost shares from st.boost (programs/blocks/obj.ts).
        else if (s.stat === "resourceRegen") resBoost += v;
        else if (s.stat === "recharge") rechargeBoost += v;
        break;
      }
      case "spell_shield":
        if (s.value > 0 || (s.stacks > 0 && s.next === rt.world.tick)) prot |= PROT_SPELL_SHIELD;
        break;
      case "stasis":
      case "reviving":
        prot |= PROT_STASIS | PROT_INVULNERABLE | PROT_UNTARGETABLE;
        break;
      case "time_stop":
        cc |= CC_STUN;
        break;
      case "invulnerable":
        prot |= PROT_INVULNERABLE;
        break;
      case "untargetable":
        prot |= PROT_UNTARGETABLE;
        break;
      case "damage_reduction":
        if (s.stat === "flat") dmgRedFlat += s.value;
        else if (s.value > dmgRedPct) dmgRedPct = s.value;
        break;
      case "health_floor":
        prot |= PROT_HEALTH_FLOOR;
        if (s.value > hpFloor) hpFloor = s.value;
        break;
      case "evasion":
        if (s.value >= 0) prot |= PROT_EVASION;
        break;
      case "cc_immune":
        prot |= PROT_CC_IMMUNE;
        break;
      case "taunt":
      case "forced_attack":
        cc |= CC_TAUNT;
        break;
      case "commandeer":
        monsterTeam = s.exec.team;
        break;
      case "fear":
        cc |= CC_FEAR;
        if (s.value > slow) slow = s.value;
        break;
      case "charm":
        cc |= CC_CHARM;
        if (s.value > slow) slow = s.value;
        break;
      case "blind":
        cc |= CC_BLIND;
        break;
      case "disarm":
        cc |= CC_DISARM;
        break;
      case "sleep":
        cc |= CC_SLEEP;
        break;
      case "suppress":
        cc |= CC_SUPPRESS;
        break;
      case "ground":
        cc |= CC_GROUND;
        break;
      case "polymorph":
        cc |= CC_POLYMORPH;
        if (s.value > slow) slow = s.value;
        break;
      case "break":
        cc |= CC_BREAK;
        seenBreak = true;
        break;
      case "heal_reduction":
        if (s.value > healCut) healCut = s.value;
        break;
      case "stealth":
        stealth = 2;
        break;
      case "camouflage":
        if (stealth < 2) stealth = 1;
        if (s.value < stealthRadius) stealthRadius = s.value;
        break;
      case "true_sight":
        if (s.value > trueSight) trueSight = s.value;
        break;
      case "disguise":
        disguise = s.stat;
        break;
      case "terrain_pass":
        terrainPass = true;
        break;
      default:
        break;
    }
  }
  // If cc.break appeared after an own standing Daemon status in list order, redo once skipping standing Daemons.
  if (!skipStandingDaemon && seenBreak && usedStandingDaemon) return true;

  e.statusCount = count;
  if (e.kind === "neutral" && e.campId >= 0 && e.team !== monsterTeam) {
    e.team = monsterTeam;
    e.targetId = 0;
  }
  e.cc = cc;
  e.prot = prot;
  e.dmgRedPct = Math.min(0.8, Math.max(0, dmgRedPct));
  e.dmgRedFlat = Math.max(0, dmgRedFlat);
  e.hpFloor = Math.min(0.5, Math.max(0, hpFloor));
  e.healCut = Math.min(0.85, Math.max(0, healCut));
  e.stealth = stealth;
  e.stealthRadius = stealth === 1 && stealthRadius < Infinity ? stealthRadius : 0;
  e.trueSight = trueSight;
  if (e.disguise !== "" && disguise === "") clearDisguiseAliases(rt.world, e);
  e.disguise = disguise;
  e.terrainPass = terrainPass;
  e.shield = shield;
  e.revealed = revealed;
  e.resBoost = Math.max(0, resBoost);
  // Cap total recharge acceleration at +125% (2.25x recharge speed) so stacked haste and boosts stay bounded.
  e.rechargeBoost = Math.min(1.25, Math.max(0, e.baseRechargeHaste + rechargeBoost));
  const lr = rt.ctx.rules.lifesteal;
  e.lifestealAtk = Math.min(0.8, Math.max(0, e.baseLifesteal * lr.basicAttack + lsAtk));
  e.lifestealProg = Math.min(0.8, Math.max(0, e.baseLifesteal * lr.program + lsProg));
  e.lifestealDaemon = Math.min(0.8, Math.max(0, e.baseLifesteal * lr.daemon + lsDaemon));
  e.lifestealDot = Math.min(0.8, Math.max(0, e.baseLifesteal * lr.dot + lsDot));
  // The sortie out of the own base counts as a haste: the strongest haste applies, they do not add up.
  // What is derived in this step moves the unit in the next one, hence tick + 1.
  if (rt.world.tick + 1 < e.sortieUntil && rt.ctx.rules.sortie.haste > haste) haste = rt.ctx.rules.sortie.haste;
  e.speed = e.baseSpeed * (1 - Math.min(0.95, slow)) * (1 + haste);
  // Disguised Operatives move no faster than the mimicked Drone archetype so velocity never betrays the disguise.
  if (disguise !== "") {
    const types = rt.ctx.rules.drones.types as Record<string, { speed: number } | undefined>;
    const droneRule = types[disguise] ?? rt.ctx.rules.drones.types.melee;
    if (droneRule && e.speed > droneRule.speed) e.speed = droneRule.speed;
  }
  // Trim future reserved uptime ticks when a protected status ended early (e.g., stealth broke on attack or CC cleansed).
  const now = rt.world.tick;
  if (!hasActiveImmunity && e.uptime.immunity) trimUptimeAt(e, "immunity", now);
  if (stealth < 2 && e.uptime.stealth) trimUptimeAt(e, "stealth", now);
  if (trueSight <= 0 && e.uptime.true_sight) trimUptimeAt(e, "true_sight", now);
  if (dmgRedPct <= 0 && dmgRedFlat <= 0 && e.uptime.damage_reduction) trimUptimeAt(e, "damage_reduction", now);
  if (!hasActiveHardCc && e.uptime.cc_received) trimUptimeAt(e, "cc_received", now);
  e.atkDamage = Math.max(0, e.baseAtkDamage + weaponPower);
  e.compute = Math.max(0, e.baseCompute + compute);
  e.plating = e.basePlating + plating;
  e.firewall = e.baseFirewall + firewall;
  e.regen = Math.max(0, e.baseRegen + regen);
  // Structures keep the attack interval their own rules set (the Core's changes with its Gates).
  if (e.kind !== "structure" && e.baseAps > 0) {
    e.atkCooldown = cooldownTicks(rt.ctx.rules.tickRate, Math.max(0.1, e.baseAps + fireRate));
  }
  return false;
}

/** Derives a unit's current stats and flags from its base stats and its statuses. */
export function deriveStats(rt: Rt, e: Entity): void {
  const list = rt.world.statuses;
  if (deriveFromList(rt, e, list, true, false)) deriveFromList(rt, e, list, true, true);
}

const EMPTY_STATUSES: Status[] = [];

/** Derives the stats of every unit whose statuses changed. Uses one linear status pass when several units are dirty. */
export function flushDirty(rt: Rt): void {
  const d = rt.world.statusDirty;
  if (d.length === 0) return;
  if (d.length === 1) {
    const e = getEntity(rt.world, d[0]);
    d.length = 0;
    if (e) deriveStats(rt, e);
    return;
  }
  // Id order, so that nothing depends on the order in which statuses were touched.
  d.sort((a, b) => a - b);
  if (d.length <= 2) {
    for (let i = 0; i < d.length; i++) {
      const e = getEntity(rt.world, d[i]);
      if (e) deriveStats(rt, e);
    }
    d.length = 0;
    return;
  }
  const byTarget = new Map<number, Status[]>();
  for (let i = 0; i < d.length; i++) byTarget.set(d[i], []);
  const list = rt.world.statuses;
  for (let i = 0; i < list.length; i++) {
    const bucket = byTarget.get(list[i].targetId);
    if (bucket !== undefined) bucket.push(list[i]);
  }
  for (let i = 0; i < d.length; i++) {
    const e = getEntity(rt.world, d[i]);
    if (!e) continue;
    const mine = byTarget.get(d[i]) ?? EMPTY_STATUSES;
    if (deriveFromList(rt, e, mine, false, false)) deriveFromList(rt, e, mine, false, true);
  }
  d.length = 0;
}
