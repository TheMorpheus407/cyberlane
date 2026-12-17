// Wave 5 Stealth & Vision tests: vis.stealth, vis.camouflage, vis.true_sight, wld.decoy, vis.disguise, vis.remote_view,
// including strict server-side fog indistinguishability checks (byte-identical enemy PlayerViews).
import assert from "node:assert/strict";
import { test } from "node:test";
import { operative, place, run, scene, send, view } from "../helpers.ts";
import { active, cast, equip, total, A, B } from "../programs.ts";

test("vis.stealth resolver: hides unit from enemy vision with byte-identical fog view, spotted by tower true sight, breaks on cast", () => {
  const mk = (moveX: number) => {
    const s = scene();
    const a = operative(s, A);
    const b = operative(s, B);
    const cloak = active("cloak", [{ block: "vis.stealth", seconds: 3 }]);
    equip(s, B, [cloak]);
    place(s, a, 44, 20);
    place(s, b, 62, 20); // start out of A's vision
    cast(s, B, "cloak");
    run(s, 3);
    // Move stealthed B right next to A (outside A.mid.outer's x=30, r=12 tower true sight) — A must see NOTHING!
    place(s, b, moveX, 20);
    run(s, 3);
    return { s, a, b };
  };
  const x = mk(45);
  const y = mk(47);
  y.b.hp = 123;
  // Byte-identical enemy PlayerView regardless of stealthed Operative's position or Integrity!
  assert.equal(JSON.stringify(view(x.s, A)), JSON.stringify(view(y.s, A)), "stealthed enemy produces byte-identical opponent view");
  assert.equal(view(x.s, A).entities.filter((e) => e.kind === "operative" && e.team === "B").length, 0);
  // Stepping inside enemy tower vision (A.mid.outer at x=30, vision=12) reveals stealthed Operative!
  place(x.s, x.b, 40, 20);
  assert.equal(view(x.s, A).entities.filter((e) => e.kind === "operative" && e.team === "B").length, 1, "enemy tower true sight spots stealth");
  // Casting any Program breaks stealth and reveals B on next tick.
  const ping = active("ping", [{ block: "mob.haste", pct: 0.1, seconds: 1 }]);
  equip(x.s, B, [active("cloak", [{ block: "vis.stealth", seconds: 3 }]), ping]);
  place(x.s, x.b, 45, 20);
  cast(x.s, B, "cloak");
  run(x.s, 3);
  assert.equal(view(x.s, A).entities.filter((e) => e.kind === "operative" && e.team === "B").length, 0);
  cast(x.s, B, "ping");
  run(x.s, 3);
  assert.equal(view(x.s, A).entities.filter((e) => e.kind === "operative" && e.team === "B").length, 1, "casting breaks stealth");
});

test("vis.stealth price: grows with duration", () => {
  const s1 = active("s1", [{ block: "vis.stealth", seconds: 1 }]);
  const s2 = active("s2", [{ block: "vis.stealth", seconds: 4 }]);
  assert.ok(total([s2]) > total([s1]));
});

test("vis.camouflage resolver: hidden outside detectRadius, spotted inside detectRadius", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, B, [active("camo", [{ block: "vis.camouflage", seconds: 10, detectRadius: 5 }])]);
  place(s, a, 38, 20);
  place(s, b, 47, 20); // 9 m away (< 14 m normal vision, > 5 m detectRadius)
  cast(s, B, "camo");
  run(s, 3);
  assert.equal(view(s, A).entities.filter((e) => e.kind === "operative" && e.team === "B").length, 0, "hidden beyond 5 m detectRadius");
  place(s, b, 41.5, 20); // 3.5 m away (< 5 m detectRadius)
  run(s, 1);
  assert.equal(view(s, A).entities.filter((e) => e.kind === "operative" && e.team === "B").length, 1, "spotted inside detectRadius");
});

test("vis.camouflage price: smaller detectRadius and longer duration cost more", () => {
  const wide = active("c1", [{ block: "vis.camouflage", seconds: 8, detectRadius: 9 }]);
  const tight = active("c2", [{ block: "vis.camouflage", seconds: 8, detectRadius: 3 }]);
  const long = active("c3", [{ block: "vis.camouflage", seconds: 20, detectRadius: 6 }]);
  const short = active("c4", [{ block: "vis.camouflage", seconds: 4, detectRadius: 6 }]);
  assert.ok(total([tight]) > total([wide]), "smaller detection radius costs more");
  assert.ok(total([long]) > total([short]), "longer camouflage costs more");
});

test("vis.true_sight resolver: reveals stealthed enemies and cover-hidden enemies within radius", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [active("ts", [{ block: "vis.true_sight", radius: 10, seconds: 3 }], { charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 8 }] } })]);
  equip(s, B, [
    active("cloak", [{ block: "vis.stealth", seconds: 4 }]),
    active("br", [{ block: "ter.brush", range: 10, radius: 2.5, seconds: 20, maxActive: 1 }]),
  ]);
  place(s, a, 38, 20);
  place(s, b, 43, 20);
  cast(s, B, "cloak");
  run(s, 3);
  assert.equal(view(s, A).entities.filter((e) => e.kind === "operative" && e.team === "B").length, 0, "hidden without true sight");
  cast(s, A, "ts");
  run(s, 3);
  assert.equal(view(s, A).entities.filter((e) => e.kind === "operative" && e.team === "B").length, 1, "true sight reveals stealthed enemy");

  // Wait for true sight to expire (3 s + buffer), hide B in cover (ter.brush), verify hidden, then reveal with true sight (3 + 3 <= 6 s / 15 s ceiling).
  run(s, 100);
  cast(s, B, "br", { x: 43, y: 20 });
  // The cast shows the caster for the reveal time (spec v3 section 7, concealment); the hiding begins after it.
  run(s, 3 + s.ctx.rules.revealAfterActTicks);
  assert.ok(b.coverId >= 10000, "enemy stands in cover");
  assert.equal(view(s, A).entities.filter((e) => e.kind === "operative" && e.team === "B").length, 0, "cover-hidden without true sight");
  s.world.players[A].programs[0].charges = 1;
  cast(s, A, "ts");
  run(s, 3);
  assert.equal(view(s, A).entities.filter((e) => e.kind === "operative" && e.team === "B").length, 1, "true sight reveals cover-hidden enemy");
});

test("vis.true_sight price: grows with radius and duration", () => {
  const ch = { charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 12 }] } };
  const base = active("t0", [{ block: "vis.true_sight", radius: 5, seconds: 3 }], ch);
  const wider = active("t1", [{ block: "vis.true_sight", radius: 14, seconds: 3 }], ch);
  const longer = active("t2", [{ block: "vis.true_sight", radius: 5, seconds: 8 }], ch);
  assert.ok(total([wider]) > total([base]), "wider radius costs more");
  assert.ok(total([longer]) > total([base]), "longer duration costs more");
});

test("wld.decoy resolver: spawns walking hologram that fires onDeath when expired or destroyed", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [
    active("dec", [
      {
        block: "wld.decoy",
        distance: 6,
        seconds: 1,
        integrity: 150,
        onDeath: [{ block: "del.nova", radius: 4, effects: [{ block: "dmg.direct", amount: 80, type: "override" }] }],
      },
    ]),
  ]);
  place(s, a, 38, 20);
  place(s, b, 44, 20);
  const b0 = b.hp;
  cast(s, A, "dec", { x: 46, y: 20 });
  run(s, 10);
  const decoys = s.world.entities.filter((e) => e.subtype === "decoy" && e.alive);
  assert.equal(decoys.length, 1, "decoy spawned");
  assert.ok(decoys[0].x > 39, `decoy walked forward: x=${decoys[0].x.toFixed(2)}`);
  const enemyOps = view(s, B).entities.filter((e) => e.team === "A" && e.kind === "operative" && e.seat === A);
  assert.equal(enemyOps.length, 2, "enemy sees decoy masked as owner Operative");
  const allyDecoys = view(s, A).entities.filter((e) => e.kind === "drone" && e.subtype === "decoy");
  assert.equal(allyDecoys.length, 1, "ally sees decoy as summon");
  run(s, 30);
  assert.ok(b0 - b.hp > 60, `decoy exploded on expiry near enemy: lost ${(b0 - b.hp).toFixed(1)}`);
});

test("wld.decoy price: grows with integrity, duration and onDeath burst", () => {
  const base = active("d0", [{ block: "wld.decoy", distance: 6, seconds: 2, integrity: 100 }]);
  const tough = active("d1", [{ block: "wld.decoy", distance: 6, seconds: 2, integrity: 600 }]);
  const longer = active("d2", [{ block: "wld.decoy", distance: 6, seconds: 6, integrity: 100 }]);
  const bomb = active("d3", [{ block: "wld.decoy", distance: 6, seconds: 2, integrity: 100, onDeath: [{ block: "del.nova", radius: 3, effects: [{ block: "dmg.direct", amount: 80 }] }] }]);
  assert.ok(total([tough]) > total([base]), "higher integrity costs more");
  assert.ok(total([longer]) > total([base]), "longer duration costs more");
  assert.ok(total([bomb]) > total([base]), "onDeath burst costs more");
});

test("vis.disguise resolver: shows Operative as Drone to enemies and breaks on damage", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, B, [active("disg", [{ block: "vis.disguise", as: "melee", seconds: 10 }])]);
  equip(s, A, [active("poke", [{ block: "del.nova", radius: 6, effects: [{ block: "dmg.direct", amount: 50, type: "override" }] }])]);
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  cast(s, B, "disg");
  run(s, 3);
  const enemySeen = view(s, A).entities.find((e) => e.team === "B");
  assert.ok(enemySeen && enemySeen.kind === "drone" && enemySeen.subtype === "melee" && enemySeen.seat === -1, "enemy sees a melee Drone");
  const allySeen = view(s, B).entities.find((e) => e.seat === B);
  assert.ok(allySeen && allySeen.kind === "operative", "own team still sees real Operative");
  // Dealing damage breaks the disguise.
  cast(s, A, "poke");
  run(s, 3);
  const revealed = view(s, A).entities.find((e) => e.team === "B");
  assert.ok(revealed && revealed.kind === "operative" && revealed.seat === B, "damage broke disguise");
});

test("vis.disguise price: grows with duration", () => {
  const s1 = active("g1", [{ block: "vis.disguise", as: "melee", seconds: 4 }]);
  const s2 = active("g2", [{ block: "vis.disguise", as: "melee", seconds: 20 }]);
  assert.ok(total([s2]) > total([s1]));
});

test("vis.remote_view resolver: grants vision at remote point, sees cover when placed inside, enforces maxActive, and expires", () => {
  const s = scene();
  const a = operative(s, A);
  const b = operative(s, B);
  equip(s, A, [
    active("eye", [{ block: "vis.remote_view", range: 20, vision: 10, seconds: 4, integrity: 100, maxActive: 1 }], {
      charges: { block: "act.charges", max: 3, sources: [{ block: "rch.time", seconds: 10 }] },
    }),
  ]);
  equip(s, B, [
    active("cloak", [{ block: "vis.stealth", seconds: 4 }]),
    active("br", [{ block: "ter.brush", range: 10, radius: 2.5, seconds: 20, maxActive: 1 }]),
  ]);
  place(s, a, 30, 20);
  place(s, b, 52, 20); // 22 m away -> in fog!
  assert.equal(view(s, A).entities.filter((e) => e.kind === "operative" && e.team === "B").length, 0);
  cast(s, A, "eye", { x: 48, y: 20 });
  run(s, 3);
  assert.equal(view(s, A).entities.filter((e) => e.kind === "operative" && e.team === "B").length, 1, "remote eye reveals enemy in fog");
  // Casting a second eye removes the first (maxActive = 1).
  cast(s, A, "eye", { x: 35, y: 20 });
  run(s, 3);
  assert.equal(s.world.entities.filter((e) => e.kind === "sensor" && e.subtype === "ward" && e.alive).length, 1, "maxActive enforced");
  assert.equal(view(s, A).entities.filter((e) => e.kind === "operative" && e.team === "B").length, 0, "old ward gone, enemy hidden again");
  // Placing a ward inside cover sees a cover-hidden enemy in that patch, then expires after 4 s (120 ticks).
  cast(s, B, "br", { x: 52, y: 20 });
  run(s, 3);
  cast(s, A, "eye", { x: 52, y: 20 });
  run(s, 3);
  assert.equal(view(s, A).entities.filter((e) => e.kind === "operative" && e.team === "B").length, 1, "ward placed in cover reveals cover-hidden enemy");
  run(s, 130);
  assert.equal(s.world.entities.filter((e) => e.kind === "sensor" && e.subtype === "ward" && e.alive).length, 0, "ward expired after 4 s");
  assert.equal(view(s, A).entities.filter((e) => e.kind === "operative" && e.team === "B").length, 0, "enemy hidden again after ward expiry");
  // Attack command targeting a stealthed enemy handle is rejected as notVisible.
  place(s, a, 44, 20);
  place(s, b, 47, 20);
  cast(s, B, "cloak");
  run(s, 3);
  send(s, A, { type: "attack", target: b.alias[0] });
  run(s, s.ctx.windowTicks);
  const rej = view(s, A).events.find((ev) => ev.type === "rejected" && ev.command === "attack");
  assert.ok(rej && rej.type === "rejected" && rej.reason === "notVisible", "attack on stealthed enemy rejected as notVisible");
});

test("vis.remote_view price: grows with vision radius, lifetime, range, integrity and maxActive", () => {
  const base = active("v0", [{ block: "vis.remote_view", range: 6, vision: 6, seconds: 10, integrity: 80, maxActive: 1 }]);
  const moreVision = active("v1", [{ block: "vis.remote_view", range: 6, vision: 16, seconds: 10, integrity: 80, maxActive: 1 }]);
  const longer = active("v2", [{ block: "vis.remote_view", range: 6, vision: 6, seconds: 40, integrity: 80, maxActive: 1 }]);
  const farther = active("v3", [{ block: "vis.remote_view", range: 20, vision: 6, seconds: 10, integrity: 80, maxActive: 1 }]);
  const tougher = active("v4", [{ block: "vis.remote_view", range: 6, vision: 6, seconds: 10, integrity: 300, maxActive: 1 }]);
  const moreActive = active("v5", [{ block: "vis.remote_view", range: 6, vision: 6, seconds: 10, integrity: 80, maxActive: 3 }]);
  assert.ok(total([moreVision]) > total([base]), "wider vision costs more");
  assert.ok(total([longer]) > total([base]), "longer lifetime costs more");
  assert.ok(total([farther]) > total([base]), "longer cast range costs more");
  assert.ok(total([tougher]) > total([base]), "higher integrity costs more");
  assert.ok(total([moreActive]) > total([base]), "higher maxActive costs more");
});
