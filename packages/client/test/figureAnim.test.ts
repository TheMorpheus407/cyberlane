// The figure's clip choice: state to clip, markers on the shot and the end of the wind-up, cross-fades, the
// flinch, and the own Operative driven by the prediction (in the frame of the input, no second start for the
// server's event, back to the base state when a cast is refused). Uses the real clip table of the figures.
import assert from "node:assert/strict";
import { test } from "node:test";
import table from "../../../art/models/operatives/operatives_table.json" with { type: "json" };
import { FIGURES } from "@cyberlane/protocol";
import type { ClipName, ClipTable, FigureState, Layer } from "../src/game/figureAnim.ts";
import { attackClipFor, castClipFor, CLIPS, ClipDirector } from "../src/game/figureAnim.ts";

const CLIP_TABLE = table.clips as unknown as ClipTable;
const STAND: FigureState = { alive: true, speed: 0, stunned: false, channel: null, victory: false };
const RUN: FigureState = { ...STAND, speed: 5 };

function director(): ClipDirector {
  return new ClipDirector(CLIP_TABLE, { runSpeed: table.figures.lux.runSpeed });
}

/** Steps the director at 60 fps from `from` to `to` (seconds) and returns the last layers. */
function run(d: ClipDirector, from: number, to: number, s: FigureState): Layer[] {
  let out: Layer[] = [];
  for (let t = from; t <= to + 1e-9; t += 1 / 60) out = d.update(t, s);
  return out;
}

function main(layers: Layer[]): Layer {
  const base = layers.filter((l) => !l.additive);
  return base.reduce((a, b) => (b.weight > a.weight ? b : a));
}

function baseSum(layers: Layer[]): number {
  return layers.filter((l) => !l.additive).reduce((s, l) => s + l.weight, 0);
}

test("figure table: the ten figures of the protocol, one skeleton, the nineteen shared clips", () => {
  assert.deepEqual(Object.keys(table.figures).sort(), [...FIGURES].sort());
  assert.deepEqual(Object.keys(table.clips).sort(), [...CLIPS].sort());
  for (const id of FIGURES) {
    const f = table.figures[id];
    assert.ok(f.runSpeed > 1 && f.height > 1.4 && f.height < 2.3, id);
  }
  assert.equal(typeof (table.clips.attack_ranged.markers as Record<string, unknown>).fire, "number");
  assert.equal(typeof (table.clips.cast_point.markers as Record<string, unknown>).cast, "number");
  assert.equal(typeof (table.clips.cast_cone.markers as Record<string, unknown>).cast, "number");
  assert.equal(typeof (table.clips.cast_target.markers as Record<string, unknown>).cast, "number");
});

test("state to clip: idle, run, stun, channel, uplink, victory, death; weights always add up to one", () => {
  const d = director();
  const cases: [FigureState, ClipName][] = [
    [STAND, "idle"],
    [RUN, "run"],
    [{ ...RUN, stunned: true }, "stun"],
    [{ ...STAND, channel: "channel" }, "channel"],
    [{ ...STAND, channel: "uplink" }, "uplink"],
    [{ ...STAND, victory: true }, "victory"],
    [STAND, "idle"],
    [{ ...STAND, alive: false }, "death"],
  ];
  let t = 0;
  for (const [s, clip] of cases) {
    const layers = run(d, t, t + 0.6, s);
    t += 0.6;
    assert.equal(d.chosen, clip);
    assert.equal(main(layers).clip, clip);
    assert.ok(Math.abs(baseSum(layers) - 1) < 1e-6, `weights of ${clip}`);
  }
});

test("cross-fades: run to idle blends over a fifth of a second, no jump", () => {
  const d = director();
  run(d, 0, 1, RUN);
  const first = d.update(1 + 1 / 60, STAND);
  const run1 = first.find((l) => l.clip === "run");
  const idle1 = first.find((l) => l.clip === "idle");
  assert.ok(run1 && idle1, "both play in the first frame of the change");
  assert.ok(run1.weight > 0.8 && idle1.weight < 0.2, JSON.stringify(first));
  const later = run(d, 1 + 2 / 60, 1.3, STAND);
  assert.deepEqual(
    later.map((l) => l.clip),
    ["idle"],
  );
});

test("the run clip's time scale follows the ground speed and is capped", () => {
  const slow = new ClipDirector(CLIP_TABLE, { runSpeed: table.figures.oma.runSpeed });
  slow.update(0, RUN);
  const a = slow.update(0.1, RUN).find((l) => l.clip === "run")?.time ?? 0;
  // OMA plants her feet at 1.58 m/s; at 5 m/s the clip would run 3.2 times as fast, the cap holds it at 2.6.
  assert.ok(Math.abs(a - 0.26) < 0.01, `phase after 0.1 s: ${a}`);
  const lux = director();
  lux.update(0, { ...STAND, speed: 2 });
  const b = lux.update(0.1, { ...STAND, speed: 2 }).find((l) => l.clip === "run")?.time ?? 0;
  assert.ok(Math.abs(b - (0.1 * 2) / table.figures.lux.runSpeed) < 0.01, `phase at 2 m/s: ${b}`);
});

test("attacks: the fire marker lands on the shot; melee when the target stands within reach", () => {
  assert.equal(attackClipFor(6.5, 0.5, 0.5), "attack_ranged");
  assert.equal(attackClipFor(2.0, 0.5, 0.5), "attack_melee");
  const d = director();
  run(d, 0, 0.5, STAND);
  d.attack(0.5, "attack_ranged");
  const fire = table.clips.attack_ranged.markers.fire;
  // The fade-in takes 0.05 s; by then the clip is past its marker by the fade minus the lead.
  const layers = run(d, 0.5, 0.55, STAND);
  const atk = layers.find((l) => l.clip === "attack_ranged");
  assert.ok(atk, "attack plays");
  assert.ok(Math.abs(atk.time - (fire - 0.03 + 0.05)) < 0.02, `clip time ${atk.time}`);
  assert.equal(d.chosen, "attack_ranged");
  // After the clip it is back to idle.
  run(d, 0.55, 1.4, STAND);
  assert.equal(d.chosen, "idle");
  // Walking off cuts the attack once the shot is out.
  d.attack(2, "attack_ranged");
  run(d, 2, 2.15, STAND);
  run(d, 2.15, 2.2, RUN);
  assert.equal(d.chosen, "run");
  // Foreseen repeated attack coils smoothly before release and hits the fire marker without delaying the shot.
  const p = director();
  run(p, 0, 0.5, STAND);
  p.prepAttack(0.5, "attack_ranged", 0.12);
  const coil = run(p, 0.5, 0.56, STAND).find((l) => l.clip === "attack_ranged");
  assert.ok(coil && coil.time > 0 && coil.time < fire, `coil time ${coil?.time}`);
  p.attack(0.62, "attack_ranged", true);
  const rel = p.update(0.62, STAND).find((l) => l.clip === "attack_ranged");
  assert.ok(rel && Math.abs(rel.time - fire) < 0.015, `release time ${rel?.time}`);
});

test("casts: the clip by shape, its cast marker at the end of the wind-up", () => {
  assert.equal(castClipFor("line", "point"), "cast_line");
  assert.equal(castClipFor("cone", "point"), "cast_cone");
  assert.equal(castClipFor("circle", "point"), "cast_point");
  assert.equal(castClipFor("target", "enemy"), "cast_target");
  assert.equal(castClipFor("nova", "none"), "cast_self");
  assert.equal(castClipFor("self", "none"), "cast_self");
  assert.equal(castClipFor("move", "point"), "dash");
  const mark = table.clips.cast_point.markers.cast;
  // A short wind-up (0.1 s): the clip starts part-way and reaches its marker after 0.1 s.
  const d = director();
  run(d, 0, 0.3, STAND);
  d.cast(0.3, "cast_point", 0.1);
  let layers: Layer[] = [];
  for (let t = 0.3; t <= 0.4 + 1e-9; t += 0.1 / 6) layers = d.update(t, STAND);
  const c = layers.find((l) => l.clip === "cast_point");
  assert.ok(c && Math.abs(c.time - mark) < 0.005, `time at the end of the wind-up: ${c?.time}`);
  // A long wind-up (1 s) plays the lead-in slower: still on the marker when the effect comes.
  const e = director();
  run(e, 0, 0.3, STAND);
  e.cast(0.3, "cast_line", 1.0);
  const mid = run(e, 0.3, 0.8, STAND).find((l) => l.clip === "cast_line");
  assert.ok(mid && mid.time > 0 && mid.time < table.clips.cast_line.markers.cast, `before the marker: ${mid?.time}`);
  const end = run(e, 0.8, 1.3, STAND).find((l) => l.clip === "cast_line");
  assert.ok(end && Math.abs(end.time - table.clips.cast_line.markers.cast) < 0.02, `on the marker: ${end?.time}`);
});

test("own Operative from the prediction: the cast clip in the frame of the release, refused casts taken back", () => {
  const d = director();
  run(d, 0, 0.5, STAND);
  // Release at 0.5 s: the game calls cast() with predicted = true and updates in the same frame.
  d.cast(0.5, "cast_line", 0.1, true);
  const same = d.update(0.5, STAND);
  assert.equal(d.chosen, "cast_line", "the clip is chosen in the frame of the release");
  assert.ok(same.some((l) => l.clip === "cast_line"));
  // The server's cast event for the same cast arrives ~0.2 s later; the game does not trigger again (it is marked
  // as predicted), so the clip keeps its time.
  const before = run(d, 0.5, 0.7, STAND).find((l) => l.clip === "cast_line")?.time ?? -1;
  assert.ok(before > table.clips.cast_line.markers.cast, `past the marker: ${before}`);
  // A refused prediction: back to idle at once.
  d.cast(2, "cast_point", 0.15, true);
  run(d, 2, 2.1, STAND);
  assert.equal(d.chosen, "cast_point");
  d.takeBack(2.1);
  run(d, 2.1, 2.2, STAND);
  assert.equal(d.chosen, "idle");
  assert.equal(d.stats.takenBack, 1);
  // A server-driven action (not predicted) is not taken back by a refusal of another command.
  d.attack(3, "attack_ranged", false);
  d.takeBack(3.05);
  run(d, 3, 3.1, STAND);
  assert.equal(d.chosen, "attack_ranged");
});

test("hits add a flinch on top of running; stun overrides it; the flinch is rate-limited", () => {
  const d = director();
  run(d, 0, 0.5, RUN);
  d.hit(0.5);
  const layers = run(d, 0.5, 0.6, RUN);
  const flinch = layers.find((l) => l.additive);
  assert.ok(flinch && flinch.clip === "hit" && flinch.weight > 0.3, JSON.stringify(layers));
  assert.equal(main(layers).clip, "run", "the legs keep running");
  d.hit(0.65);
  assert.equal(d.stats.hits, 1, "a second hit within 0.3 s does not restart the flinch");
  const stunned = run(d, 0.6, 0.7, { ...RUN, stunned: true });
  assert.ok(!stunned.some((l) => l.additive), "no flinch while stunned");
});

test("dashes from fast travel; jumps are not dashes; death holds, respawn plays, walking ends the respawn", () => {
  const d = director();
  run(d, 0, 0.3, STAND);
  run(d, 0.3, 0.45, { ...STAND, speed: 20 });
  assert.equal(d.chosen, "dash");
  run(d, 0.45, 0.8, STAND);
  assert.equal(d.chosen, "idle", "after the recovery");
  run(d, 1, 1.02, { ...STAND, speed: 300 });
  assert.notEqual(d.chosen, "dash", "a blink or a correction is a jump");
  d.death(2);
  const dead = run(d, 2, 5, STAND);
  assert.equal(d.chosen, "death");
  assert.ok(Math.abs(main(dead).time - (table.clips.death.duration - 1e-4)) < 1e-3, "holds the last frame");
  assert.ok(d.ledPower(5) < 0.01, "the light is off");
  d.respawn(10);
  run(d, 10, 10.5, STAND);
  assert.equal(d.chosen, "respawn");
  run(d, 10.5, 10.6, RUN);
  assert.equal(d.chosen, "run", "an order to walk ends getting up");
});

test("uplink lifecycle: channel loop accelerates with progress, snaps into uplink_depart, and lands with uplink_arrive", () => {
  const d = director();
  run(d, 0, 0.3, STAND);
  const early = run(d, 0.3, 0.5, { ...STAND, channel: "uplink", uplinkProgress: 0.1, uplinkAnticipation: 0 });
  assert.equal(d.chosen, "uplink");
  assert.equal(main(early).clip, "uplink");
  const dep = run(d, 0.5, 0.7, { ...STAND, channel: "uplink", uplinkProgress: 0.96, uplinkAnticipation: 0.7 });
  assert.equal(d.chosen, "uplink_depart");
  assert.equal(main(dep).clip, "uplink_depart");
  // A wavering estimate does not send her back into the channel loop for a frame.
  run(d, 0.7, 0.72, { ...STAND, channel: "uplink", uplinkProgress: 0.97, uplinkAnticipation: 0 });
  assert.equal(d.chosen, "uplink_depart");
  d.uplinkArrive(0.7);
  const arr = run(d, 0.7, 0.82, STAND);
  assert.equal(d.chosen, "uplink_arrive");
  assert.equal(main(arr).clip, "uplink_arrive");
  run(d, 0.82, 1.0, RUN);
  assert.equal(d.chosen, "run", "walking off cuts arrival recovery after landing cushion");
});

test("attack combo variants cycle across consecutive swings and reset after an idle pause", () => {
  const d = new ClipDirector(CLIP_TABLE, {
    runSpeed: table.figures.sudo.runSpeed,
    attackVariants: { attack_ranged: ["attack_ranged", "attack_ranged_2", "attack_ranged_3"] },
  });
  run(d, 0, 0.3, STAND);
  d.attack(0.3, "attack_ranged");
  assert.equal(main(run(d, 0.3, 0.38, STAND)).clip, "attack_ranged");
  assert.equal(d.chosen, "attack_ranged");
  assert.equal(d.lastAttackVariant, 0);
  d.attack(0.95, "attack_ranged");
  assert.equal(main(run(d, 0.95, 1.03, STAND)).clip, "attack_ranged_2");
  assert.equal(d.lastAttackVariant, 1);
  d.attack(1.6, "attack_ranged");
  assert.equal(main(run(d, 1.6, 1.68, STAND)).clip, "attack_ranged_3");
  assert.equal(d.lastAttackVariant, 2);
  d.attack(2.25, "attack_ranged");
  assert.equal(main(run(d, 2.25, 2.33, STAND)).clip, "attack_ranged");
  assert.equal(d.lastAttackVariant, 0);
  // After a > 1.85 s gap, the combo restarts cleanly at Hit 1.
  d.attack(5.0, "attack_ranged");
  assert.equal(main(run(d, 5.0, 5.08, STAND)).clip, "attack_ranged");
  assert.equal(d.lastAttackVariant, 0);
});

test("facial expressions follow combat state and blink periodically during idle", () => {
  const d = director();
  run(d, 0, 0.5, STAND);
  assert.equal(d.expression(0.5), "smirk");
  assert.equal(d.expression(4.25), "blink", "periodic idle blink");
  d.attack(1.0, "attack_ranged");
  run(d, 1.0, 1.1, STAND);
  assert.equal(d.expression(1.1), "focus");
  d.hit(1.15);
  assert.equal(d.expression(1.2), "startled");
  run(d, 1.5, 2.2, { ...STAND, victory: true });
  assert.equal(d.expression(2.2), "happy");
});

test("dashAnticipate holds coiled launch wind-up until fast dash velocity arrives, without affecting default figures", () => {
  const halo = new ClipDirector(CLIP_TABLE, { runSpeed: table.figures.halo.runSpeed, dashAnticipate: true });
  run(halo, 0, 0.5, STAND);
  // Cast stride with 0.15 s wind-up; server velocity arrives 0.35 s after cast press.
  halo.dash(0.65);
  for (let t = 0.5; t <= 0.84; t += 1 / 60) {
    const layers = halo.update(t, STAND);
    assert.equal(halo.chosen, "dash", `stays coiled in dash at t=${t.toFixed(3)}`);
    const dashLayer = layers.find((l) => l.clip === "dash");
    assert.ok(dashLayer && dashLayer.time <= 0.25, `stays in coiled anticipation phase (${dashLayer?.time})`);
  }
  // Fast dash travel arrives: continues smoothly through slide without restarting a second dash track.
  const slideLayers = run(halo, 0.85, 1.0, { ...STAND, speed: 20 });
  assert.equal(halo.chosen, "dash");
  assert.equal(slideLayers.filter((l) => l.clip === "dash").length, 1);
  // Decelerates and finishes recovery cleanly back to idle.
  run(halo, 1.0, 1.4, STAND);
  assert.equal(halo.chosen, "idle");

  // Refused dash prediction cancels coiled anticipation immediately via takeBack.
  halo.dash(2.15);
  halo.update(2.02, STAND);
  assert.equal(halo.chosen, "dash");
  halo.takeBack(2.04);
  run(halo, 2.04, 2.2, STAND);
  assert.equal(halo.chosen, "idle");

  // Default figures (dashAnticipate omitted/false) retain original immediate-dash timing.
  const def = director();
  run(def, 0, 0.5, STAND);
  def.dash(0.65);
  run(def, 0.5, 0.85, STAND);
  assert.equal(def.chosen, "idle");
});
