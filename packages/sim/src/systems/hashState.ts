// Hash of the world state. Covers everything that influences the future of the match; derived data (spatial
// index, search buffers) and the event lists of the window are left out.
import { createHasher } from "../math/hash.ts";
import { UPTIME_BUCKETS } from "../programs/uptime.ts";
import type { World } from "../types.ts";

export function hashWorld(world: World): string {
  const h = createHasher();
  h.int(world.tick);
  h.int(world.seed);
  h.int(world.nextId);
  h.int(world.winner);
  h.int(world.endTick);
  h.int(world.entities.length);
  for (const e of world.entities) {
    h.int(e.id);
    h.str(e.kind);
    h.str(e.subtype);
    h.int(e.team);
    h.num(e.x);
    h.num(e.y);
    h.num(e.prevX);
    h.num(e.prevY);
    h.num(e.facingX);
    h.num(e.facingY);
    h.num(e.radius);
    h.bool(e.alive);
    h.bool(e.removed);
    h.bool(e.inert);
    h.bool(e.detects);
    h.int(e.alias[0]);
    h.int(e.alias[1]);
    h.int(e.seenBy);
    h.int(e.coverId);
    h.num(e.hp);
    h.num(e.maxHp);
    h.num(e.plating);
    h.num(e.firewall);
    h.bool(e.vulnerable);
    h.num(e.speed);
    h.num(e.baseSpeed);
    h.num(e.baseAtkDamage);
    h.num(e.baseAps);
    h.num(e.basePlating);
    h.num(e.baseFirewall);
    h.num(e.baseRegen);
    h.num(e.baseCompute);
    h.str(e.atkType);
    h.int(e.path.length);
    for (let i = e.pathIdx; i < e.path.length; i++) h.num(e.path[i]);
    h.int(e.pathIdx);
    h.num(e.goalX);
    h.num(e.goalY);
    h.int(e.stuck);
    h.num(e.atkDamage);
    h.int(e.atkCooldown);
    h.int(e.atkReadyTick);
    h.int(e.swingTarget);
    h.int(e.targetId);
    h.int(e.thinkTick);
    h.int(e.order);
    h.bool(e.allowOwn);
    h.bool(e.keepAttacking);
    h.int(e.respawnTick);
    h.int(e.chaseTick);
    h.num(e.chaseX);
    h.num(e.chaseY);
    h.int(e.lane);
    h.int(e.routeIdx);
    h.bool(e.prefersStructures);
    h.int(e.reward);
    h.int(e.restoreTick);
    h.int(e.aggroId);
    h.int(e.aggroUntil);
    h.int(e.campId);
    h.num(e.homeX);
    h.num(e.homeY);
    h.int(e.srcId);
    h.int(e.expireTick);
    h.int(e.aliveSince);
    if (e.kind === "pickup") {
      h.int(e.buffUntil);
      h.int(e.originTeam);
    }
    if (e.payload) {
      h.num(e.payload.amount);
      h.int(e.payload.attackerId);
      h.int(e.payload.attackerSeat);
      h.int(e.payload.critical ? 1 : 0);
      h.int(e.payload.riders ? e.payload.riders.length : 0);
    }
    // Programs (M3). Units without anything going on are the common case and cost four words.
    h.int(e.statusCount);
    h.int(e.cc);
    h.int(e.dispTicks);
    h.int(e.busyUntil);
    if (e.kind === "operative") {
      h.bool(e.amActive);
      h.int(e.orderSeq);
      h.int(e.castSeq);
      if (e.amActive) {
        h.num(e.amX);
        h.num(e.amY);
      }
      h.bool(e.hold);
      h.bool(e.selfTarget);
      h.bool(e.guardPlaced);
      if (e.guardPlaced) {
        h.num(e.guardX);
        h.num(e.guardY);
      }
      h.int(e.guardTick);
      h.num(e.bw);
      h.num(e.en);
      h.num(e.bwMax);
      h.num(e.enMax);
      h.num(e.bwRegen);
      h.num(e.enRegen);
      h.num(e.compute);
      h.num(e.regen);
      h.num(e.atkRange);
      h.num(e.projSpeed);
      h.num(e.vision);
      h.num(e.resilience);
      h.num(e.baseLifesteal);
      h.num(e.critChance);
      h.num(e.critAcc);
      h.num(e.kineticPen);
      h.num(e.techPen);
      h.num(e.healPower);
      h.num(e.baseRechargeHaste);
      h.int(e.hurtTick);
      h.int(e.stillSince);
      h.int(e.sortieUntil);
      h.int(e.history.length);
      for (let i = 0; i < e.history.length; i++) h.num(e.history[i]);
      h.int(e.coverSince);
    }
    if (e.dispTicks > 0) {
      h.num(e.dispVX);
      h.num(e.dispVY);
      h.int(e.dispKind);
    }
    h.bool(e.isSummon);
    h.int(e.stealth);
    h.num(e.stealthRadius);
    h.num(e.trueSight);
    h.str(e.disguise);
    h.int(e.disguiseAlias[0]);
    h.int(e.disguiseAlias[1]);
    h.bool(e.terrainPass);
    h.int(e.revealed);
    h.int(e.exposedUntil);
    h.num(e.shield);
    h.int(e.prot);
    h.num(e.dmgRedPct);
    h.num(e.dmgRedFlat);
    h.num(e.hpFloor);
    h.num(e.healCut);
    h.num(e.resBoost);
    h.num(e.rechargeBoost);
    h.num(e.lifestealAtk);
    h.num(e.lifestealProg);
    h.num(e.lifestealDaemon);
    h.num(e.lifestealDot);
    for (let bi = 0; bi < UPTIME_BUCKETS.length; bi++) {
      const ivs = e.uptime[UPTIME_BUCKETS[bi]];
      h.int(ivs ? ivs.length : 0);
      if (ivs) for (let ui = 0; ui < ivs.length; ui++) h.int(ivs[ui]);
    }
    const o = e.obj;
    if (o !== null) {
      h.str(o.type);
      h.int(o.exec.id);
      h.int(o.node);
      if (o.type === "shot") {
        h.num(o.vx);
        h.num(o.vy);
        h.num(o.speed);
        h.num(o.left);
        h.num(o.travelled);
        h.int(o.hitsLeft);
        h.int(o.hits.length);
        for (let hi = 0; hi < o.hits.length; hi++) h.int(o.hits[hi]);
        h.num(o.falloff);
        h.bool(o.returns);
        h.int(o.backHits);
        h.num(o.backMul);
        h.num(o.c.mul);
        h.num(o.c.dist);
        h.int(o.c.stacks);
        h.bool(o.returning);
        h.bool(o.bouncesLeft !== undefined);
        h.int(o.bouncesLeft ?? -1);
        h.num(o.bounceRange ?? -1);
        h.bool(o.stickDelay !== undefined);
        h.num(o.stickDelay ?? -1);
        h.int(o.stickNode ?? -1);
        h.bool(o.grapple === true);
        h.bool(o.grappleTerrain === true);
        h.num(o.grapplePullSpeed ?? 0);
      } else if (o.type === "homing") {
        h.int(o.until);
        h.num(o.c.mul);
        h.num(o.c.dist);
        h.int(o.c.stacks);
      } else if (o.type === "zone") {
        h.str(o.mode);
        h.int(o.until);
        h.int(o.next);
        h.int(o.interval);
        h.int(o.followId);
        h.num(o.revealRange);
        h.bool(o.hp !== undefined);
        h.num(o.hp ?? -1);
        h.bool(o.destX !== undefined);
        h.num(o.destX ?? 0);
        h.bool(o.destY !== undefined);
        h.num(o.destY ?? 0);
        h.bool(o.bothTeams === true);
        h.str(o.pickupWho ?? "");
        h.str(o.stopsMove ?? "");
        h.str(o.stopsShots ?? "");
        h.int(o.blocked ? o.blocked.length : 0);
        if (o.blocked) for (let bi = 0; bi < o.blocked.length; bi++) h.int(o.blocked[bi]);
      } else if (o.type === "sensor") {
        h.num(o.phase);
        h.num(o.distance);
        h.num(o.turn);
        h.num(o.speed);
      } else if (o.type === "summon") {
        h.str(o.role);
        h.int(o.until);
        h.num(o.damageTakenMul ?? 1);
        h.bool(o.illusion !== undefined);
        if (o.illusion !== undefined) {
          h.int(o.illusion.seat);
          h.num(o.illusion.maxHp);
          h.num(o.illusion.hpFrac);
          h.num(o.illusion.radius);
          h.int(o.illusion.buffs.length);
          for (let bi = 0; bi < o.illusion.buffs.length; bi++) {
            h.str(o.illusion.buffs[bi].name);
            h.int(o.illusion.buffs[bi].until);
          }
        }
      } else if (o.type === "ward") {
        h.int(o.until);
      }
    }
  }
  h.int(world.nextExecId);
  h.int(world.nextStatusId);
  h.int(world.statuses.length);
  for (const s of world.statuses) {
    h.int(s.id);
    h.int(s.targetId);
    h.int(s.exec.id);
    h.int(s.node);
    h.str(s.kind);
    h.str(s.stat);
    h.str(s.key);
    h.num(s.value);
    h.int(s.until);
    h.int(s.next);
    h.int(s.interval);
    h.num(s.dist);
    h.int(s.stacks);
    h.num(s.mul);
    h.bool(s.anchorId !== undefined);
    h.int(s.anchorId ?? -1);
    h.bool(s.ax !== undefined);
    h.num(s.ax ?? 0);
    h.bool(s.ay !== undefined);
    h.num(s.ay ?? 0);
  }
  for (const list of [world.fxQueue, world.fxDelayed]) {
    h.int(list.length);
    for (const ev of list) {
      h.int(ev.due);
      h.int(ev.seq);
      h.int(ev.exec.id);
      h.int(ev.node);
      h.int(ev.c.targetId);
      h.num(ev.c.x);
      h.num(ev.c.y);
      h.num(ev.c.ax);
      h.num(ev.c.ay);
      h.num(ev.c.dx);
      h.num(ev.c.dy);
      h.int(ev.c.aimId);
      h.num(ev.c.dist);
      h.int(ev.c.stacks);
      h.num(ev.c.mul);
      h.bool(ev.c.self);
      h.bool(ev.c.hold);
    }
  }
  for (const p of world.players) {
    h.int(p.seat);
    h.int(p.credits);
    h.int(p.earned);
    h.int(p.spent);
    h.int(p.kills);
    h.int(p.deaths);
    h.int(p.assists);
    h.int(p.lastHits);
    h.int(p.denies);
    h.int(p.campKills);
    h.int(p.nextSeq);
    for (const id of Object.keys(p.build.augments).sort()) {
      h.str(id);
      h.int(p.build.augments[id]);
    }
    for (const t of p.damagedAt) h.int(t);
    h.int(p.revision);
    h.int(p.programs.length);
    for (const ps of p.programs) {
      h.int(ps.prog.keyHash);
      h.int(ps.charges);
      h.num(ps.fill);
      h.int(ps.stage);
      h.int(ps.recastUntil);
      h.int(ps.live === null ? 0 : ps.live.id);
      h.num(ps.procAcc);
      h.int(ps.nth);
      h.int(ps.nextPeriodic);
    }
    h.int(p.price);
    h.bool(p.casting !== null);
    if (p.casting !== null) {
      h.int(p.casting.ps.prog.keyHash);
      h.int(p.casting.stage);
      h.int(p.casting.endTick);
      h.num(p.casting.c.ax);
      h.num(p.casting.c.ay);
      h.int(p.casting.c.aimId);
    }
    h.bool(p.channel !== null);
    if (p.channel !== null) {
      h.int(p.channel.ps.prog.keyHash);
      h.int(p.channel.exec.id);
      h.int(p.channel.startTick);
      h.int(p.channel.nextTick);
      h.int(p.channel.endTick);
    }
    h.int(p.rosterAlias[0]);
    h.int(p.rosterAlias[1]);
    h.int(p.dmgRchHist.length);
    for (let di = 0; di < p.dmgRchHist.length; di++) h.num(p.dmgRchHist[di]);
    h.int(p.usedLocks.length);
    for (const lock of p.usedLocks) {
      h.int(lock.prog.keyHash);
      h.int(lock.until);
      const keys = Object.keys(lock.augments).sort();
      h.int(keys.length);
      for (let ki = 0; ki < keys.length; ki++) {
        h.str(keys[ki]);
        h.int(lock.augments[keys[ki]] ?? 0);
      }
    }
    for (let t = 0; t < 2; t++) {
      const seen = p.lastSeenCast[t];
      h.bool(seen !== undefined);
      if (seen !== undefined) h.int(seen.keyHash);
    }
    h.bool(p.copy !== undefined);
    if (p.copy !== undefined) {
      h.int(p.copy.source.keyHash);
      h.int(p.copy.rawProg.keyHash);
      h.num(p.copy.budget);
      const cps = p.copy.state;
      h.int(cps.prog.keyHash);
      h.int(cps.charges);
      h.num(cps.fill);
      h.int(cps.stage);
      h.int(cps.recastUntil);
      h.int(cps.live === null ? 0 : cps.live.id);
      h.num(cps.procAcc);
      h.int(cps.nth);
      h.int(cps.nextPeriodic);
      h.int(cps.prog.cost.credits);
      h.int(p.copy.until);
    }
    // Objectives (M5): buffs held and the state of the Programs they grant.
    h.int(p.relayCredits);
    h.int(p.buffs.length);
    for (const b of p.buffs) {
      h.str(b.name);
      h.int(b.until);
    }
    h.int(p.granted.length);
    for (const ps of p.granted) {
      h.int(ps.prog.keyHash);
      h.int(ps.charges);
      h.num(ps.fill);
      h.int(ps.live === null ? 0 : ps.live.id);
      h.num(ps.procAcc);
      h.int(ps.nth);
      h.int(ps.nextPeriodic);
    }
  }
  h.int(world.relay.owner);
  h.int(world.relay.lockedUntil);
  h.int(world.relay.capTeam);
  h.int(world.relay.capTicks);
  h.int(world.wrecker.respawnTick);
  h.int(world.wrecker.takenBy);
  h.int(world.wrecker.lane);
  h.int(world.wrecker.joinTick);
  h.int(world.wrecker.retargetTick);
  for (const t of world.wrecker.hitAt) h.int(t);
  for (const t of world.teams) {
    h.int(t.nextAlias);
    const aliases = Array.from(t.entityOfAlias.keys()).sort((a, b) => a - b);
    h.int(aliases.length);
    for (let ai = 0; ai < aliases.length; ai++) {
      const al = aliases[ai];
      h.int(al);
      h.int(t.entityOfAlias.get(al) ?? 0);
    }
  }
  for (const l of world.lanes) h.int(l.wavesSpawned);
  for (const c of world.camps) {
    h.int(c.respawnTick);
    h.int(c.members.length);
    for (let mi = 0; mi < c.members.length; mi++) h.int(c.members[mi]);
  }
  h.int(world.commandBuffer.length);
  for (const env of world.commandBuffer) {
    h.int(env.seat);
    h.int(env.seq);
    h.int(env.window);
    const cmd = env.cmd;
    h.str(cmd.type);
    if (cmd.type === "move") {
      h.num(cmd.x);
      h.num(cmd.y);
    } else if (cmd.type === "attack") {
      h.num(cmd.target);
      h.bool(cmd.allowOwn === true);
      h.bool(cmd.keep === true);
    } else if (cmd.type === "cast") {
      h.str(cmd.program);
      h.num(cmd.target ?? -1);
      h.num(cmd.x ?? -1);
      h.num(cmd.y ?? -1);
    } else if (cmd.type === "commit" || cmd.type === "quote") {
      // Untrusted data that has not been checked yet: hashed as the text it would be logged as.
      h.str(JSON.stringify(cmd.build) ?? "");
      if (cmd.type === "commit" && cmd.quote) {
        h.num(cmd.quote.revision);
        h.num(cmd.quote.cost);
        h.num(cmd.quote.refund ?? 0);
      }
    }
  }
  return h.digest();
}
