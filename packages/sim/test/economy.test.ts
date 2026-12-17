import assert from "node:assert/strict";
import { test } from "node:test";
import { buildPlayerView, buildPrice, commitBuild, createDrone, DEFAULT_CATALOGUE, findStep, passiveCreditsAt, quoteBuild, respawnDelay } from "../src/index.ts";
import { hit, operative, orderAttack, place, privateEvents, run, runUntilApplied, scene, send, structure } from "./helpers.ts";
import { total } from "./programs.ts";

test("economy: start Credits and passive income of exactly 3 per second", () => {
  const s = scene();
  assert.deepEqual(s.world.players.map((p) => p.credits), [1100, 1100, 1100, 1100]);
  run(s, 60 * 30);
  assert.deepEqual(s.world.players.map((p) => p.credits), [1280, 1280, 1280, 1280]);
  let total = 0;
  for (let t = 0; t < 30 * 7; t++) total += passiveCreditsAt(t, 3, 30);
  assert.equal(total, 21, "whole Credits, exact over time, also for rates that do not divide the tick rate");
});

test("economy: last hits pay by Drone type; kills by Drones pay nobody", () => {
  const s = scene();
  const a = operative(s, 0);
  const p = s.world.players[0];
  const rewards: [string, number][] = [["melee", 20], ["ranged", 16], ["siege", 45]];
  for (const [type, reward] of rewards) {
    const d = createDrone(s.ctx, s.world, 1, 0, type as "melee", 44, 24);
    const before = p.credits;
    hit(s, d, 9999, a);
    run(s, 1);
    assert.ok(p.credits - before >= reward && p.credits - before <= reward + 1, `${type}: ${p.credits - before}`);
  }
  assert.equal(p.lastHits, 3);

  const victim = createDrone(s.ctx, s.world, 1, 0, "melee", 44, 24);
  const killer = createDrone(s.ctx, s.world, 0, 0, "melee", 43, 24);
  const before = s.world.players.map((x) => x.credits);
  hit(s, victim, 9999, killer);
  run(s, 1);
  assert.ok(s.world.players.every((x, i) => x.credits - before[i] <= 1), "only passive income");
  assert.equal(p.lastHits, 3);
});

test("economy: a denied Drone pays the nearest enemy Operative 40 %, and nobody if none is near", () => {
  const s = scene();
  const a = operative(s, 0);
  const enemyNear = operative(s, 2);
  const enemyFar = operative(s, 3);
  place(s, a, 36, 20);
  place(s, enemyNear, 46, 20);
  const own = createDrone(s.ctx, s.world, 0, 0, "melee", 38, 22);
  own.speed = 0;
  own.hp = 30;
  place(s, own, 38, 22);
  const before = s.world.players.map((p) => p.credits);
  orderAttack(s, 0, own, true);
  run(s, 20);
  assert.equal(own.alive, false);
  assert.equal(s.world.players[0].denies, 1);
  assert.equal(s.world.players[0].lastHits, 0);
  const gained = s.world.players.map((p, i) => p.credits - before[i]);
  assert.ok(gained[2] >= 8 && gained[2] <= 10, `the near enemy gets 8 of 20, got ${gained[2]}`);
  assert.ok(gained[0] <= 2 && gained[3] <= 2, "nobody else is paid");
  assert.ok(enemyFar.alive);

  // No enemy within the reward range: the Credits are simply gone.
  const t = scene();
  const b = operative(t, 0);
  place(t, b, 36, 20);
  const lone = createDrone(t.ctx, t.world, 0, 0, "ranged", 38, 22);
  lone.speed = 0;
  lone.hp = 30;
  place(t, lone, 38, 22);
  const start = t.world.players.map((p) => p.credits);
  orderAttack(t, 0, lone, true);
  run(t, 20);
  assert.equal(t.world.players[0].denies, 1);
  assert.ok(t.world.players.every((p, i) => p.credits - start[i] <= 2));
});

test("economy: kill 300 to the killer, 150 shared among those who helped in the last 10 s", () => {
  const s = scene();
  const victim = operative(s, 2);
  const before = s.world.players.map((p) => p.credits);
  hit(s, victim, 100, operative(s, 0));
  run(s, 5 * 30);
  hit(s, victim, 9999, operative(s, 1));
  run(s, 1);
  const gained = s.world.players.map((p, i) => p.credits - before[i]);
  const passive = gained[3];
  assert.equal(gained[1] - passive, 300);
  assert.equal(gained[0] - passive, 150);
  assert.deepEqual([s.world.players[1].kills, s.world.players[0].assists, s.world.players[2].deaths], [1, 1, 1]);
  const kill = s.world.events.find((e) => e.type === "kill");
  assert.ok(kill && kill.type === "kill");
  assert.deepEqual([kill.killerSeat, kill.victimSeat, kill.assistSeats], [1, 2, [0]]);
});

test("economy: help older than the assist window does not count", () => {
  const s = scene();
  const victim = operative(s, 2);
  hit(s, victim, 100, operative(s, 0));
  run(s, 11 * 30);
  hit(s, victim, 9999, operative(s, 1));
  run(s, 1);
  assert.equal(s.world.players[0].assists, 0);
  assert.equal(s.world.players[1].kills, 1);
});

test("economy: a kill by a tower or Drone goes to the player who last damaged the victim", () => {
  const s = scene();
  const victim = operative(s, 2);
  hit(s, victim, 100, operative(s, 0));
  run(s, 30);
  hit(s, victim, 9999, structure(s, "A.mid.outer"));
  run(s, 1);
  assert.equal(s.world.players[0].kills, 1);
  assert.equal(s.world.players[0].assists, 0);

  const t = scene();
  hit(t, operative(t, 2), 9999, structure(t, "A.mid.outer"));
  run(t, 1);
  assert.deepEqual(t.world.players.map((p) => p.kills), [0, 0, 0, 0], "nobody helped: no kill is credited");
  assert.equal(t.world.players[2].deaths, 1);
});

test("shop: the price is P(E) over the whole build and a transaction costs the difference", () => {
  const s = scene();
  const price = (augments: Record<string, number>): number => buildPrice(s.ctx, { augments });
  assert.equal(price({}), 0, "the regulation Operative is free");
  const weapon = price({ weapon: 1 });
  const integrity = price({ integrity: 1 });
  assert.equal(weapon, findStep(s.ctx.pricing, { augments: {} }, "stat:weapon:up", DEFAULT_CATALOGUE)?.cost);
  assert.equal(integrity, findStep(s.ctx.pricing, { augments: {} }, "stat:integrity:up", DEFAULT_CATALOGUE)?.cost);
  assert.ok(weapon > 0 && integrity > 0, "power has a positive price");
  assert.ok(Math.abs(price({ compute: 1, vision: 1 }) - (price({ compute: 1 }) + price({ vision: 1 }))) <= 1, "stats that do not interact add up");
  // Attack and Integrity price each other only through the exchange term, which ships switched off (balance round 3).
  assert.ok(Math.abs(price({ weapon: 4, integrity: 4 }) - (price({ weapon: 4 }) + price({ integrity: 4 }))) <= 1, "attack and Integrity add up");
  const exchange = (augments: Record<string, number>): number => total([], augments, { coefficients: { exchangeShare: 0.75 } });
  assert.ok(exchange({ weapon: 4, integrity: 4 }) > exchange({ weapon: 4 }) + exchange({ integrity: 4 }) + 100, "with the exchange term they cost more together than apart");
  // Stats that multiply each other price each other: damage per attack times attacks per second.
  assert.ok(price({ weapon: 5, fireRate: 5 }) > price({ weapon: 5 }) + price({ fireRate: 5 }) + 100, "weapon and fire rate together cost more than apart");
  assert.ok(price({ integrity: 5, plating: 5 }) > price({ integrity: 5 }) + price({ plating: 5 }), "Integrity and Plating likewise");
  const q = quoteBuild(s.ctx, s.world, 0, { augments: { weapon: 1 } });
  assert.deepEqual(q, { ok: true, cost: weapon, refund: 0, reason: null, price: weapon, revision: 0, errors: [] });
});

test("shop: purchases only in the own base or while dead", () => {
  const s = scene();
  const a = operative(s, 0);
  assert.equal(quoteBuild(s.ctx, s.world, 0, { augments: { weapon: 1 } }).ok, true, "at the spawn point");
  place(s, a, 40, 20);
  const away = quoteBuild(s.ctx, s.world, 0, { augments: { weapon: 1 } });
  assert.deepEqual([away.ok, away.reason, away.cost], [false, "notInBase", buildPrice(s.ctx, { augments: { weapon: 1 } })], "the price is still quoted");
  send(s, 0, { type: "commit", build: { augments: { weapon: 1 } } });
  runUntilApplied(s);
  assert.equal(privateEvents(s, 0, "rejected")[0].reason, "notInBase");
  assert.equal(a.atkDamage, 50);
  hit(s, a, 9999, operative(s, 2));
  run(s, 1);
  assert.equal(a.alive, false);
  send(s, 0, { type: "commit", build: { augments: { weapon: 1 } } });
  runUntilApplied(s);
  assert.equal(s.world.players[0].build.augments.weapon, 1, "a dead Operative may shop");
  assert.equal(a.atkDamage, 65);
});

test("shop: a transaction is checked as a whole and booked as a whole", () => {
  const s = scene();
  const p = s.world.players[0];
  const a = operative(s, 0);
  const snapshot = (): string => JSON.stringify([p.credits, p.spent, p.build, a.atkDamage, a.maxHp, a.hp, a.speed, a.atkCooldown, a.plating]);
  const before = snapshot();
  const refused: [unknown, string][] = [
    [{ augments: { weapon: 2, integrity: 1 } }, "insufficientCredits"],
    [{ augments: { rocket: 1 } }, "unknownAugment"],
    [{ augments: { weapon: 1.5 } }, "invalidLevel"],
    [{ augments: { weapon: -1 } }, "invalidLevel"],
    [{ augments: { weapon: 1000 } }, "aboveMaxLevel"],
    [{ levels: {} }, "malformedBuild"],
    [null, "malformedBuild"],
  ];
  for (const [build, reason] of refused) {
    const q = commitBuild(s.ctx, s.world, 0, build);
    assert.equal(q.ok, false);
    assert.equal(q.reason, reason);
    assert.equal(snapshot(), before, `nothing changes when the transaction is refused (${reason})`);
  }
  const cost = buildPrice(s.ctx, { augments: { weapon: 1, integrity: 1 } });
  p.credits = cost;
  const ok = commitBuild(s.ctx, s.world, 0, { augments: { weapon: 1, integrity: 1 } });
  assert.deepEqual([ok.ok, ok.cost, ok.reason, ok.price, ok.revision], [true, cost, null, cost, 1], "the commit answers with the new revision");
  assert.equal(p.credits, 0);
  assert.equal(p.spent, cost);
  assert.equal(p.price, cost, "the standing price of the build is kept for the public view");
  assert.equal(a.atkDamage, 65);
  assert.equal(a.maxHp, 750);
  assert.equal(a.hp, 600, "a higher maximum does not refill: current Integrity keeps its absolute value (v2 section 6)");
  assert.deepEqual(p.build.augments, {
    attackRange: 0,
    bandwidth: 0,
    bandwidthRegen: 0,
    chassis: 0,
    compute: 0,
    critChance: 0,
    energy: 0,
    energyRegen: 0,
    fireRate: 0,
    firewall: 0,
    healPower: 0,
    integrity: 1,
    integrityRegen: 0,
    kineticPen: 0,
    lifesteal: 0,
    mobility: 0,
    plating: 0,
    projectileSpeed: 0,
    rechargeHaste: 0,
    resilience: 0,
    techPen: 0,
    vision: 0,
    weapon: 1,
  });
  assert.deepEqual(p.build.programs, []);
});

test("shop: every Augment changes its stat; a smaller build refunds sellRefund times the drop", () => {
  const s = scene();
  const p = s.world.players[0];
  const a = operative(s, 0);
  p.credits = 100000;
  const full = {
    augments: {
      weapon: 2,
      integrity: 2,
      integrityRegen: 4,
      plating: 3,
      firewall: 2,
      fireRate: 5,
      attackRange: 4,
      projectileSpeed: 3,
      mobility: 4,
      vision: 5,
      compute: 3,
      bandwidth: 2,
      bandwidthRegen: 3,
      energy: 2,
      energyRegen: 4,
    },
  };
  const bought = commitBuild(s.ctx, s.world, 0, full);
  assert.equal(bought.ok, true);
  assert.equal(bought.refund, 0);
  assert.equal(a.atkDamage, 80);
  assert.equal(a.atkRange, 8);
  assert.ok(Math.abs(a.projSpeed * 30 - 40) < 1e-9, "projectile speed rises by 5 m/s per level");
  assert.equal(a.maxHp, 900);
  assert.ok(Math.abs(a.regen * 30 - 6) < 1e-9, "Integrity regeneration rises by 1/s per level");
  assert.equal(a.plating, 50);
  assert.equal(a.firewall, 40);
  assert.equal(a.atkCooldown, 20, "1.5 attacks per second");
  assert.equal(a.speed, 6 / 30);
  assert.equal(a.vision, 19);
  assert.equal(a.compute, 60);
  assert.deepEqual([a.bwMax, a.enMax], [500, 150]);
  assert.ok(Math.abs(a.bwRegen * 30 - 9) < 1e-9 && Math.abs(a.enRegen * 30 - 20) < 1e-9, "resource regeneration has its own Augments");
  assert.deepEqual([a.bw, a.en], [300, 100], "larger pools are not refilled by the purchase");
  const view = buildPlayerView(s.ctx, s.world, 0);
  assert.ok(Math.abs(view.self.regen - 6) < 1e-9);
  assert.ok(Math.abs(view.self.bandwidthRegen - 9) < 1e-9);
  assert.ok(Math.abs(view.self.energyRegen - 20) < 1e-9);
  assert.ok(Math.abs(view.self.projectileSpeed - 40) < 1e-9);
  assert.equal(view.self.visionRange, 19);
  assert.equal(view.self.attackRange, 8);

  a.hp = 850;
  const credits = p.credits;
  const earnedBefore = p.earned;
  const beforePrice = buildPrice(s.ctx, full);
  const afterPrice = buildPrice(s.ctx, { augments: { weapon: 1 } });
  const expectedRefund = Math.floor(s.ctx.rules.credits.sellRefund * (beforePrice - afterPrice));
  const q = commitBuild(s.ctx, s.world, 0, { augments: { weapon: 1 } });
  assert.deepEqual([q.ok, q.cost, q.refund, q.reason], [true, 0, expectedRefund, null]);
  assert.equal(p.credits, credits + expectedRefund, "refund returns sellRefund * (P(old) - P(new))");
  assert.equal(p.earned, earnedBefore, "a refund never inflates earned Credits");
  assert.equal(a.atkDamage, 65);
  assert.equal(a.atkRange, 6);
  assert.ok(Math.abs(a.projSpeed * 30 - 25) < 1e-9);
  assert.equal(a.vision, 14);
  assert.equal(a.maxHp, 600);
  assert.equal(a.hp, 600, "current Integrity is clamped to the lower maximum");
  assert.deepEqual([a.bwMax, a.bw], [300, 300]);
  // Restoring the larger build costs the difference again, and does not hand the Integrity back.
  const again = commitBuild(s.ctx, s.world, 0, { augments: { weapon: 1, integrity: 2 } });
  assert.equal(again.cost, buildPrice(s.ctx, { augments: { weapon: 1, integrity: 2 } }) - buildPrice(s.ctx, { augments: { weapon: 1 } }));
  assert.deepEqual([a.maxHp, a.hp], [900, 600]);
});

test("shop: upgraded vision reaches beyond the regulation 14 m through the spatial vision search", () => {
  const s = scene();
  const a = operative(s, 0);
  const enemy = operative(s, 2);
  s.world.players[0].credits = 50000;
  place(s, a, 30, 20);
  place(s, enemy, 50, 20);
  run(s, 1);
  assert.equal(buildPlayerView(s.ctx, s.world, 0).entities.some((e) => e.seat === 2), false, "20 m away is hidden at 14 m vision");
  place(s, a, 6, 18);
  assert.equal(commitBuild(s.ctx, s.world, 0, { augments: { vision: 8 } }).ok, true);
  assert.equal(a.vision, 22);
  place(s, a, 30, 20);
  run(s, 1);
  assert.equal(buildPlayerView(s.ctx, s.world, 0).entities.some((e) => e.seat === 2), true, "22 m vision spots the enemy 20 m away");
});

test("shop: attackRange, projectileSpeed, vision and regeneration price monotonically with expected synergies", () => {
  const s = scene();
  const p = (augments: Record<string, number>): number => buildPrice(s.ctx, { augments });
  // Every new Augment costs strictly more at every level up to its cap.
  for (const id of ["attackRange", "projectileSpeed", "integrityRegen", "bandwidthRegen", "energyRegen", "vision"] as const) {
    let prev = 0;
    for (let lv = 1; lv <= s.ctx.rules.augments[id].maxLevel; lv++) {
      const now = p({ [id]: lv });
      assert.ok(now > prev, `${id} lv ${lv} (${now}) > lv ${lv - 1} (${prev})`);
      prev = now;
    }
  }
  // Range and vision are convex: later metres cost more than earlier ones.
  assert.ok(p({ attackRange: 8 }) - p({ attackRange: 4 }) > p({ attackRange: 4 }), "attackRange is convex");
  assert.ok(p({ vision: 8 }) - p({ vision: 4 }) > p({ vision: 4 }), "vision is convex");
  // Range and projectile speed scale with Weapon Power and Fire Rate.
  assert.ok(p({ weapon: 6, attackRange: 4 }) > p({ weapon: 6 }) + p({ attackRange: 4 }) + 100, "attackRange prices Weapon Power");
  assert.ok(p({ weapon: 6, projectileSpeed: 5 }) > p({ weapon: 6 }) + p({ projectileSpeed: 5 }) + 20, "projectileSpeed prices Weapon Power");
  assert.ok(p({ attackRange: 6, projectileSpeed: 5 }) > p({ attackRange: 6 }) + p({ projectileSpeed: 5 }) + 10, "projectileSpeed scales with range");
});

test("shop: sending the same transaction twice costs once", () => {
  const s = scene();
  send(s, 0, { type: "commit", build: { augments: { weapon: 1 } } });
  runUntilApplied(s);
  send(s, 0, { type: "commit", build: { augments: { weapon: 1 } } });
  runUntilApplied(s);
  assert.equal(s.world.players[0].spent, buildPrice(s.ctx, { augments: { weapon: 1 } }));
  assert.equal(s.world.players[0].revision, 2, "both commits were booked; the second one cost nothing");
});

test("respawn: delay grows with match time up to the cap", () => {
  const r = scene().ctx.rules;
  assert.equal(respawnDelay(r, 0), 8 * 30);
  assert.equal(respawnDelay(r, 59 * 30), 8 * 30, "steps per full minute");
  assert.equal(respawnDelay(r, 5 * 60 * 30), (8 + 5 * 2) * 30);
  assert.equal(respawnDelay(r, 60 * 60 * 30), 40 * 30);
});

test("respawn: a dead Operative returns at its spawn point with full Integrity and keeps its purchases", () => {
  const s = scene();
  const a = operative(s, 0);
  commitBuild(s.ctx, s.world, 0, { augments: { integrity: 1 } });
  place(s, a, 40, 20);
  send(s, 0, { type: "move", x: 50, y: 24 });
  runUntilApplied(s);
  hit(s, a, 9999, operative(s, 2));
  run(s, 1);
  assert.equal(a.alive, false);
  assert.equal(a.order, 0);
  send(s, 0, { type: "move", x: 50, y: 24 });
  runUntilApplied(s);
  assert.equal(privateEvents(s, 0, "rejected")[0].reason, "dead");
  run(s, 8 * 30 - 10);
  assert.equal(a.alive, false);
  run(s, 12);
  assert.equal(a.alive, true);
  assert.deepEqual([a.x, a.y], [6, 18]);
  assert.equal(a.hp, 750);
  assert.equal(s.world.players[0].build.augments.integrity, 1);
});

test("base: fast regeneration inside the own base, slow outside", () => {
  const s = scene();
  const home = operative(s, 0);
  const away = operative(s, 1);
  place(s, away, 40, 20);
  home.hp = 300;
  away.hp = 300;
  run(s, 30);
  assert.ok(Math.abs(home.hp - (300 + 2 + 0.2 * 600)) < 1e-6, `in the base 20 % of maximum per second plus 2: ${home.hp}`);
  assert.ok(Math.abs(away.hp - 302) < 1e-6, `outside 2 per second: ${away.hp}`);
  const enemy = operative(s, 2);
  place(s, enemy, 8, 20);
  enemy.hp = 300;
  run(s, 30);
  assert.ok(Math.abs(enemy.hp - 302) < 1e-6, "the enemy base does not heal");
});
