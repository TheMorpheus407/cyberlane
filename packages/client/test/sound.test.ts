// Sound rules: which event makes which sound (damage types, material hits, Program shapes, structures, objectives,
// confirmations), the effect pool with reserved slots, group caps and gaps, and Operative voice lines without overlap.
import assert from "node:assert/strict";
import { existsSync, readdirSync } from "node:fs";
import { dirname, join } from "node:path";
import { test } from "node:test";
import { fileURLToPath } from "node:url";
import type { MapData, ViewEvent } from "@cyberlane/protocol";
import { FIGURES } from "@cyberlane/protocol";
import district from "../../../content/maps/district.json" with { type: "json" };
import type { EventContext, SoundEvent, UnitInfo } from "../src/audio/soundMap.ts";
import { areaSound, eventSounds, figureAttackVariants, operativeAttackSounds, SOUNDS, VOICE_COOLDOWN, VOICE_LINES, VOICE_PRIORITY, VoiceDirector, VoicePool } from "../src/audio/soundMap.ts";
import { DEFAULT_AUDIO_SETTINGS } from "../src/audio/settingsModel.ts";
import { killLines, speaksOn, type VoiceOccasion } from "../src/audio/voiceDirector.ts";
import { announcementsOf } from "../src/game/objectives.ts";

const repo = join(dirname(fileURLToPath(import.meta.url)), "..", "..", "..");

function ctx(units: Record<number, UnitInfo>, selfId = 1, look = "tech", myTeam = "A"): EventContext {
  return { unit: (id) => (id === null ? null : (units[id] ?? null)), selfId, myTeam, look: () => look };
}

const U = {
  self: { kind: "operative", subtype: "", x: 10, y: 10, team: "A" },
  enemyOp: { kind: "operative", subtype: "", x: 14, y: 10, team: "B" },
  melee: { kind: "drone", subtype: "melee", x: 20, y: 10, team: "B" },
  ranged: { kind: "drone", subtype: "ranged", x: 21, y: 10, team: "B" },
  siege: { kind: "drone", subtype: "siege", x: 22, y: 10, team: "B" },
  outer: { kind: "structure", subtype: "outer", x: 40, y: 10, team: "B" },
  gate: { kind: "structure", subtype: "gate", x: 50, y: 10, team: "B" },
  core: { kind: "structure", subtype: "core", x: 60, y: 10, team: "B" },
  hound: { kind: "neutral", subtype: "hounds", x: 30, y: 30 },
  disc: { kind: "neutral", subtype: "discs", x: 31, y: 30 },
  vendor: { kind: "neutral", subtype: "vendor", x: 32, y: 30 },
} satisfies Record<string, UnitInfo>;
const IDS: Record<number, UnitInfo> = { 1: U.self, 2: U.enemyOp, 3: U.melee, 4: U.ranged, 5: U.siege, 6: U.outer, 7: U.gate, 8: U.core, 9: U.hound, 10: U.disc, 11: U.vendor };

function ids(ev: SoundEvent, look = "tech"): string[] {
  return eventSounds(ev, ctx(IDS, 1, look)).map((r) => r.id);
}

test("every sound the game plays is a file of the sound list, and every effect file is played", () => {
  const files = new Set<string>();
  for (const group of readdirSync(join(repo, "art/audio/sfx"))) {
    const dir = join(repo, "art/audio/sfx", group);
    if (!existsSync(dir) || group.endsWith(".mp3") || group.endsWith(".jsonl")) continue;
    for (const f of readdirSync(dir)) if (f.endsWith(".ogg")) files.add(f.slice(0, -4));
  }
  for (const id of Object.keys(SOUNDS)) assert.ok(files.has(id), `${id} has no file`);
  for (const f of files) assert.ok(f in SOUNDS, `${f} is never played`);
  // All previously open/usable items have been rebuilt to final.
  const nonFinal = Object.entries(SOUNDS).filter(([, s]) => s.status !== "final").map(([id]) => id);
  assert.deepEqual(nonFinal, []);
});

test("attacks: each attacker its own sound; Operatives use dedicated basic attacks", () => {
  assert.deepEqual(ids({ type: "attack", attacker: 3, target: 4 }), ["drone_melee_attack"]);
  assert.deepEqual(ids({ type: "attack", attacker: 4, target: 3 }), ["drone_ranged_shot"]);
  assert.deepEqual(ids({ type: "attack", attacker: 5, target: 6 }), ["drone_siege_mortar_fire"]);
  assert.deepEqual(ids({ type: "attack", attacker: 6, target: 1 }), ["node_shot"]);
  assert.deepEqual(ids({ type: "attack", attacker: 7, target: 1 }), ["gate_volley"]);
  assert.deepEqual(ids({ type: "attack", attacker: 9, target: 1 }), ["hound_bite"]);
  assert.deepEqual(ids({ type: "attack", attacker: 10, target: 1 }), ["swarm_attack"]);
  assert.deepEqual(ids({ type: "attack", attacker: 11, target: 1 }), ["vendor_snap"]);
  const own = eventSounds({ type: "attack", attacker: 1, target: 2 }, ctx(IDS))[0];
  const other = eventSounds({ type: "attack", attacker: 2, target: 1 }, ctx(IDS))[0];
  assert.equal(own.id, "op_attack_ranged");
  assert.ok((own.boost ?? 0) > (other.boost ?? 0));
  assert.deepEqual([own.x, own.y], [10, 10], "placed at the attacker");
  const melee = eventSounds({ type: "attack", attacker: 1, target: 2 }, { ...ctx(IDS), isMelee: () => true })[0];
  assert.equal(melee.id, "op_attack_melee");
});

test("hits by material and damage type, own hits, incoming damage (<40% darker), heavy scaling, shield, silent ticks", () => {
  const hit = (
    target: number,
    attacker: number | null,
    damageType: string,
    program: string | null,
    sourceKind = program ? "program" : "basicAttack",
    absorbed = 0,
    amount = 30,
    extra: Partial<EventContext> = {},
  ) => eventSounds({ type: "damage", target, attacker, damageType, sourceKind, program, amount, absorbed }, { ...ctx(IDS, 1, damageType), ...extra });

  // Local player landing Program hits gets own_hit_confirm + Program hit cue.
  assert.deepEqual(hit(2, 1, "kinetic", "needle").map((r) => r.id), ["own_hit_confirm", "kinetic_hit"]);
  assert.deepEqual(hit(2, 1, "tech", "zap").map((r) => r.id), ["own_hit_confirm", "tech_hit"]);
  assert.deepEqual(hit(2, 1, "override", "glitch").map((r) => r.id), ["own_hit_confirm", "override_hit"]);

  // Local player taking damage: scaled by maxIntegrity share (poke -> light tick, chunk -> armor crack, <40% -> darker, <30% -> distress).
  const unitsSelfHp: Record<number, UnitInfo> = { ...IDS, 1: { ...U.self, maxIntegrity: 600, integrity: 540 } };
  const incNormal = hit(1, 2, "kinetic", null, "basicAttack", 0, 45, { selfIntegrityRatio: 0.8 });
  assert.equal(incNormal[0].id, "incoming_damage");
  assert.equal(incNormal[0].bus, "protected");
  assert.equal(incNormal[0].incoming, true);
  assert.equal(incNormal[0].panScale, 0);
  const incLow = hit(1, 2, "kinetic", null, "basicAttack", 0, 45, { selfIntegrityRatio: 0.34 });
  assert.equal(incLow[0].id, "incoming_damage_low");
  assert.equal(incLow[0].duck, "heavy");
  const incCrit = hit(1, 2, "kinetic", null, "basicAttack", 0, 45, { selfIntegrityRatio: 0.25 });
  assert.match(incCrit[0].id, /^incoming_damage_low/);
  assert.ok(incCrit.some((r) => r.id === "incoming_distress"), "hits below 30% integrity emit distinct distress layer");

  // Tiny lane-drone pokes (<5.5% maxIntegrity) rotate soft armor-ticks instead of full-volume cracks and never duck voice.
  const pokeIds = [0, 1, 2, 3].map(() =>
    eventSounds({ type: "damage", target: 1, attacker: 3, damageType: "kinetic", sourceKind: "basicAttack", program: null, amount: 18 }, { ...ctx(unitsSelfHp, 1), selfIntegrityRatio: 0.9 })[0],
  );
  assert.equal(new Set(pokeIds.map((r) => r.id)).size, 4, "light pokes rotate across 4 distinct variants");
  assert.ok(pokeIds.every((r) => r.id.startsWith("incoming_damage_light_") && r.incoming && r.duck === "none"));
  const heavyInc = eventSounds(
    { type: "damage", target: 1, attacker: 6, damageType: "kinetic", sourceKind: "basicAttack", program: null, amount: 120 },
    { ...ctx(unitsSelfHp, 1), selfIntegrityRatio: 0.9 },
  )[0];
  assert.ok((heavyInc.gain ?? 0) > (incNormal[0].gain ?? 0), "larger integrity chunks scale louder than routine hits");

  // Heavy hit (>= 15% of target maxIntegrity) scales up to own_hit_heavy with deeper rate.
  const unitsWithHp: Record<number, UnitInfo> = { ...IDS, 2: { ...U.enemyOp, maxIntegrity: 500 } };
  const lightOwn = eventSounds(
    { type: "damage", target: 2, attacker: 1, damageType: "kinetic", sourceKind: "basicAttack", program: null, amount: 25 },
    { ...ctx(unitsWithHp, 1), figureOf: () => "mvp" },
  );
  const heavyOwn = eventSounds(
    { type: "damage", target: 2, attacker: 1, damageType: "kinetic", sourceKind: "basicAttack", program: null, amount: 110 },
    { ...ctx(unitsWithHp, 1), figureOf: () => "mvp" },
  );
  assert.deepEqual(lightOwn.map((r) => r.id), ["own_hit_confirm", "op_hit_mvp"]);
  assert.deepEqual(heavyOwn.map((r) => r.id), ["own_hit_heavy", "op_hit_mvp"]);
  assert.equal(lightOwn[1].bus, "protected", "figure contact impact routes to protected bus so material rings on contact");
  assert.ok((lightOwn[1].delay ?? 0) > 0, "figure contact impact staggers cleanly behind confirm tick");
  assert.ok((heavyOwn[0].rate ?? 1) < (lightOwn[0].rate ?? 1), "heavy hit plays deeper than light hit");

  // Incoming enemy skillshot triggers incomingSkillshot duck so local player's own ability tails yield cleanly.
  const incSkill = hit(1, 2, "tech", "needle", "program", 0, 68, { selfIntegrityRatio: 0.75 });
  assert.match(incSkill[0].id, /^incoming_damage(_[234])?$/);
  assert.equal(incSkill[0].duck, "incomingSkillshot");
  assert.equal(incSkill[1].id, "tech_hit");
  assert.equal(incSkill[1].duck, "incomingSkillshot");

  // Every Operative rotates across 3 distinct round-robin release takes with subtle pitch & filter drift.
  for (const fig of FIGURES) {
    const vars = figureAttackVariants(fig);
    assert.equal(vars.length, 3, `${fig} should have 3 attack variants`);
    const takes = [0, 1, 2].map(() => operativeAttackSounds(fig, false, true, { x: 10, y: 10 })[0]);
    assert.equal(new Set(takes.map((t) => t.id)).size, 3, `${fig} must rotate across 3 distinct takes`);
    assert.ok(new Set(takes.map((t) => t.rate)).size > 1, `${fig} should vary playback rate slightly`);
    assert.ok(takes.some((t) => (t.filterTiltDb ?? 0) !== 0), `${fig} should apply subtle filter tilt drift`);
  }
  assert.ok(SOUNDS.op_respawn.gain <= 0.75, "op_respawn sits gently below announcer voice");
  assert.ok("wrecker_despawn" in SOUNDS, "wrecker_despawn cue registered");

  // Non-player observed Operative hit recedes into crowd tier, ambient Drone hits into ambient tier.
  const unitsCrowd: Record<number, UnitInfo> = { ...IDS, 12: { kind: "operative", subtype: "", x: 15, y: 10, team: "A" } };
  const observed = eventSounds(
    { type: "damage", target: 12, attacker: 2, damageType: "kinetic", sourceKind: "basicAttack", program: null, amount: 40 },
    ctx(unitsCrowd, 1),
  );
  assert.equal(observed[0].id, "op_hit");
  assert.equal(observed[0].tier, "crowd");

  // Shield absorption, structures, drone metal rotation, siege mortar, silent ticks & zero damage.
  assert.deepEqual(hit(1, 2, "kinetic", null, "basicAttack", 35).map((r) => r.id), ["shield_hit"]);
  assert.deepEqual(hit(6, 1, "kinetic", null).map((r) => r.id), ["own_hit_confirm", "structure_hit"]);
  assert.match(hit(3, 1, "kinetic", null).map((r) => r.id)[1], /^drone_hit_metal_0[123]$/);
  const ambientDrone = eventSounds({ type: "damage", target: 3, attacker: 4, damageType: "kinetic", sourceKind: "basicAttack", program: null, amount: 12 }, ctx(IDS, 1));
  assert.equal(ambientDrone[0].tier, "ambient");
  const turns = new Set([
    hit(3, 4, "kinetic", null)[0].id,
    hit(3, 4, "kinetic", null)[0].id,
    hit(3, 4, "kinetic", null)[0].id,
  ]);
  assert.equal(turns.size, 3);
  assert.deepEqual(hit(3, 5, "kinetic", null).map((r) => r.id), ["drone_siege_mortar_impact"]);
  assert.deepEqual(hit(2, 1, "tech", "burn", "dot"), [], "damage over time ticks are silent");
  assert.deepEqual(ids({ type: "damage", target: 2, attacker: 1, damageType: "kinetic", sourceKind: "basicAttack", program: null, amount: 0 }), [], "nothing for zero damage");
  assert.equal(areaSound("kinetic"), "kinetic_area");
  assert.equal(areaSound("override"), "override_area");
  assert.equal(areaSound("none"), "tech_area");
});

test("deaths, heal, last-hit confirmations, structures, camps, casts, pickups and the shop", () => {
  assert.deepEqual(ids({ type: "death", entity: 3 }), ["drone_melee_death"]);
  assert.deepEqual(ids({ type: "death", entity: 4 }), ["drone_ranged_death"]);
  assert.deepEqual(ids({ type: "death", entity: 5 }), ["drone_siege_death"]);
  assert.deepEqual(ids({ type: "death", entity: 9 }), ["hound_death"]);
  assert.deepEqual(ids({ type: "death", entity: 10 }), ["swarm_death"]);
  assert.deepEqual(ids({ type: "death", entity: 11 }), ["vendor_can_drop"]);
  assert.deepEqual(ids({ type: "death", entity: 2 }), ["op_death_enemy"], "enemy Operative uses dedicated takedown collapse");
  assert.deepEqual(ids({ type: "death", entity: 1 }), ["op_death_ally"], "own/ally Operative uses sombre shutdown");
  assert.deepEqual(ids({ type: "heal", target: 1, amount: 50 }), ["heal_pulse"]);
  assert.deepEqual(ids({ type: "heal", target: 1, amount: 5 }), [], "tiny regen ticks are silent");
  assert.deepEqual(ids({ type: "lastHit", denied: false, credits: 25 }), ["confirm_lasthit"]);
  assert.deepEqual(ids({ type: "lastHit", denied: true, credits: 0 }), ["confirm_deny"]);
  assert.deepEqual(ids({ type: "structure", structure: 6, change: "destroyed" }), ["node_destroyed"]);
  assert.deepEqual(ids({ type: "structure", structure: 7, change: "down" }), ["gate_destroyed"]);
  assert.deepEqual(ids({ type: "structure", structure: 7, change: "restored" }), ["gate_online"]);
  assert.deepEqual(ids({ type: "structure", structure: 8, change: "destroyed" }), ["core_destroyed"]);
  assert.deepEqual(ids({ type: "cast", caster: 2, program: "x" }, "override"), ["override_cast"]);
  assert.deepEqual(ids({ type: "cast", caster: 2, program: "x" }, "none"), ["tech_cast"]);
  assert.deepEqual(ids({ type: "pickup", entity: 1, buff: "ESCORT" }), ["buff_escort_pickup"]);
  assert.deepEqual(ids({ type: "pickup", entity: 1, buff: "BITE" }), ["buff_bite_pickup"]);
  assert.deepEqual(ids({ type: "pickup", entity: 1, buff: "OVERCLOCK" }), ["buff_overclock_pickup"]);
  const buy = eventSounds({ type: "purchase" }, ctx(IDS));
  assert.deepEqual(buy, [{ id: "ui_purchase" }], "interface sounds have no place");
  assert.deepEqual(ids({ type: "attack", attacker: 99, target: 1 }), [], "unknown units make no sound");
});

test("objectives (M5): Wrecker, mech, Sensors, and distinct objective announcement cues", () => {
  const units: Record<number, UnitInfo> = {
    ...IDS,
    20: { kind: "neutral", subtype: "wrecker", x: 120, y: 103 },
    21: { kind: "drone", subtype: "wrecker", x: 100, y: 120 },
    22: { kind: "sensor", subtype: "sensor", x: 12, y: 10 },
  };
  const of = (ev: SoundEvent): string[] => eventSounds(ev, ctx(units)).map((r) => r.id);
  assert.deepEqual(of({ type: "attack", attacker: 20, target: 1 }), ["wrecker_swing"]);
  assert.deepEqual(of({ type: "attack", attacker: 21, target: 6 }), ["wrecker_swing"]);
  assert.deepEqual(of({ type: "damage", target: 6, attacker: 21, damageType: "kinetic", sourceKind: "drone", amount: 110 }), ["wrecker_impact"]);
  const wrHit = of({ type: "damage", target: 1, attacker: 20, damageType: "kinetic", sourceKind: "neutral", amount: 70 });
  assert.match(wrHit[0], /^incoming_damage(_[234])?$/);
  assert.equal(wrHit[1], "wrecker_impact");
  assert.ok("wrecker_ground_impact" in SOUNDS, "dedicated Wrecker landing impact cue registered");
  assert.deepEqual(of({ type: "death", entity: 20 }), ["wrecker_collapse"]);
  assert.deepEqual(of({ type: "death", entity: 21 }), ["wrecker_collapse"]);
  assert.deepEqual(of({ type: "death", entity: 22 }), ["swarm_death"]);
  assert.ok(of({ type: "damage", target: 22, attacker: 2, damageType: "kinetic", sourceKind: "basicAttack", amount: 50 })[0].startsWith("drone_hit_metal_"));
  assert.deepEqual(of({ type: "attack", attacker: 22, target: 1 }), []);
  const map = district as unknown as MapData;
  const ev = (objective: "relay" | "wrecker", change: "captured" | "spawned" | "taken", team: "A" | "B" | null, lane: string | null): ViewEvent => ({ type: "objective", tick: 100, objective, change, team, lane });
  const sounds = (e: ViewEvent): string[] => announcementsOf([e], "A", map).flatMap((a) => a.sounds.map((s) => s.id));
  assert.deepEqual(sounds(ev("relay", "captured", "A", null)), ["obj_relay_own"]);
  assert.deepEqual(sounds(ev("relay", "captured", "B", null)), ["obj_relay_enemy"]);
  assert.deepEqual(sounds(ev("wrecker", "spawned", null, null)), ["obj_wrecker_spawn", "wrecker_step"]);
  assert.deepEqual(sounds(ev("wrecker", "taken", "A", "top")), ["obj_wrecker_own"]);
  assert.deepEqual(sounds(ev("wrecker", "taken", "B", "bottom")), ["obj_wrecker_enemy"]);
  const step = announcementsOf([ev("wrecker", "spawned", null, null)], "A", map)[0].sounds[1];
  assert.deepEqual([step.x, step.y], [120, 103], "the step sounds at the pit");
});

test("effect pool: at most its size; the less important make room, the more important are kept", () => {
  const pool = new VoicePool(3, 0);
  const info = { max: 10, gapMs: 0 };
  let t = 0;
  const go = (id: string, priority: number): boolean => {
    const d = pool.decide(t, id, priority, info);
    if (d.play) pool.start(t, id, priority, 2, d.steal);
    t += 0.01;
    return d.play;
  };
  assert.ok(go("a", 1));
  assert.ok(go("b", 5));
  assert.ok(go("c", 3));
  assert.ok(go("d", 4), "a priority-4 sound takes the place of the priority-1 one");
  assert.deepEqual(pool.playing(t).map((v) => v.id).sort(), ["b", "c", "d"]);
  assert.ok(!go("e", 2), "a less important sound than all playing is dropped");
  assert.ok(go("f", 3), "equal priority: the oldest of the least important goes");
  assert.deepEqual(pool.playing(t).map((v) => v.id).sort(), ["b", "d", "f"]);
  assert.equal(pool.stats.stolen, 2);
  assert.equal(pool.stats.droppedFull, 1);
  assert.equal(pool.playing(t + 3).length, 0);
});

test("effect pool: group caps and gaps stop drone metal hit avalanches across variants 01/02/03", () => {
  const pool = new VoicePool(24);
  const variants = ["drone_hit_metal_01", "drone_hit_metal_02", "drone_hit_metal_03"];
  let started = 0;
  for (let i = 0; i < 30; i++) {
    const t = i * 0.01;
    const id = variants[i % 3];
    const info = SOUNDS[id];
    const d = pool.decide(t, id, info.priority, info);
    if (d.play) {
      pool.start(t, id, info.priority, 0.25, d.steal, info.capGroup ?? null);
      started++;
    }
  }
  // 30 hits over 0.30 s across 3 variants: groupGapMs = 95 ms caps starts to <= 4!
  assert.ok(started <= 4, `expected <= 4 starts, got ${started}`);
  assert.ok(pool.playing(0.3).length <= 2, "combined metal copies never exceed groupMax = 2");
  assert.ok(pool.stats.droppedGroup > 0);
});

test("voice lines: every figure's files exist; occasions as the bibles name them", () => {
  assert.deepEqual(Object.keys(VOICE_LINES).sort(), [...FIGURES].sort());
  for (const [fig, lines] of Object.entries(VOICE_LINES)) {
    for (const line of Object.values(lines)) assert.ok(existsSync(join(repo, "art/audio/voices", fig, `${line}.mp3`)), `${fig}: ${line}.mp3`);
  }
  assert.equal(VOICE_LINES.lux.skillshotHit, "lux_focus_clip_that");
  assert.equal(VOICE_LINES.lux.lowIntegrity, "lux_low_integrity");
  assert.equal(VOICE_LINES.hush.beforeHit, "hush_before_hit");
  assert.equal(VOICE_LINES.magpie.hitTaken, "magpie_hit_taken");
  assert.equal(VOICE_LINES.halo.buying, "halo_buying");
  assert.equal(VOICE_LINES.afk.impressed, "afk_impressed");
  assert.equal(VOICE_LINES.oma.nodeDestroyed, "oma_node_destroyed");
  assert.equal(VOICE_LINES.opal.buying, "opal_buying");
  assert.equal(VOICE_LINES.mvp.buying, "mvp_buying");
  assert.equal(VOICE_LINES.sudo.fogHit, "sudo_fog_hit");
  assert.deepEqual(VOICE_LINES.volty, { death: "volty_death_four_seasons" });
});

test("voice lines: cooldowns per figure and occasion hold, missing lines are not said", () => {
  const v = new VoiceDirector();
  assert.equal(v.request(10, "magpie", "kill", VOICE_PRIORITY.other)?.line, "magpie_kill_steal");
  assert.equal(v.request(11, "hush", "kill", VOICE_PRIORITY.own)?.line, "hush_kill");
  assert.equal(v.request(15, "hush", "kill", VOICE_PRIORITY.own), null);
  assert.ok(v.request(11 + VOICE_COOLDOWN.kill + 0.1, "hush", "kill", VOICE_PRIORITY.own));
  assert.equal(v.request(100, "volty", "kill", VOICE_PRIORITY.own), null);
  assert.equal(v.request(100, "lux", "death", VOICE_PRIORITY.own), null);
  assert.ok(v.request(100, "volty", "death", VOICE_PRIORITY.own));
});

test("figures speak only their take-down line by default; every occasion with More lines", () => {
  const teamOf = (seat: number): string => (seat < 4 ? "A" : "B");
  assert.deepEqual(killLines(0, 5, 0, teamOf, false), [{ seat: 0, occasion: "kill" }]);
  assert.deepEqual(killLines(5, 0, 0, teamOf, false), [{ seat: 5, occasion: "kill" }]);
  assert.deepEqual(killLines(-1, 0, 0, teamOf, false), []);
  assert.deepEqual(killLines(1, 5, 0, teamOf, true), [{ seat: 1, occasion: "kill" }, { seat: 5, occasion: "death" }, { seat: 0, occasion: "impressed" }]);
  for (const occasion of Object.keys(VOICE_COOLDOWN) as VoiceOccasion[]) {
    assert.equal(speaksOn(occasion, false), occasion === "kill", occasion);
    assert.ok(speaksOn(occasion, true), occasion);
  }
  assert.equal(DEFAULT_AUDIO_SETTINGS.moreLines, false);
});
