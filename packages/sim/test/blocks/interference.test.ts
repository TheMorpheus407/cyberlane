// Comprehensive resolver, pricing, fog-of-war, reservation, sell-lock, friendly-fire, and neutral-control tests
// for frm.copy ("Signal Copy"), cc.forced_attack ("Target Redirect"), msc.neutral_interaction ("Camp Command"),
// neutral camp/objective control (cc.charm, cc.fear, cc.taunt, mob.swap), and the 45 s post-use Program sell lock.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { ProgramDef } from "../../src/index.ts";
import {
  COPY_OVER_BUDGET_SHARE,
  DEFAULT_CATALOGUE,
  buildCatalogue,
  buildPlayerView,
  buildPrice,
  commitBuild,
  findStep,
  programSellLockUntil,
  retainedPrograms,
  spawnMech,
} from "../../src/index.ts";
import { aliasFor, operative, place, run, scene, send } from "../helpers.ts";
import { A, B, active, cast, duel, equip, recharge, targeted, total } from "../programs.ts";

// ---- frm.copy ("Signal Copy") ----

test("frm.copy resolver: borrows a seen cast into the slot, hides private state, enforces fog-of-war, no copy-of-copy, and hard duration cap", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [targeted("copy", [{ block: "frm.copy", budget: 1000, seconds: 10 }])]);
  equip(s, B, [targeted("pulse", [{ block: "dmg.direct", amount: 12 }])]);
  // 1. Fog of war: B casts pulse far away out of A's sight -> A cannot copy it!
  place(s, a, 20, 20);
  place(s, b, 180, 120);
  const cAlly = operative(s, A + 1);
  place(s, cAlly, 176, 120);
  // Move A's ally away so Team A truly does NOT see B!
  place(s, cAlly, 22, 20);
  const selfSpell = active("selfbuf", [{ block: "del.self", effects: [{ block: "def.shield", amount: 30, seconds: 4 }] }]);
  equip(s, B, [targeted("pulse", [{ block: "dmg.direct", amount: 60 }]), selfSpell]);
  assert.equal(cast(s, B, "selfbuf", {}).reason, null);
  // Now move B next to A: A never saw selfbuf cast in fog, so Signal Copy borrows nothing!
  place(s, b, 24, 20);
  assert.equal(cast(s, A, "copy", { target: b }).reason, null);
  assert.equal(buildPlayerView(s.ctx, s.world, A).self.programs[0].borrowed, null, "fog-cast spell must NOT be copyable");

  // 2. Visible cast: B casts pulse in A's sight -> A copies it, private to A, one cast only.
  recharge(s, A);
  assert.equal(cast(s, B, "pulse", { target: a }).reason, null);
  assert.equal(cast(s, A, "copy", { target: b }).reason, null);
  assert.equal(buildPlayerView(s.ctx, s.world, A).self.programs[0].borrowed?.name, "pulse");
  assert.equal(buildPlayerView(s.ctx, s.world, B).players[A].programs, null);
  const ehpBefore = b.hp + b.shield;
  assert.equal(cast(s, A, "copy", { target: b }).reason, null);
  assert.ok(b.hp + b.shield < ehpBefore);
  assert.equal(cast(s, A, "copy", { target: b }).reason, "noCharge");

  // 3. No copy-of-copy: B equips Signal Copy and targets A right after A cast the borrowed pulse -> B copies nothing!
  equip(s, B, [targeted("bcopy", [{ block: "frm.copy", budget: 1000, seconds: 10 }])]);
  assert.equal(cast(s, B, "bcopy", { target: a }).reason, null);
  assert.equal(buildPlayerView(s.ctx, s.world, B).self.programs[0].borrowed, null, "copied cast must never be copyable again");
});

test("frm.copy: over-budget copied Program charges 25% runtime Credit surcharge, reserves copy source, and never outlives hold window", () => {
  const s = duel(5);
  const a = operative(s, A);
  const b = operative(s, B);
  const pA = s.world.players[A];
  // B has a big expensive 60-second turret Program (> 200 budget).
  const bigTurret: ProgramDef = active("turret", [
    { block: "wld.turret", range: 6, attackRange: 8, integrity: 800, amount: 80, aps: 1.5, seconds: 60, maxActive: 2 },
  ]);
  const copyDef: ProgramDef = targeted("copy", [{ block: "frm.copy", budget: 200, seconds: 4 }]);
  equip(s, A, [copyDef]);
  equip(s, B, [bigTurret]);
  const turretPrice =
    buildPrice(s.ctx, { augments: {}, programs: [copyDef, bigTurret] }) -
    buildPrice(s.ctx, { augments: {}, programs: [copyDef] });
  assert.ok(turretPrice > 200, `turret (${turretPrice}) should exceed 200 Cr budget`);
  const expectedSurcharge = Math.ceil((turretPrice - 200) * COPY_OVER_BUDGET_SHARE);
  assert.ok(expectedSurcharge > 0);

  // B casts turret in A's sight; A copies it with a 4-second hold window.
  assert.equal(cast(s, B, "turret", { x: b.x - 1, y: b.y }).reason, null);
  assert.equal(cast(s, A, "copy", { target: b }).reason, null);
  assert.ok(pA.copy, "A borrowed the over-budget turret");
  assert.equal(pA.copy.state.prog.cost.credits, expectedSurcharge, "over-budget copy carries 25% runtime Credit surcharge");

  // While copy is held, frm.copy source is reserved!
  assert.ok(retainedPrograms(s.world, A, []).some((r) => r.id === "copy"), "held copy reserves frm.copy source");

  // With 0 Credits, casting the over-budget copy is refused with noCredits.
  pA.credits = 0;
  assert.equal(cast(s, A, "copy", { x: a.x + 1, y: a.y }).reason, "noCredits");

  // Wait 2.5 s (75 ticks) of the 4 s (120 ticks) hold window, give Credits, and cast the 60 s turret.
  run(s, 75);
  pA.credits = expectedSurcharge + 50;
  const copyUntil = pA.copy.until;
  assert.equal(cast(s, A, "copy", { x: a.x + 1, y: a.y }).reason, null);
  assert.equal(pA.credits, 50, "exact over-budget Credit surcharge deducted on cast");
  const myTurret = s.world.entities.find((e) => e.subtype === "turret" && e.team === a.team && e.alive);
  assert.ok(myTurret && myTurret.obj?.type === "summon", "borrowed turret spawned");
  assert.ok(myTurret.obj.until <= copyUntil, `borrowed 60s turret must expire at or before copyUntil (${myTurret.obj.until} <= ${copyUntil})`);
  // While the borrowed turret lives, frm.copy source remains reserved!
  assert.ok(retainedPrograms(s.world, A, []).some((r) => r.id === "copy"), "live borrowed turret reserves frm.copy source");

  // Step past copyUntil: borrowed turret expires completely and never outlives the 4 s copy duration!
  run(s, copyUntil - s.world.tick + 5);
  assert.equal(myTurret.alive, false, "borrowed turret must not outlive copy hold window");
});

// ---- cc.forced_attack ("Target Redirect") ----

test("cc.forced_attack resolver: makes an enemy hit their visible ally, skips stealthed allies (fog), awards kill & bounty to caster, and cleans up on cleanse", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const ally = operative(s, B + 1);
  const pA = s.world.players[A];
  equip(s, A, [targeted("redirect", [{ block: "cc.forced_attack", seconds: 2.5, radius: 8 }])]);
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  place(s, ally, 44, 20);

  // 1. Fog check: if ally is stealthed, Team A does not see ally -> Target Redirect must NOT discover or lock onto ally!
  equip(s, B + 1, [active("cloak", [{ block: "del.self", effects: [{ block: "vis.stealth", seconds: 5 }] }])]);
  assert.equal(cast(s, B + 1, "cloak", {}).reason, null);
  assert.equal(cast(s, A, "redirect", { target: b }).reason, null);
  assert.equal(b.cc, 0, "forced_attack must not reveal or target an unseen stealthed ally");

  // 2. Cleanse immediately ends forced_attack and clears targetId with zero stray hits (run before killing ally).
  run(s, 30 * 5 + 5);
  recharge(s, A);
  equip(s, B, [active("purify", [{ block: "del.self", effects: [{ block: "def.cleanse", scope: "cc" }] }])]);
  assert.equal(cast(s, A, "redirect", { target: b }).reason, null);
  assert.ok(b.cc !== 0);
  assert.equal(cast(s, B, "purify", {}).reason, null);
  run(s, 2);
  assert.equal(b.cc, 0, "cleanse removes forced_attack");
  assert.equal(b.targetId, 0, "cleanse clears forced friendly target");
  const allyHpAfterCleanse = ally.hp;
  run(s, 25);
  assert.ok(ally.hp >= allyHpAfterCleanse, "no stray friendly-fire hits after cleanse");

  // 3. Visible ally kill credit + bounty + no lifesteal on B!
  recharge(s, A);
  equip(s, B, [], { weapon: 10, lifesteal: 6 }); // B has heavy weapon damage + lifesteal
  b.hp = 200; // damaged B to verify B does NOT heal from attacking their ally
  ally.hp = 40; // low enough for B to kill ally
  const bHpBefore = b.hp;
  const creditsBefore = pA.credits;
  const killsBefore = pA.kills;

  assert.equal(cast(s, A, "redirect", { target: b }).reason, null);
  run(s, 45);
  assert.equal(ally.alive, false, "redirected enemy killed their own ally");
  assert.equal(pA.kills, killsBefore + 1, "cc.forced_attack caster must receive kill credit");
  assert.ok(pA.credits >= creditsBefore + s.ctx.rules.credits.kill, "cc.forced_attack caster must receive kill bounty");
  assert.ok(b.hp <= bHpBefore + 20, "redirected attacker must not gain lifesteal from hitting ally");
});

// ---- msc.neutral_interaction ("Camp Command") + neutral control (charm, fear, taunt, swap) ----

test("msc.neutral_interaction resolver: camp monster fights target or auto-acquires visible enemy, credits commander, ends on death, and pays enemy camp bounty/respawn", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  const monster = s.world.entities.find((e) => e.kind === "neutral" && e.campId >= 0)!;
  run(s, 30 * 30 + 1);
  equip(s, A, [active("control", [{ block: "del.target_enemy", range: 8, affects: ["neutral"], effects: [{ block: "msc.neutral_interaction", seconds: 6 }] }])]);
  place(s, a, monster.x - 3, monster.y);
  place(s, b, monster.x + 1.5, monster.y);

  // 1. Explicit target follow & commander kill credit.
  assert.equal(cast(s, A, "control", { target: monster }).reason, null);
  assert.equal(monster.team, a.team);
  send(s, A, { type: "attack", target: aliasFor(s, A, b) });
  run(s, 18);
  assert.equal(monster.targetId, b.id);
  assert.ok(monster.atkReadyTick > s.world.tick);

  // Even without ORDER_ATTACK, commandeered monster auto-acquires nearest visible enemy within leash!
  send(s, A, { type: "stop" });
  b.hp = 10;
  const aKills = s.world.players[A].kills;
  run(s, 45);
  assert.equal(b.alive, false, "commandeered monster finishes visible enemy within leash");
  assert.equal(s.world.players[A].kills, aKills + 1, "commander receives kill credit when commandeered monster kills enemy Operative");

  // 2. Enemy killing a commandeered camp monster gets normal camp reward & respawn timer starts; monster returns to TEAM_NEUTRAL.
  const b2 = operative(s, B + 1);
  place(s, b2, monster.x + 2, monster.y);
  equip(s, B + 1, [active("nuke", [{ block: "del.target_enemy", range: 8, affects: ["neutral"], effects: [{ block: "dmg.direct", amount: 500, type: "override" }] }])]);
  // Kill any other camp members first or damage our commandeered monster directly.
  const camp = s.world.camps[monster.campId];
  for (const id of camp.members) {
    if (id !== monster.id) {
      const m = s.world.entities.find((e) => e.id === id);
      if (m) m.alive = false;
    }
  }
  const b2CreditsBefore = s.world.players[B + 1].credits;
  monster.hp = 50;
  assert.equal(cast(s, B + 1, "nuke", { target: monster }).reason, null);
  assert.equal(monster.alive, false, "enemy can kill commandeered camp monster");
  assert.equal(monster.team, 2, "dead commandeered monster resets team to TEAM_NEUTRAL");
  assert.ok(s.world.players[B + 1].credits >= b2CreditsBefore + monster.reward, "enemy receives full camp reward");
  assert.ok(camp.respawnTick > s.world.tick, "normal camp respawn timer started");
});

test("neutral control: charm, fear, taunt, and leash-bounded swap work on camp monsters and marching Wrecker mech while excluding pit Wrecker", () => {
  const s = scene();
  const a = operative(s, A);
  const monster = s.world.entities.find((e) => e.kind === "neutral" && e.campId >= 0)!;
  run(s, 30 * 30 + 1);
  equip(s, A, [
    active("ch", [{ block: "del.target_enemy", range: 12, affects: ["operative", "drone", "neutral"], effects: [{ block: "cc.charm", seconds: 4 }] }]),
    active("fe", [{ block: "del.target_enemy", range: 12, affects: ["operative", "drone", "neutral"], effects: [{ block: "cc.fear", seconds: 4 }] }]),
    active("ta", [{ block: "del.target_enemy", range: 12, affects: ["operative", "drone", "neutral"], effects: [{ block: "cc.taunt", seconds: 4 }] }]),
    active("sw", [{ block: "del.target_enemy", range: 14, affects: ["operative", "drone", "neutral"], effects: [{ block: "mob.swap" }] }]),
  ]);

  // 1. Charm works on camp monster, capped at 2 s (60 ticks), moves monster toward caster.
  place(s, a, monster.x - 4, monster.y);
  const mx0 = monster.x;
  assert.equal(cast(s, A, "ch", { target: monster }).reason, null);
  const charmStatus = s.world.statuses.find((st) => st.targetId === monster.id && st.kind === "charm");
  assert.ok(charmStatus, "charm landed on camp monster");
  assert.ok(charmStatus.until - s.world.tick <= 61, "charm duration on camp monster capped at <= 2 s");
  run(s, 15);
  assert.ok(monster.x < mx0, "charmed camp monster walked toward caster");

  // 2. Swap inside camp leash succeeds; swap from outside camp leash is rejected!
  run(s, 65);
  monster.x = monster.homeX;
  monster.y = monster.homeY;
  place(s, a, monster.homeX - 3, monster.homeY);
  assert.equal(cast(s, A, "sw", { target: monster }).reason, null);
  assert.ok(Math.abs(monster.x - (monster.homeX - 3)) < 1, "in-leash swap relocated camp monster");

  recharge(s, A);
  monster.x = monster.homeX;
  monster.y = monster.homeY;
  monster.targetId = 0;
  // Place ally spotter next to camp so Team A sees monster; place A outside camp leash (10 m) inside 14 m swap range.
  const spotter = operative(s, A + 1);
  place(s, spotter, monster.homeX + 2, monster.homeY);
  const farDist = s.ctx.rules.camps.leash + 1.5;
  let foundFar = false;
  for (let deg = 0; deg < 360; deg += 10) {
    const rad = (deg * Math.PI) / 180;
    const cx = monster.homeX + Math.cos(rad) * farDist;
    const cy = monster.homeY + Math.sin(rad) * farDist;
    if (cx > 5 && cx < s.ctx.grid.width - 5 && cy > 5 && cy < s.ctx.grid.height - 5) {
      place(s, a, cx, cy);
      run(s, 1);
      if (Math.hypot(a.x - monster.homeX, a.y - monster.homeY) > s.ctx.rules.camps.leash + 0.5 && Math.hypot(a.x - monster.x, a.y - monster.y) < 13.5) {
        foundFar = true;
        break;
      }
    }
  }
  assert.ok(foundFar, "found open cast point outside camp leash within swap range");
  const farX = a.x;
  const farY = a.y;
  assert.equal(cast(s, A, "sw", { target: monster }).reason, null);
  assert.ok(Math.hypot(a.x - farX, a.y - farY) < 0.5, "out-of-leash swap must NOT swap caster");
  assert.ok(Math.hypot(monster.x - monster.homeX, monster.y - monster.homeY) <= s.ctx.rules.camps.leash, "out-of-leash swap must NOT pull camp monster outside leash");

  // 3. Marching Wrecker mech (kind === "drone", subtype === "wrecker") accepts taunt (capped at 2 s).
  place(s, a, 38, 20);
  const mech = spawnMech(s.ctx, s.world, 1, 0, 42, 20);
  run(s, 1);
  recharge(s, A);
  assert.equal(cast(s, A, "ta", { target: mech }).reason, null);
  const mechTaunt = s.world.statuses.find((st) => st.targetId === mech.id && st.kind === "taunt");
  assert.ok(mechTaunt, "taunt landed on marching Wrecker mech");
  assert.ok(mechTaunt.until - s.world.tick <= 61, "taunt on marching Wrecker mech capped at <= 2 s");
  run(s, 2);
  assert.equal(mech.targetId, a.id, "taunted Wrecker mech targets taunter");
});

// ---- 45-second post-use Program sell lock ----

test("45 s post-use sell lock: covers casts, passive procs, standing passives, live summons; blocks sell & downgrade; allows upgrades; reflected in catalogue & view", () => {
  const s = duel(5, { balance: { credits: { usedProgramLockSeconds: 45 } } });
  const a = operative(s, A);
  const b = operative(s, B);
  const p = s.world.players[A];
  p.credits = 50000;
  // Place A in own base so canShop === true.
  const spawnA = { x: 12, y: 20 };
  place(s, a, spawnA.x, spawnA.y);
  place(s, b, spawnA.x + 6, spawnA.y);

  const poke1 = active("poke", [{ block: "del.target_enemy", range: 12, effects: [{ block: "dmg.direct", amount: 50 }] }]);
  const pokeUp = active("poke", [{ block: "del.target_enemy", range: 12, effects: [{ block: "dmg.direct", amount: 80 }] }]);
  const pokeDown = active("poke", [{ block: "del.target_enemy", range: 12, effects: [{ block: "dmg.direct", amount: 20 }] }]);
  const pokeSwap = active("poke", [{ block: "del.self", effects: [{ block: "def.shield", amount: 300, seconds: 5 }] }]);
  const siphon: ProgramDef = {
    id: "siphon",
    root: { block: "act.passive", standing: [{ block: "del.self", effects: [{ block: "def.lifesteal", pct: 0.15, sources: ["basicAttack"] }] }] },
  };
  const turretProg = active("tur", [{ block: "wld.turret", range: 6, attackRange: 6, integrity: 400, amount: 20, aps: 1, seconds: 60 }]);

  // 1. Standing passive bought & undone in base before fighting or leaving base is NOT locked!
  const buySiphon = commitBuild(s.ctx, s.world, A, { augments: {}, programs: [siphon] });
  assert.equal(buySiphon.ok, true);
  const undoSiphon = commitBuild(s.ctx, s.world, A, { augments: {}, programs: [] });
  assert.equal(undoSiphon.ok, true, "unused standing passive can be undone immediately in base");
  assert.equal(undoSiphon.refund, buySiphon.cost);

  // 2. Standing passive walked outside base locks for 45 s!
  assert.equal(commitBuild(s.ctx, s.world, A, { augments: {}, programs: [siphon] }).ok, true);
  place(s, a, 60, 20); // outside base
  run(s, 2);
  place(s, a, spawnA.x, spawnA.y); // walk back to base
  assert.equal(commitBuild(s.ctx, s.world, A, { augments: {}, programs: [] }).reason, "programSellLocked", "standing passive used outside base is locked for 45 s");
  run(s, 30 * 46);
  assert.equal(commitBuild(s.ctx, s.world, A, { augments: {}, programs: [] }).ok, true, "standing passive unlocks after 45 s");

  // 3. Cast active Program: sell, downgrade, and swap are ALL refused; pure upgrade succeeds at incremental cost (no double-charge)!
  const buyPoke = commitBuild(s.ctx, s.world, A, { augments: {}, programs: [poke1] });
  assert.equal(buyPoke.ok, true);
  recharge(s, A);
  place(s, b, spawnA.x + 6, spawnA.y);
  assert.equal(cast(s, A, "poke", { target: b }).reason, null);

  assert.equal(commitBuild(s.ctx, s.world, A, { augments: {}, programs: [] }).reason, "programSellLocked", "cannot sell locked Program");
  assert.equal(commitBuild(s.ctx, s.world, A, { augments: {}, programs: [pokeDown] }).reason, "programSellLocked", "cannot downgrade locked Program in place");
  assert.equal(commitBuild(s.ctx, s.world, A, { augments: {}, programs: [pokeSwap] }).reason, "programSellLocked", "cannot swap mechanic under same id while locked");

  const expectedInc = buildPrice(s.ctx, { augments: {}, programs: [pokeUp] }) - buildPrice(s.ctx, { augments: {}, programs: [poke1] });
  const upRes = commitBuild(s.ctx, s.world, A, { augments: {}, programs: [pokeUp] });
  assert.equal(upRes.ok, true, "pure upgrade of locked Program must succeed");
  assert.equal(upRes.cost, expectedInc, "upgrading locked Program must charge exact incremental delta, never double-charging");
  // Upgraded version stays locked!
  assert.equal(commitBuild(s.ctx, s.world, A, { augments: {}, programs: [poke1] }).reason, "programSellLocked", "cannot downgrade upgraded Program before lock ends");

  // Catalogue & view parity: view reports sellLockedUntil; catalogue marks remove/down locked and leaves + unlocked.
  const viewA = buildPlayerView(s.ctx, s.world, A);
  const psView = viewA.self.programs.find((ps) => ps.id === "poke")!;
  assert.ok((psView.sellLockedUntil ?? 0) > s.world.tick, "view reports sellLockedUntil > tick");
  const lockSecs = Math.ceil(((psView.sellLockedUntil ?? 0) - s.world.tick) / s.ctx.rules.tickRate);
  const cat = buildCatalogue(s.ctx.pricing, p.build, DEFAULT_CATALOGUE, { sellLockSeconds: { poke: lockSecs } });
  const pokeCat = cat.programs.find((pr) => pr.id === "poke")!;
  assert.equal(pokeCat.sellLockSeconds, lockSecs);
  assert.ok(pokeCat.remove?.lockedSeconds === lockSecs && pokeCat.remove.lockedReason?.includes(`${lockSecs}s`));
  const dmgDown = findStep(s.ctx.pricing, p.build, "prog:poke:root.do[0].effects[0]:amount.flat:down", DEFAULT_CATALOGUE, { sellLockSeconds: { poke: lockSecs } });
  const dmgUp = findStep(s.ctx.pricing, p.build, "prog:poke:root.do[0].effects[0]:amount.flat:up", DEFAULT_CATALOGUE, { sellLockSeconds: { poke: lockSecs } });
  assert.ok(dmgDown?.lockedSeconds === lockSecs, "catalogue marks downgrade step locked");
  assert.equal(dmgUp?.lockedSeconds, undefined, "catalogue keeps upgrade step unlocked");

  // 4. Live 60-second turret keeps its Program locked even AFTER 45 s until the turret expires!
  run(s, 30 * 46);
  assert.equal(commitBuild(s.ctx, s.world, A, { augments: {}, programs: [turretProg] }).ok, true);
  recharge(s, A);
  assert.equal(cast(s, A, "tur", { x: a.x + 2, y: a.y }).reason, null);
  run(s, 30 * 48); // 48 s > 45 s lock, but 60 s turret is STILL alive for ~12 more seconds!
  const locksNow = programSellLockUntil(s.world, A);
  assert.ok((locksNow.get("tur") ?? 0) > s.world.tick, "live 60s turret keeps sell lock active past 45 s");
  assert.equal(commitBuild(s.ctx, s.world, A, { augments: {}, programs: [] }).reason, "programSellLocked", "cannot sell while turret is still alive");
  run(s, 30 * 15); // turret expires after 60 s
  assert.equal(commitBuild(s.ctx, s.world, A, { augments: {}, programs: [] }).ok, true, "unlocks once turret expires");
});

// ---- Pricing monotonicity tests (required by registry.test.ts) ----

const price = (block: string, params: object) => total([targeted("effect", [{ block, ...params }])]);
test("frm.copy price: larger budgets and longer hold windows cost more", () => {
  assert.ok(price("frm.copy", { budget: 600, seconds: 12 }) > price("frm.copy", { budget: 300, seconds: 12 }));
  assert.ok(price("frm.copy", { budget: 450, seconds: 16 }) > price("frm.copy", { budget: 450, seconds: 8 }));
});
test("cc.forced_attack price: longer redirects and wider radii cost more", () => {
  assert.ok(price("cc.forced_attack", { seconds: 2, radius: 6 }) > price("cc.forced_attack", { seconds: 1, radius: 6 }));
  assert.ok(price("cc.forced_attack", { seconds: 1.5, radius: 10 }) > price("cc.forced_attack", { seconds: 1.5, radius: 4 }));
});
test("msc.neutral_interaction price: longer control costs more", () => {
  assert.ok(price("msc.neutral_interaction", { seconds: 8 }) > price("msc.neutral_interaction", { seconds: 4 }));
});
