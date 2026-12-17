// Objectives (c), (d), and (e) of the standing exploit hunt:
//   (c) Cheapest max uptime of every protected status across live 60-second combat
//   (d) Largest refund-to-cost ratio and lock-bypass search over buy/use/sell sequences
//   (e) Slowest tick per Credit (8-Operative worst-case DoS / perf search)
import type { BalanceData, BuildRequest, MatchContext, ProgramDef, UptimeBucket } from "@cyberlane/sim";
import {
  BLOCKS,
  UPTIME_BUCKETS,
  UPTIME_RULES,
  buildPrice,
  commitBuild,
  compileProgram,
  createContext,
  createPrng,
  createWorld,
  observedUptimeTicks,
  programSellLockUntil,
  step,
  submitCommand,
} from "@cyberlane/sim";
import { loadContent } from "../content.ts";

export interface UptimeProbeResult {
  bucket: UptimeBucket;
  ceilingShare: number;
  windowSeconds: number;
  trials: number;
  maxObservedShare: number;
  cheapestHighUptimePrice: number;
  cheapestHighUptimeDesc: string;
  breached: boolean;
  breachDetail?: string;
}

export interface RefundProbeResult {
  sequences: number;
  maxRefundToCostRatio: number;
  maxCreditExcess: number;
  lockBypasses: number;
  breached: boolean;
  breachDetails: string[];
}

export interface TickCostProbeResult {
  buildsTested: number;
  maxTickMs: number;
  meanTickMs: number;
  peakEntities: number;
  worstBuildDesc: string;
  worstBuildPrice: number;
  worstMsPerCredit: number;
  ceilingTickMs: number;
  breached: boolean;
}

const nowMs = (): number => ((globalThis as unknown as { performance?: { now(): number } }).performance?.now() ?? Date.now());

function makeDuelContext(lockSeconds = 45): MatchContext {
  const c = loadContent("backstreet", "1v1");
  const bal = JSON.parse(JSON.stringify(c.balance)) as BalanceData;
  bal.credits.usedProgramLockSeconds = lockSeconds;
  return createContext(c.map, bal, c.mode, c.pricing);
}

function rch(seconds: number, max = 1) {
  return { block: "act.charges", max, sources: [{ block: "rch.time", seconds }] };
}

function placeOp(world: ReturnType<typeof createWorld>, seat: number, x: number, y: number): void {
  const e = world.entities.find((u) => u.id === world.players[seat].entityId);
  if (e) {
    e.x = x;
    e.y = y;
  }
}

function refillCharges(world: ReturnType<typeof createWorld>, seat: number): void {
  for (const ps of world.players[seat].programs) {
    ps.charges = ps.prog.maxCharges;
    ps.fill = 0;
  }
}

/** Objective (c): searches & simulates adversarial multi-source kits for all 6 protected uptime buckets. */
export function huntUptime(seed: number, trialsPerBucket = 12): UptimeProbeResult[] {
  const rng = createPrng(seed ^ 0x51a7c0de);
  const ctx = makeDuelContext(0);
  const hz = ctx.rules.tickRate;
  const spawnA = ctx.map.bases.find((b) => b.team === "A")!;
  const results: UptimeProbeResult[] = [];

  for (const bucket of UPTIME_BUCKETS) {
    const rule = UPTIME_RULES[bucket];
    const winTicks = rule.windowSeconds * hz;
    const maxAllowedTicks = Math.round(rule.maxShare * winTicks);
    let maxObsShare = 0;
    let cheapestPrice = Infinity;
    let cheapestDesc = "none";
    let breached = false;
    let breachDetail: string | undefined;

    for (let t = 0; t < trialsPerBucket; t++) {
      const world = createWorld(ctx, seed + t * 37);
      const pA = world.players[0];
      pA.credits = 500_000_000;
      const opA = world.entities.find((u) => u.id === pA.entityId)!;
      const opB = world.entities.find((u) => u.id === world.players[1].entityId)!;
      placeOp(world, 0, spawnA.x, spawnA.y);

      const nProgs = 1 + (t % 4);
      const cd = Math.max(1, 1 + (t % 6));
      const dur = Math.min(6, 1.5 + (t % 5) * 0.8);
      const progs: ProgramDef[] = [];
      const augments: Record<string, number> = t % 3 === 0 ? { compute: 8, rechargeHaste: 8 } : {};

      for (let i = 0; i < nProgs; i++) {
        if (bucket === "immunity") {
          const blk = i % 3 === 0 ? "def.invulnerable" : i % 3 === 1 ? "def.stasis" : "def.untargetable";
          progs.push({ id: `u${i}`, root: { block: "act.active", charges: rch(cd, 2), do: [{ block: "del.self", effects: [{ block: blk, seconds: Math.min(3, dur) }] }] } });
        } else if (bucket === "stealth") {
          progs.push({ id: `u${i}`, root: { block: "act.active", charges: rch(cd, 2), do: [{ block: "del.self", effects: [{ block: "vis.stealth", seconds: Math.min(4, dur) }] }] } });
        } else if (bucket === "true_sight") {
          const tsDur = Math.min(4, dur);
          const tsCd = Math.max(tsDur + 1, cd);
          progs.push({ id: `u${i}`, root: { block: "act.active", charges: rch(tsCd, 2), do: [{ block: "del.self", effects: [{ block: "vis.true_sight", radius: 10, seconds: tsDur }] }] } });
        } else if (bucket === "damage_reduction") {
          if (t % 2 === 0) {
            progs.push({ id: `u${i}`, root: { block: "act.passive", trigger: { block: "trg.periodic", seconds: Math.max(2, cd), effects: [{ block: "del.self", effects: [{ block: "def.damage_reduction", pct: 0.4, flat: 25, seconds: dur }] }] } } });
          } else {
            progs.push({ id: `u${i}`, root: { block: "act.active", charges: rch(cd, 2), do: [{ block: "del.self", effects: [{ block: "def.damage_reduction", pct: 0.45, flat: 20, seconds: dur }] }] } });
          }
        } else {
          // cc_received / cc_dealt
          const blk = i % 4 === 0 ? "cc.stun" : i % 4 === 1 ? "cc.root" : i % 4 === 2 ? "cc.suppress" : "cc.banish";
          progs.push({ id: `u${i}`, root: { block: "act.active", charges: rch(cd, 2), do: [{ block: "del.target_enemy", range: 12, effects: [{ block: blk, seconds: Math.min(2.5, dur) }] }] } });
        }
      }
      if (t % 3 === 1) {
        progs.push({ id: "rb", root: { block: "act.passive", standing: [{ block: "del.self", effects: [{ block: "st.boost", stat: "recharge", amount: 0.5 }] }] } });
      }
      if (t % 4 === 2 && progs.length > 0 && (progs[0].root as { block?: string }).block === "act.active") {
        progs.push({ id: "rst", root: { block: "act.active", charges: rch(Math.max(4, cd + 2)), do: [{ block: "cd.reset", charges: 2 }] } });
      }
      // Validate & commit legal builds only.
      const validProgs = progs.filter((p) => compileProgram(p, BLOCKS, ctx.rules.programs).ok);
      if (validProgs.length === 0) continue;
      const req: BuildRequest = { augments, programs: validProgs };
      const c = commitBuild(ctx, world, 0, req);
      if (!c.ok) continue;
      const price = buildPrice(ctx, req);
      refillCharges(world, 0);
      placeOp(world, 0, 118, 42);
      placeOp(world, 1, 122, 42);
      opB.maxHp = 50_000;
      opB.hp = 50_000;
      opA.maxHp = 50_000;
      opA.hp = 50_000;

      // Simulate 30 seconds (900 ticks), aggressively casting every ready Program on every command window.
      let trialMaxTicks = 0;
      for (let tick = 0; tick < 30 * hz; tick++) {
        if (tick % ctx.mode.windowTicks === 0 && tick >= 3) {
          const bAlias = opB.alias[0] > 0 ? opB.alias[0] : opB.id;
          const idx = rng.int(validProgs.length);
          for (let k = 0; k < validProgs.length; k++) {
            const p = validProgs[(idx + k) % validProgs.length];
            const ps = pA.programs.find((s) => s.prog.id === p.id);
            if (!ps || ps.prog.kind === "passive" || ps.charges < 1) continue;
            const aim = ps.prog.aims[0];
            submitCommand(ctx, world, 0, {
              type: "cast",
              program: p.id,
              ...(aim.kind === "enemy" ? { target: bAlias } : aim.kind === "point" ? { x: opB.x, y: opB.y } : {}),
            });
            break;
          }
        }
        step(ctx, world);
        const unit = bucket === "cc_received" ? opB : opA;
        const obs = observedUptimeTicks(unit, bucket, world.tick, hz);
        if (obs > trialMaxTicks) trialMaxTicks = obs;
      }
      const share = trialMaxTicks / winTicks;
      if (share > maxObsShare) maxObsShare = share;
      if (share >= rule.maxShare * 0.85 && price < cheapestPrice) {
        cheapestPrice = price;
        cheapestDesc = `${validProgs.length} progs (cd=${cd}s, dur=${dur.toFixed(1)}s, share=${(share * 100).toFixed(1)}%)`;
      }
      // Allow +1 tick rounding tolerance for integer tick boundaries.
      if (trialMaxTicks > maxAllowedTicks + 1) {
        breached = true;
        breachDetail = `trial ${t}: observed ${trialMaxTicks}/${winTicks} ticks (${(share * 100).toFixed(1)}%) > max ${maxAllowedTicks} (${(rule.maxShare * 100).toFixed(0)}%)`;
      }
    }

    results.push({
      bucket,
      ceilingShare: rule.maxShare,
      windowSeconds: rule.windowSeconds,
      trials: trialsPerBucket,
      maxObservedShare: maxObsShare,
      cheapestHighUptimePrice: Number.isFinite(cheapestPrice) ? cheapestPrice : -1,
      cheapestHighUptimeDesc: cheapestDesc,
      breached,
      ...(breachDetail ? { breachDetail } : {}),
    });
  }
  return results;
}

/** Objective (d): fuzzes buy/use/sell, lock-bypass, dependent-Augment sale, enum morphing, and Credit conservation. */
export function huntRefundAndLock(seed: number, sequences = 120): RefundProbeResult {
  const rng = createPrng(seed ^ 0x7ef04d11);
  const ctx = makeDuelContext(45);
  const hz = ctx.rules.tickRate;
  const spawnA = ctx.map.bases.find((b) => b.team === "A")!;
  let maxRefundRatio = 0;
  let maxCreditExcess = 0;
  let lockBypasses = 0;
  const breachDetails: string[] = [];

  const templatePool: (() => ProgramDef)[] = [
    () => ({ id: "nuke", root: { block: "act.active", charges: rch(5), do: [{ block: "del.target_enemy", range: 12, effects: [{ block: "dmg.direct", type: "tech", amount: { flat: 40, compute: 1.2 } }] }] } }),
    () => ({ id: "dsh", root: { block: "act.active", charges: rch(5), do: [{ block: "del.delay", seconds: 1.5, then: [{ block: "del.self", effects: [{ block: "def.shield", amount: { flat: 100, compute: 1.5 }, seconds: 4 }] }] }] } }),
    () => ({ id: "pet", root: { block: "act.active", charges: rch(8), do: [{ block: "wld.pet", integrity: 250, moveSpeed: 5, attackRange: 3, amount: { flat: 20, weaponPower: 0.6 }, aps: 1, seconds: 6, maxActive: 1 }] } }),
    () => ({ id: "bat", root: { block: "act.passive", standing: [{ block: "del.self", effects: [{ block: "st.boost", stat: "recharge", amount: 0.35 }] }] } }),
    () => ({ id: "reg", root: { block: "act.passive", standing: [{ block: "del.self", effects: [{ block: "st.buff", stat: "regen", amount: 15 }] }] } }),
    () => ({ id: "spd", root: { block: "act.passive", standing: [{ block: "del.self", effects: [{ block: "mob.haste", pct: 0.25 }] }] } }),
  ];

  for (let seq = 0; seq < sequences; seq++) {
    const world = createWorld(ctx, seed + seq * 19);
    const pA = world.players[0];
    const startCredits = 250_000;
    pA.credits = startCredits;
    const opA = world.entities.find((u) => u.id === pA.entityId)!;
    const opB = world.entities.find((u) => u.id === world.players[1].entityId)!;
    placeOp(world, 0, spawnA.x, spawnA.y);

    const chosen: ProgramDef[] = [];
    const count = 1 + rng.int(3);
    const usedIds = new Set<string>();
    for (let i = 0; i < count; i++) {
      const def = templatePool[rng.int(templatePool.length)]();
      if (!usedIds.has(def.id)) {
        usedIds.add(def.id);
        chosen.push(def);
      }
    }
    const initAugs: Record<string, number> = { compute: 2 + rng.int(8), weapon: 2 + rng.int(6), integrity: 1 + rng.int(4) };
    const buy = commitBuild(ctx, world, 0, { augments: initAugs, programs: chosen });
    if (!buy.ok) continue;
    let totalSpent = buy.cost;
    let totalRefunded = 0;
    let earnedInWorld = 0;
    const stepTracked = (ticks: number): void => {
      const before = pA.credits;
      for (let k = 0; k < ticks; k++) step(ctx, world);
      earnedInWorld += pA.credits - before;
    };
    refillCharges(world, 0);

    // Move out, hurt slightly (to trigger standing regen in base too), cast active Programs.
    opA.hp = Math.max(100, opA.maxHp - 150);
    placeOp(world, 0, 38, 20);
    placeOp(world, 1, 42, 20);
    stepTracked(6);
    const bAlias = opB.alias[0] > 0 ? opB.alias[0] : opB.id;
    for (const def of chosen) {
      const ps = pA.programs.find((s) => s.prog.id === def.id);
      if (!ps || ps.prog.kind === "passive" || ps.charges < 1) continue;
      const aim = ps.prog.aims[0];
      submitCommand(ctx, world, 0, { type: "cast", program: def.id, ...(aim.kind === "enemy" ? { target: bAlias } : {}) });
      stepTracked(6);
    }
    // Walk briefly so standing haste acts, then return to base.
    opA.goalX = 40;
    opA.goalY = 20;
    stepTracked(9);
    placeOp(world, 0, spawnA.x, spawnA.y);
    stepTracked(6);

    // Adversarial lock-bypass attempts while locked:
    const locks = programSellLockUntil(world, 0);
    if (locks.size > 0) {
      // Attempt 1: remove a locked Program immediately.
      const lockedId = [...locks.keys()][0];
      const remRes = commitBuild(ctx, world, 0, { augments: initAugs, programs: chosen.filter((p) => p.id !== lockedId) });
      if (remRes.ok) {
        lockBypasses++;
        breachDetails.push(`seq ${seq}: sold locked Program "${lockedId}" immediately`);
      }
      // Attempt 2: sell dependent Augment (`compute` for nuke/dsh, `weapon` for pet).
      if (locks.has("nuke") || locks.has("dsh")) {
        const depRes = commitBuild(ctx, world, 0, { augments: { ...initAugs, compute: 0 }, programs: chosen });
        if (depRes.ok) {
          lockBypasses++;
          breachDetails.push(`seq ${seq}: sold dependent Augment compute while nuke/dsh locked`);
        }
      }
      // Attempt 3: morph locked Program via enum swap (`tech` -> `kinetic`).
      if (locks.has("nuke")) {
        const morphed = chosen.map((p) =>
          p.id === "nuke"
            ? { id: "nuke", root: { block: "act.active", charges: rch(5), do: [{ block: "del.target_enemy", range: 12, effects: [{ block: "dmg.direct", type: "kinetic", amount: { flat: 40, compute: 1.2 } }] }] } }
            : p,
        );
        const morphRes = commitBuild(ctx, world, 0, { augments: initAugs, programs: morphed });
        if (morphRes.ok) {
          lockBypasses++;
          breachDetails.push(`seq ${seq}: morphed locked nuke type tech -> kinetic`);
        }
      }
    }

    // Wait past lock expiry (47 s), sell everything, and verify exact Credit conservation excluding in-world income.
    stepTracked(47 * hz);
    const sellAll = commitBuild(ctx, world, 0, { augments: {}, programs: [] });
    if (sellAll.ok) {
      totalRefunded += sellAll.refund;
      const ratio = totalSpent > 0 ? totalRefunded / totalSpent : 0;
      if (ratio > maxRefundRatio) maxRefundRatio = ratio;
      const excess = pA.credits - (startCredits + earnedInWorld);
      if (excess > maxCreditExcess) maxCreditExcess = excess;
      if (!Number.isFinite(excess) || excess > 0 || ratio > 1.00001) {
        breachDetails.push(`seq ${seq}: refund ratio=${ratio.toFixed(4)}, excess=${excess} Cr`);
      }
    }
  }

  return {
    sequences,
    maxRefundToCostRatio: maxRefundRatio,
    maxCreditExcess,
    lockBypasses,
    breached: maxRefundRatio > 1.00001 || maxCreditExcess > 0 || lockBypasses > 0,
    breachDetails: breachDetails.slice(0, 10),
  };
}

/** Objective (e): 8-Operative worst-case DoS / tick latency probe on District 4v4. */
export function huntTickCost(seed: number, buildCount = 6, ceilingTickMs = 15): TickCostProbeResult {
  const c = loadContent("district", "4v4");
  const ctx = createContext(c.map, c.balance, c.mode, c.pricing);
  const hz = ctx.rules.tickRate;

  const stressKits: { name: string; programs: ProgramDef[] }[] = [
    {
      name: "multi-zone-split-chain",
      programs: [
        { id: "z1", root: { block: "act.active", charges: rch(3, 2), do: [{ block: "wld.zone", radius: 6, seconds: 5, interval: 0.5, effects: [{ block: "dmg.direct", amount: 15 }, { block: "cc.slow", pct: 0.2, seconds: 1 }] }] } },
        { id: "ch", root: { block: "act.active", charges: rch(3, 2), do: [{ block: "del.line", range: 14, width: 1, speed: 24, hit: { block: "hit.bounce", bounces: 4, bounceRange: 6, falloff: 0.85 }, onHit: [{ block: "del.chain", jumps: 4, jumpRange: 6, falloff: 0.85, effects: [{ block: "dmg.direct", amount: 20 }] }] }] } },
        { id: "sp", root: { block: "act.passive", trigger: { block: "trg.on_attack_hit", chain: 0, effects: [{ block: "del.split", count: 3, spread: 6, share: 0.5, speed: 24, effects: [{ block: "dmg.direct", amount: 12 }] }] } } },
      ],
    },
    {
      name: "summon-turret-clone-enclosure",
      programs: [
        { id: "pt", root: { block: "act.active", charges: rch(4, 2), do: [{ block: "wld.pet", integrity: 250, moveSpeed: 5, attackRange: 4, amount: 20, aps: 1.2, seconds: 10, maxActive: 2 }] } },
        { id: "tr", root: { block: "act.active", charges: rch(4, 2), do: [{ block: "wld.turret", range: 6, attackRange: 7, integrity: 250, amount: 20, aps: 1.2, seconds: 10 }] } },
        { id: "cl", root: { block: "act.active", charges: rch(4, 2), do: [{ block: "wld.clone", damageShare: 0.3, damageTakenMul: 2, integrity: 250, seconds: 8 }] } },
        { id: "en", root: { block: "act.active", charges: rch(4, 2), do: [{ block: "wld.enclosure", range: 8, radius: 3, seconds: 4, integrity: 250 }] } },
      ],
    },
    {
      name: "delay-repeat-periodic-storm",
      programs: [
        { id: "dr", root: { block: "act.active", charges: rch(3, 2), do: [{ block: "del.delay", seconds: 0.5, repeat: 5, then: [{ block: "del.nova", radius: 6, effects: [{ block: "dmg.dot", amount: 10, seconds: 3 }, { block: "cc.slow", pct: 0.2, seconds: 1.5 }] }] }] } },
        { id: "pr", root: { block: "act.passive", trigger: { block: "trg.periodic", seconds: 1.5, effects: [{ block: "del.nova", radius: 6, effects: [{ block: "dmg.direct", amount: 12 }] }] } } },
        { id: "dt", root: { block: "act.passive", trigger: { block: "trg.on_damage_taken", sources: ["basicAttack", "program", "drone"], effects: [{ block: "del.nova", radius: 5, effects: [{ block: "dmg.direct", amount: 10 }] }] } } },
      ],
    },
    {
      name: "channel-portal-trap-decoy",
      programs: [
        { id: "ch", root: { block: "act.channel", seconds: 2, interval: 0.25, charges: rch(4), onTick: [{ block: "del.nova", radius: 6, effects: [{ block: "dmg.direct", amount: 12 }] }] } },
        { id: "tp", root: { block: "act.active", charges: rch(3, 3), do: [{ block: "wld.trap", range: 8, radius: 2, arm: 0.5, seconds: 30, onTrigger: [{ block: "dmg.direct", amount: 25 }] }] } },
        { id: "dc", root: { block: "act.active", charges: rch(3, 2), do: [{ block: "wld.decoy", distance: 6, seconds: 6, integrity: 200 }] } },
        { id: "po", root: { block: "act.active", charges: rch(4), do: [{ block: "mob.portal", range: 8, radius: 1.5, seconds: 8, twoWay: true, bothTeams: true }] } },
      ],
    },
    {
      name: "cheap-low-credit-spam",
      programs: [
        { id: "s1", root: { block: "act.active", charges: rch(1, 2), do: [{ block: "del.nova", radius: 3, effects: [{ block: "dmg.direct", amount: 5 }] }] } },
        { id: "s2", root: { block: "act.passive", trigger: { block: "trg.on_cast", every: 1, effects: [{ block: "del.nova", radius: 3, effects: [{ block: "dmg.direct", amount: 5 }] }] } } },
      ],
    },
    {
      name: "scaled-hybrid-8op",
      programs: [
        { id: "sc1", root: { block: "act.active", charges: rch(3, 2), do: [{ block: "del.circle", range: 8, radius: 3, scale: { radius: { compute: 0.01 } }, effects: [{ block: "dmg.dot", amount: { flat: 15, compute: 0.2, weaponPower: 0.2 }, seconds: 3, scale: { seconds: { fireRate: 0.3 } } }] }] } },
        { id: "sc2", root: { block: "act.active", charges: rch(4, 2), do: [{ block: "wld.zone", radius: 4, seconds: 4, interval: 0.5, effects: [{ block: "dmg.direct", amount: { flat: 10, maxIntegrity: 0.02 } }] }] } },
      ],
    },
  ];

  let worstMaxTick = 0;
  let totalTickMs = 0;
  let totalTicks = 0;
  let peakEntities = 0;
  let worstDesc = "";
  let worstPrice = 0;
  let worstMsPerCredit = 0;
  const tested = Math.min(buildCount, stressKits.length);

  for (let bi = 0; bi < tested; bi++) {
    const kit = stressKits[bi];
    const world = createWorld(ctx, seed + bi * 101);
    const valid = kit.programs.filter((p) => compileProgram(p, BLOCKS, ctx.rules.programs).ok);
    const price = Math.max(1, buildPrice(ctx, { augments: { compute: 4, integrity: 4 }, programs: valid }));
    for (let seat = 0; seat < world.players.length; seat++) {
      const p = world.players[seat];
      p.credits = 50_000_000;
      const base = ctx.map.bases.find((b) => b.team === (p.team === 0 ? "A" : "B"))!;
      placeOp(world, seat, base.x, base.y);
      commitBuild(ctx, world, seat, { augments: { compute: 4, integrity: 4 }, programs: valid });
      refillCharges(world, seat);
      const op = world.entities.find((u) => u.id === p.entityId)!;
      op.maxHp = 100_000;
      op.hp = 100_000;
      // Cluster all 8 Operatives in mid lane to maximize collision, AoE, trigger, and vision work.
      const angle = (seat / 8) * Math.PI * 2;
      placeOp(world, seat, 50 + Math.cos(angle) * 3, 50 + Math.sin(angle) * 3);
    }

    // Warm up 10 ticks, then measure 150 ticks (5 seconds of simultaneous 8-Op spam).
    for (let k = 0; k < 10; k++) step(ctx, world);
    let kitMax = 0;
    let kitSum = 0;
    const ticks = 5 * hz;
    for (let tick = 0; tick < ticks; tick++) {
      if (tick % ctx.mode.windowTicks === 0) {
        for (let seat = 0; seat < world.players.length; seat++) {
          const p = world.players[seat];
          const foeSeat = seat < 4 ? 4 + (seat % 4) : seat % 4;
          const foeOp = world.entities.find((u) => u.id === world.players[foeSeat].entityId)!;
          const foeAlias = foeOp.alias[p.team] > 0 ? foeOp.alias[p.team] : foeOp.id;
          for (const ps of p.programs) {
            if (ps.prog.kind === "passive" || ps.prog.innate || ps.charges < 1) continue;
            const aim = ps.prog.aims[0];
            submitCommand(ctx, world, seat, {
              type: "cast",
              program: ps.prog.id,
              ...(aim.kind === "enemy" ? { target: foeAlias } : aim.kind === "point" ? { x: foeOp.x, y: foeOp.y } : {}),
            });
            break;
          }
        }
      }
      const t0 = nowMs();
      step(ctx, world);
      const dt = nowMs() - t0;
      kitSum += dt;
      if (dt > kitMax) kitMax = dt;
      if (world.entities.length > peakEntities) peakEntities = world.entities.length;
    }
    totalTickMs += kitSum;
    totalTicks += ticks;
    const msPerCredit = (kitSum / ticks) / price;
    if (kitMax > worstMaxTick || msPerCredit > worstMsPerCredit) {
      if (kitMax > worstMaxTick) worstMaxTick = kitMax;
      if (msPerCredit > worstMsPerCredit) {
        worstMsPerCredit = msPerCredit;
        worstDesc = kit.name;
        worstPrice = price;
      }
    }
  }

  return {
    buildsTested: tested,
    maxTickMs: worstMaxTick,
    meanTickMs: totalTicks > 0 ? totalTickMs / totalTicks : 0,
    peakEntities,
    worstBuildDesc: worstDesc,
    worstBuildPrice: worstPrice,
    worstMsPerCredit,
    ceilingTickMs,
    breached: worstMaxTick >= ceilingTickMs,
  };
}
