// Information tests: a team's view must contain nothing it cannot see, and no number from which that could be
// worked out. The strongest form used here is indistinguishability: two worlds that differ only in hidden state
// must produce byte-identical views for the team that cannot see the difference.
import assert from "node:assert/strict";
import { test } from "node:test";
import { buildTeamView, createDrone, getEntity } from "../src/index.ts";
import type { Entity, PlayerView } from "../src/index.ts";
import type { Scene } from "./helpers.ts";
import { aliasFor, hit, operative, orderAttack, place, privateEvents, run, runUntilApplied, scene, send, structure, view } from "./helpers.ts";
import { equip } from "./programs.ts";

function enemyOperatives(v: PlayerView): PlayerView["entities"] {
  return v.entities.filter((e) => e.kind === "operative" && e.team !== v.team);
}

function assertSameView(x: Scene, y: Scene, seat: number, message: string): void {
  assert.equal(JSON.stringify(view(x, seat)), JSON.stringify(view(y, seat)), message);
}

/** Team A watches the lane from x = 30; everything beyond about x = 44 is fog. */
function fogScene(): Scene {
  const s = scene();
  place(s, operative(s, 0), 30, 22);
  place(s, operative(s, 1), 26, 18);
  place(s, operative(s, 3), 72, 22);
  return s;
}

test("fog: an enemy out of vision range is not in the view, in range it is, with true values", () => {
  const s = fogScene();
  const enemy = operative(s, 2);
  place(s, enemy, 60, 22);
  assert.equal(enemyOperatives(view(s, 0)).length, 0);
  place(s, enemy, 42, 22);
  const seen = enemyOperatives(view(s, 0));
  assert.equal(seen.length, 1);
  assert.deepEqual([seen[0].x, seen[0].y, seen[0].integrity, seen[0].seat], [42, 22, 600, 2]);
  assert.equal(seen[0].id, aliasFor(s, 0, enemy));
  place(s, enemy, 60, 22);
  assert.equal(enemyOperatives(view(s, 0)).length, 0, "gone again when it leaves");
});

test("fog: whatever an unseen enemy does or is, the view stays byte-identical", () => {
  const x = fogScene();
  const y = fogScene();
  place(x, operative(x, 2), 60, 22);
  place(y, operative(y, 2), 66, 17);
  operative(y, 2).hp = 123;
  y.world.players[2].credits = 4321;
  assertSameView(x, y, 0, "at the start");
  for (let w = 0; w < 40; w++) {
    // The hidden Operative walks around inside the fog in one world only.
    if (w % 10 === 0) send(y, 2, { type: "move", x: 58 + (w % 20), y: 16 + (w % 3) * 4 });
    run(x, 3);
    run(y, 3);
    assertSameView(x, y, 0, `window ${w}, seat 0`);
    assertSameView(x, y, 1, `window ${w}, seat 1`);
  }
  assert.notEqual(JSON.stringify(view(x, 2)), JSON.stringify(view(y, 2)), "its own team does see the difference");
});

test("cover: a unit in a cover patch is hidden from outside and seen from inside the same patch", () => {
  const s = fogScene();
  const enemy = operative(s, 2);
  place(s, operative(s, 0), 36, 22);
  place(s, enemy, 40, 24);
  assert.equal(enemy.coverId, 0);
  assert.equal(enemyOperatives(view(s, 0)).length, 0, "four metres away with a clear line, yet hidden");
  assert.equal(view(s, 2).self.inCover, true);
  place(s, operative(s, 1), 41.5, 24.5);
  assert.equal(enemyOperatives(view(s, 0)).length, 1, "an ally inside the patch reveals it to the whole team");
  place(s, operative(s, 1), 26, 18);
  place(s, enemy, 40, 21.5);
  assert.equal(enemyOperatives(view(s, 0)).length, 1, "outside the patch it is visible");
});

test("cover: position and Integrity inside cover do not show in the other team's view", () => {
  const x = fogScene();
  const y = fogScene();
  for (const s of [x, y]) place(s, operative(s, 0), 36, 22);
  place(x, operative(x, 2), 38.5, 24);
  place(y, operative(y, 2), 42, 24.8);
  operative(y, 2).hp = 50;
  for (let w = 0; w < 10; w++) {
    run(x, 3);
    run(y, 3);
    assertSameView(x, y, 0, `window ${w}`);
  }
});

test("walls: an enemy behind a wall is hidden even at short distance", () => {
  const s = fogScene();
  const enemy = operative(s, 2);
  place(s, operative(s, 0), 40, 16);
  place(s, enemy, 40, 6);
  assert.equal(enemyOperatives(view(s, 0)).length, 0, "ten metres away, wall in between");
  place(s, operative(s, 0), 34.5, 6.5);
  assert.equal(enemyOperatives(view(s, 0)).length, 1, "with a clear line it is seen");
  const x = fogScene();
  const y = fogScene();
  for (const t of [x, y]) place(t, operative(t, 0), 40, 16);
  place(x, operative(x, 2), 38, 6);
  place(y, operative(y, 2), 43, 5.5);
  assertSameView(x, y, 0, "where exactly it stands behind the wall does not show");
});

test("projectile from the fog: the shot and the damage are perceived, the shooter is not", () => {
  const s = fogScene();
  const victim = operative(s, 0);
  const shooter = operative(s, 2);
  // Out of the victim's sight (14 m) and inside its own bought reach (15 m). Cover would not do since 2026-11-23:
  // an attack from cover shows the attacker for a while (concealment.test.ts).
  equip(s, 2, [], { attackRange: 18 });
  place(s, victim, 40, 19.5);
  place(s, shooter, 54.8, 19.5);
  assert.equal(enemyOperatives(view(s, 0)).length, 0, "the shooter stands in the fog");
  send(s, 2, { type: "attack", target: aliasFor(s, 2, victim) });
  const shooterAlias = aliasFor(s, 0, shooter);
  const events: PlayerView["events"] = [];
  let sawProjectile = false;
  for (let w = 0; w < 12; w++) {
    run(s, 3);
    const v = view(s, 0);
    events.push(...v.events);
    assert.equal(enemyOperatives(v).length, 0, "the shooter never appears");
    for (const e of v.entities) {
      if (e.kind !== "projectile") continue;
      sawProjectile = true;
      assert.equal(e.sourceId, null, "a visible projectile does not name an unseen shooter");
      assert.equal(e.targetId, v.self.id);
    }
    for (const t of v.structures) assert.notEqual(t.targetId, shooterAlias);
  }
  assert.ok(sawProjectile, "the projectile is visible once it is inside the team's vision");
  const damage = events.filter((e) => e.type === "damage");
  assert.ok(damage.length >= 1, "the hit is perceived");
  for (const d of damage) {
    assert.ok(d.type === "damage" && d.attacker === null, "without the attacker");
    assert.ok(d.type === "damage" && d.sourceKind === "basicAttack" && d.amount > 0);
  }
  assert.equal(events.filter((e) => e.type === "attack").length, 0, "the launch itself was not seen");
  assert.ok(view(s, 2).events.length >= 0 && victim.hp < 600);
});

test("projectile from the fog: the shooter's hidden state does not change what the victim's team sees", () => {
  const build = (shooterHp: number): Scene => {
    const s = fogScene();
    equip(s, 2, [], { attackRange: 18 });
    place(s, operative(s, 0), 40, 19.5);
    place(s, operative(s, 2), 54.8, 19.5);
    operative(s, 2).hp = shooterHp;
    operative(s, 2).maxHp = 2000;
    send(s, 2, { type: "attack", target: aliasFor(s, 2, operative(s, 0)) });
    return s;
  };
  const x = build(2000);
  const y = build(77);
  for (let w = 0; w < 15; w++) {
    run(x, 3);
    run(y, 3);
    assertSameView(x, y, 0, `window ${w}`);
  }
});

test("handles: activity in the fog does not shift the numbers a team is given", () => {
  const build = (hiddenFight: boolean): Scene => {
    const s = fogScene();
    run(s, 30 * 30 + 1);
    const hidden = operative(s, 2);
    place(s, hidden, 37, 6);
    if (hiddenFight) {
      // The enemy clears the camp in the alley: projectiles are created and die, out of team A's sight.
      const camp = getEntity(s.world, s.world.camps[0].members[0]) as Entity;
      send(s, 2, { type: "attack", target: aliasFor(s, 2, camp) });
    }
    run(s, 10 * 30);
    return s;
  };
  const x = build(true);
  const y = build(false);
  assert.ok(x.world.nextId > y.world.nextId, "the hidden fight did consume entity ids");
  assertSameView(x, y, 0, "team A notices nothing of it");
  // Now something new comes into view in both worlds: it must get the same handle in both.
  const dx = createDrone(x.ctx, x.world, 1, 0, "melee", 38, 22);
  const dy = createDrone(y.ctx, y.world, 1, 0, "melee", 38, 22);
  for (const [s, d] of [[x, dx], [y, dy]] as [Scene, Entity][]) {
    d.speed = 0;
    place(s, d, 38, 22);
  }
  assert.notEqual(dx.id, dy.id);
  assert.equal(aliasFor(x, 0, dx), aliasFor(y, 0, dy));
  assertSameView(x, y, 0, "identical views although the real ids differ");
  assert.ok(view(x, 0).entities.some((e) => e.id === aliasFor(x, 0, dx) && e.kind === "drone"));
});

test("handles: an old handle cannot be used to probe whether an unseen unit still lives", () => {
  const s = fogScene();
  const a = operative(s, 0);
  const alive = createDrone(s.ctx, s.world, 1, 0, "melee", 40, 22);
  const doomed = createDrone(s.ctx, s.world, 1, 0, "melee", 41, 21);
  for (const d of [alive, doomed]) {
    d.speed = 0;
    d.atkDamage = 0;
  }
  place(s, alive, 40, 22);
  place(s, doomed, 41, 21);
  const aliasAlive = aliasFor(s, 0, alive);
  const aliasDoomed = aliasFor(s, 0, doomed);
  assert.ok(aliasAlive > 0 && aliasDoomed > 0, "both were seen once");
  // Both leave team A's sight; one of them then dies there.
  place(s, alive, 62, 22);
  place(s, doomed, 63, 21);
  hit(s, doomed, 9999, operative(s, 3));
  run(s, 1);
  assert.equal(getEntity(s.world, doomed.id), undefined);
  const reasons: unknown[] = [];
  for (const target of [aliasAlive, aliasDoomed, 424242]) {
    send(s, 0, { type: "attack", target });
    runUntilApplied(s);
    reasons.push(privateEvents(s, 0, "rejected")[0].reason);
    assert.equal(a.order, 0);
  }
  assert.deepEqual(reasons, ["notVisible", "notVisible", "notVisible"]);
});

test("structures: public state is always present, Integrity only while the structure is seen", () => {
  const x = fogScene();
  const y = fogScene();
  const gate = structure(y, "B.mid.gate");
  const outer = structure(y, "B.mid.outer");
  outer.hp = 17;
  gate.hp = 1;
  assertSameView(x, y, 0, "damage to unseen enemy structures does not show");
  const v = view(y, 0);
  const seenOuter = v.structures.find((t) => t.mapId === "B.mid.outer");
  assert.ok(seenOuter);
  assert.deepEqual([seenOuter.visible, seenOuter.integrity, seenOuter.status, seenOuter.vulnerable], [false, null, "up", true]);
  const own = v.structures.find((t) => t.mapId === "A.mid.outer");
  assert.deepEqual([own?.visible, own?.integrity], [true, 2500]);
  place(y, operative(y, 0), 40, 22);
  assert.equal(view(y, 0).structures.find((t) => t.mapId === "B.mid.outer")?.integrity, 17, "seen from close by");
  // Destruction is public, with or without vision.
  place(y, operative(y, 0), 30, 22);
  hit(y, outer, 9999, operative(y, 3));
  run(y, 1);
  const after = view(y, 0);
  assert.equal(after.structures.find((t) => t.mapId === "B.mid.outer")?.status, "destroyed");
  assert.ok(after.events.some((e) => e.type === "structure" && e.change === "destroyed"));
});

test("players: enemy Credits, last hits and life state are private; own team's are shared", () => {
  const s = fogScene();
  const v = view(s, 0);
  for (const p of v.players) {
    if (p.team === "A") {
      assert.equal(p.credits, 1100);
      assert.equal(p.alive, true);
      assert.equal(p.lastHits, 0);
    } else {
      assert.deepEqual([p.credits, p.lastHits, p.alive, p.respawnTick], [null, null, null, null]);
    }
    assert.deepEqual(
      Object.keys(p.build.augments).sort(),
      [
        "attackRange",
        "bandwidth",
        "bandwidthRegen",
        "chassis",
        "compute",
        "critChance",
        "energy",
        "energyRegen",
        "fireRate",
        "firewall",
        "healPower",
        "integrity",
        "integrityRegen",
        "kineticPen",
        "lifesteal",
        "mobility",
        "plating",
        "projectileSpeed",
        "rechargeHaste",
        "resilience",
        "techPen",
        "vision",
        "weapon",
      ],
      "builds are public",
    );
  }
  assert.equal(v.self.credits, 1100);
});

test("events: unseen deaths and damage stay unseen; the kill feed is public but carries no position", () => {
  const s = fogScene();
  const enemyDrone = createDrone(s.ctx, s.world, 1, 0, "melee", 66, 22);
  enemyDrone.speed = 0;
  place(s, enemyDrone, 66, 22);
  hit(s, enemyDrone, 100, operative(s, 3));
  hit(s, enemyDrone, 9999, operative(s, 3));
  place(s, operative(s, 2), 64, 20);
  hit(s, operative(s, 2), 9999, operative(s, 1));
  run(s, 1);
  const v = view(s, 0);
  assert.equal(v.events.filter((e) => e.type === "damage" || e.type === "death").length, 0);
  const kill = v.events.find((e) => e.type === "kill");
  assert.deepEqual(kill, { type: "kill", tick: s.world.tick - 1, victimSeat: 2, killerSeat: 1, assistSeats: [] });
  // Credits earned are told to the earner only.
  assert.ok(view(s, 1).events.some((e) => e.type === "credits" && e.reason === "kill"));
  assert.ok(!v.events.some((e) => e.type === "credits"));
});

test("views: dead units are not shown, and a view shares nothing with the world or with other views", () => {
  const s = fogScene();
  const enemy = operative(s, 2);
  place(s, enemy, 40, 22);
  hit(s, enemy, 9999, operative(s, 0));
  run(s, 1);
  assert.equal(enemyOperatives(view(s, 0)).length, 0);
  assert.equal(view(s, 2).self.alive, false);
  assert.ok(view(s, 2).self.respawnIn > 0);

  const v = view(s, 0);
  const pristine = JSON.stringify(view(s, 0));
  v.self.x = -1;
  v.entities.length = 0;
  v.players[0].build.augments.weapon = 99;
  for (const e of v.events) (e as { tick: number }).tick = -5;
  v.structures[0].x = 12345;
  assert.equal(JSON.stringify(view(s, 0)), pristine, "tampering with a view changes nothing");
  assert.equal(s.world.players[0].build.augments.weapon, 0);
});

test("views: the team view is the player view without the private part", () => {
  const s = fogScene();
  run(s, 3);
  const team = buildTeamView(s.ctx, s.world, 0);
  const player = view(s, 0);
  assert.deepEqual(team.entities, player.entities);
  assert.deepEqual(team.structures, player.structures);
  assert.ok(!("self" in team));
  // An attack order on something the team cannot see is refused; a visible target is accepted.
  send(s, 0, { type: "attack", target: aliasFor(s, 0, structure(s, "B.mid.outer")) });
  runUntilApplied(s);
  assert.equal(view(s, 0).self.order, "none");
  place(s, operative(s, 2), 34, 22);
  orderAttack(s, 0, operative(s, 2));
  const mine = view(s, 0).self;
  assert.deepEqual([mine.order, mine.targetId], ["attack", aliasFor(s, 0, operative(s, 2))]);
});
