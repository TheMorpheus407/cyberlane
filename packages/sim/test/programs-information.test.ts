// Information tests for Programs: everything a Program creates goes through the same vision filter as the rest.
// Builds (definitions and standing values) are public; charges, resources and what happens in the fog are not.
// Where possible the test is indistinguishability: two worlds that differ only in hidden state must give
// byte-identical views to the team that cannot see the difference.
import assert from "node:assert/strict";
import { test } from "node:test";
import { buildTeamView } from "../src/index.ts";
import type { PlayerView } from "../src/index.ts";
import { hit, operative, place, run, runUntilApplied, send, view } from "./helpers.ts";
import type { Scene } from "./helpers.ts";
import { A, B, HIT_50, active, cast, duel, equip, programState, targeted } from "./programs.ts";

const SHOT = active("shot", [{ block: "del.line", range: 40, width: 1.2, speed: 15, onHit: [HIT_50, { block: "cc.slow", pct: 0.4, seconds: 2 }] }]);
const POOL = active("pool", [{ block: "del.circle", range: 12, radius: 1, atPoint: [{ block: "wld.zone", radius: 3, seconds: 6, effects: [{ block: "dmg.direct", amount: 5, type: "override" }] }] }]);
const LATE = active("late", [{ block: "del.circle", range: 12, radius: 2.5, delay: 2, effects: [HIT_50] }]);
const WINDUP = active("windup", [{ block: "del.line", range: 12, width: 1, speed: 20, onHit: [HIT_50] }], { castTime: 1 });
const ZAP = targeted("zap", [HIT_50], 14);

function sameView(x: Scene, y: Scene, seat: number, message: string): void {
  assert.equal(JSON.stringify(view(x, seat)), JSON.stringify(view(y, seat)), message);
}

function events(v: PlayerView, type: string): Record<string, unknown>[] {
  return v.events.filter((e) => e.type === type) as unknown as Record<string, unknown>[];
}

/**
 * Team A's Operative stands at x = 20. Its team's outer Node at (30, 20) sees 12 m, so along y = 17 team A sees
 * to about x = 41.6. Team B's Operative stands in the fog at x = 46.
 */
function fog(): Scene {
  const s = duel(26);
  place(s, operative(s, A), 20, 17);
  place(s, operative(s, B), 46, 17);
  equip(s, B, [SHOT, POOL, LATE, WINDUP, ZAP]);
  return s;
}

test("information: builds are public, with definitions and standing price, also for enemies nobody sees", () => {
  const s = fog();
  const v = view(s, A);
  const enemy = v.players[B];
  assert.deepEqual(enemy.build.programs.map((p) => p.id), ["shot", "pool", "late", "windup", "zap"]);
  assert.equal((enemy.build.programs[0].root as { block: string }).block, "act.active", "the whole definition, normalised");
  assert.ok(enemy.buildPrice > 500, "and what the build is worth");
  assert.equal(enemy.programs, null, "but not its charges");
  assert.equal(enemy.credits, null);
  const own = view(s, B);
  assert.deepEqual(own.self.programs.map((p) => [p.id, p.charges, p.maxCharges]), [["shot", 1, 1], ["pool", 1, 1], ["late", 1, 1], ["windup", 1, 1], ["zap", 1, 1]]);
  assert.equal(view(s, 3).players[B].programs?.length, 5, "team mates see each other's charges");
  // A view cannot be used to change a build.
  assert.throws(() => {
    (v.players[B].build.programs[0] as { id: string }).id = "hacked";
  });
  v.players[B].build.programs.length = 0;
  assert.equal(view(s, A).players[B].build.programs.length, 5);
});

test("information: charges, resources and wind-ups of an unseen enemy do not change what the other team is told", () => {
  const x = fog();
  const y = fog();
  // In y the enemy has spent charges and resources, is in the middle of a wind-up and has toggled nothing visible.
  const e = operative(y, B);
  programState(y, B, "shot").charges = 0;
  programState(y, B, "pool").fill = 0.7;
  e.bw = 12;
  e.en = 3;
  cast(y, B, "windup", { x: 60, y: 17 });
  cast(x, B, "late", { x: 58, y: 17 });
  // Bring both worlds to the same tick, with different things going on in the fog.
  const until = Math.max(x.world.tick, y.world.tick) + 12;
  run(x, until - x.world.tick);
  run(y, until - y.world.tick);
  assert.equal(x.world.tick, y.world.tick);
  assert.ok(y.world.players[B].casting !== null && x.world.entities.some((e) => e.kind === "zone"), "a wind-up in one, a telegraph in the other");
  sameView(x, y, A, "team A's view is byte-identical");
  assert.equal(JSON.stringify(buildTeamView(x.ctx, x.world, 0)), JSON.stringify(buildTeamView(y.ctx, y.world, 0)));
});

test("information: a cast is perceived only by those who see the caster; a shot from the fog is seen when it enters vision", () => {
  const s = fog();
  const a = operative(s, A);
  const c = cast(s, B, "shot", { x: 20, y: 17 });
  assert.equal(c.reason, null);
  const va = view(s, A);
  assert.equal(events(va, "cast").length, 0, "team A did not see the cast");
  assert.equal(va.entities.filter((e) => e.kind === "projectile").length, 0, "nor the shot, 26 m away");
  assert.equal(events(view(s, B), "cast").length, 1, "the caster's team did");
  let seenAt = -1;
  for (let i = 0; i < 60 && seenAt < 0; i++) {
    run(s, 1);
    const shots = view(s, A).entities.filter((e) => e.kind === "projectile");
    if (shots.length > 0) {
      seenAt = shots[0].x;
      assert.equal(shots[0].subtype, "program");
      assert.deepEqual([shots[0].vx, shots[0].vy, shots[0].radius], [-15, 0, 0.6], "what is seen of it: where it flies and how wide it is");
      assert.equal(shots[0].sourceId, null, "not who fired it");
      assert.equal(shots[0].program, null, "and not which Program it is: the id would name the owner");
    }
  }
  assert.ok(seenAt > 41 && seenAt <= 41.7, `it appears at the edge of the team's vision: x = ${seenAt}`);
  run(s, 60);
  // The hit: damage is perceived (the target is its own unit), the source is not.
  assert.ok(a.hp < 600);
  const slowed = view(s, A).self.effects;
  assert.deepEqual(slowed.map((f) => [f.kind, f.value, f.hostile]), [["slow", 0.4, true]], "its own status is shown");
});

test("information: damage from an unseen owner names neither the owner nor the Program; from a seen one it names both", () => {
  const s = fog();
  const a = operative(s, A);
  cast(s, B, "shot", { x: 20, y: 17 });
  let dmg: Record<string, unknown>[] = [];
  for (let i = 0; i < 80 && dmg.length === 0; i++) {
    run(s, 1);
    dmg = events(view(s, A), "damage").filter((e) => e.target === a.alias[0]);
  }
  assert.equal(dmg.length, 1);
  assert.deepEqual([dmg[0].attacker, dmg[0].program, dmg[0].sourceKind], [null, null, "program"], "hit from the fog");
  // Seen: the same damage with attribution.
  const t = duel(8);
  equip(t, B, [ZAP]);
  cast(t, B, "zap", { target: operative(t, A) });
  const seen = events(view(t, A), "damage")[0];
  assert.deepEqual([seen.attacker, seen.program], [operative(t, B).alias[0], "zap"]);
  const castSeen = events(view(t, A), "cast")[0];
  assert.deepEqual([castSeen.caster, castSeen.program, castSeen.aim, castSeen.target], [operative(t, B).alias[0], "zap", "enemy", operative(t, A).alias[0]]);
});

test("information: a visible wind-up shows the Program and the aim point; a cast on a hidden ally does not give its position away", () => {
  const s = duel(8);
  equip(s, B, [WINDUP, active("mend", [{ block: "del.target_ally", range: 30, effects: [{ block: "def.heal", amount: 50 }] }], { castTime: 1 })]);
  cast(s, B, "windup", { x: 30, y: 19 });
  const foe = view(s, A).entities.find((e) => e.seat === B);
  assert.ok(foe && foe.casting);
  assert.deepEqual([foe.casting.program, foe.casting.kind, foe.casting.x, foe.casting.y], ["windup", "windup", 30, 19]);
  assert.ok(foe.casting.ticksLeft > 20 && foe.casting.ticksLeft <= 30);
  run(s, 60);
  // The ally of B stands in its base, far outside team A's vision.
  const mate = operative(s, 3);
  const c = cast(s, B, "mend", { target: mate });
  assert.equal(c.reason, null);
  const ev = events(view(s, A), "cast")[0];
  assert.equal(ev.target, null, "the unseen target is not named");
  assert.deepEqual([ev.x, ev.y], [operative(s, B).x, operative(s, B).y], "and its position is not in the event");
  const casting = view(s, A).entities.find((e) => e.seat === B)?.casting;
  assert.deepEqual([casting?.x, casting?.y], [null, null], "nor in the wind-up");
});

test("information: zones and telegraphs are seen where the team has vision, with their owner only if the owner is seen", () => {
  const s = fog();
  cast(s, B, "pool", { x: 44, y: 17 }, 2);
  cast(s, B, "late", { x: 38, y: 17 }, 2);
  // The pool lies at x = 44, outside team A's vision (to about 41.6); the telegraph at 38 inside it.
  let v = view(s, A);
  assert.deepEqual(v.zones.map((z) => [z.kind, z.x, z.radius, z.team, z.sourceId, z.program]), [["telegraph", 38, 2.5, "B", null, null]]);
  assert.ok((v.zones[0].ticksLeft as number) > 40 && (v.zones[0].ticksLeft as number) <= 60, "with the time until it hits");
  assert.equal(v.entities.filter((e) => (e.kind as string) === "zone").length, 0, "zones are not mixed into the entity list");
  assert.equal(view(s, B).zones.length, 2, "the owner's team sees both");
  assert.equal(view(s, B).zones[0].program, "pool");
  place(s, operative(s, A), 31, 16);
  run(s, 2);
  v = view(s, A);
  assert.deepEqual(v.zones.map((z) => z.kind).sort(), ["telegraph", "zone"], "a step forward and the pool is in sight");
});

test("information: a hidden trap is invisible to the other team until a unit of theirs comes close", () => {
  const withTrap = duel(20);
  const without = duel(20);
  const mine = active("mine", [{ block: "wld.trap", range: 12, radius: 1, revealRange: 3, onTrigger: [HIT_50] }]);
  for (const s of [withTrap, without]) equip(s, A, [mine]);
  cast(withTrap, A, "mine", { x: 46, y: 17 });
  run(without, withTrap.world.tick - without.world.tick);
  // Team B's Operative stands 10 m from the trap and sees its caster, but not the trap. The cast was seen;
  // it is the same in both worlds only if no cast happened, so compare the snapshots without the events.
  const strip = (s: Scene): string => {
    const v = view(s, B);
    return JSON.stringify({ ...v, events: [], players: v.players.map((p) => ({ ...p, programs: null })) });
  };
  run(withTrap, 3);
  run(without, 3);
  assert.equal(view(withTrap, B).zones.length, 0);
  assert.equal(strip(withTrap), strip(without), "the trap changes nothing team B can observe");
  place(withTrap, operative(withTrap, B), 48.5, 17);
  run(withTrap, 2);
  const z = view(withTrap, B).zones;
  assert.deepEqual(z.map((t) => [t.kind, t.x, t.team]), [["trap", 46, "A"]], "2.5 m away it is seen");
});

test("information: statuses and shields are seen with the unit that carries them, and not without it", () => {
  const s = duel(8);
  const b = operative(s, B);
  equip(s, B, [active("ward", [{ block: "def.shield", amount: 120, seconds: 6 }, { block: "st.buff", stat: "weaponPower", amount: 25, seconds: 6 }])]);
  cast(s, B, "ward", {}, 1);
  const seen = view(s, A).entities.find((e) => e.seat === B);
  assert.ok(seen);
  assert.equal(seen.shield, 120);
  assert.deepEqual(seen.effects.map((f) => [f.kind, f.name, f.value, f.hostile]), [["shield", "", 120, false], ["buff", "weaponPower", 25, false]]);
  // In cover the unit and everything on it are gone from the view.
  place(s, b, 40, 24);
  place(s, operative(s, A), 36, 20);
  // Its cast showed it for the reveal time (spec v3 section 7, concealment); cover hides it once that is over.
  run(s, s.ctx.rules.revealAfterActTicks);
  assert.equal(view(s, A).entities.filter((e) => e.seat === B).length, 0);
  // A heal is perceived only by those who see the unit healed: here one in the fog (a cast from cover would show
  // the caster, spec v3 section 7, concealment).
  place(s, b, 60, 20);
  equip(s, B, [active("mend", [{ block: "def.heal", amount: 50 }])]);
  b.hp = 300;
  cast(s, B, "mend");
  assert.equal(events(view(s, A), "heal").length, 0);
  assert.equal(events(view(s, B), "heal").length, 1);
  hit(s, b, 1, operative(s, 3));
});

test("information: quotes are private and say nothing about anyone else", () => {
  const s = duel(8);
  s.world.players[A].credits = 100;
  const q = cast(s, A, "nothing");
  assert.equal(q.reason, "unknownProgram");
  const x = duel(8);
  const y = duel(8);
  // In y the enemy holds a large build; the price a player is quoted for its own build is the same.
  equip(y, B, [SHOT, POOL, ZAP], { weapon: 5 });
  equip(x, B, []);
  for (const w of [x, y]) {
    place(w, operative(w, A), 6, 18);
    w.world.players[A].credits = 500;
  }
  const quoted = (w: Scene): unknown[] => {
    send(w, A, { type: "quote", build: { augments: { weapon: 1 }, programs: [ZAP] } });
    runUntilApplied(w);
    return view(w, A).events.filter((e) => e.type === "quote");
  };
  const qx = quoted(x);
  const qy = quoted(y);
  assert.equal(qx.length, 1);
  assert.deepEqual(qx, qy, "the same answer whatever the enemy holds");
  assert.equal(view(y, B).events.filter((e) => e.type === "quote").length, 0, "nobody else hears of it");
});
