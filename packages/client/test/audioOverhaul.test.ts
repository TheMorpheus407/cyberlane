// Comprehensive unit tests for mix presets, ducking, zoom-invariant panning, reserved pool slots, announcer queue,
// kill streak tracker, shared speech arbiter, adaptive music hysteresis, and fog-safe accessibility visual cues.
import assert from "node:assert/strict";
import { existsSync } from "node:fs";
import { dirname, join } from "node:path";
import { test } from "node:test";
import { fileURLToPath } from "node:url";
import { ANNOUNCER_EVENTS, AnnouncerQueue, KillStreakTracker } from "../src/audio/announcerModel.ts";
import { AudioCuesModel, cueDirection, SUBTITLE_MAX_CHARS, SUBTITLE_MAX_LINES, wrapSubtitle } from "../src/audio/cuesModel.ts";
import { computeBusGains, crowdTrimGains, duckMultipliers, incomingDuckGain, MAX_PAN, PAN_EDGE, spatialize } from "../src/audio/mixModel.ts";
import { EXIT_HOLD_SECONDS, MATCH_BAR_SECONDS, MusicDirector, nextBarTime } from "../src/audio/musicDirector.ts";
import { RESERVED_PRIORITY, VoicePool } from "../src/audio/pool.ts";
import { ANNOUNCER_VOICES, DEFAULT_AUDIO_SETTINGS, parseAnnouncerVoice } from "../src/audio/settingsModel.ts";
import { castSoundOf, defensiveFlagsOf, VOICE_LINES, VOICE_PRIORITY, VOICE_TEXT, VoiceDirector } from "../src/audio/soundMap.ts";

const repo = join(dirname(fileURLToPath(import.meta.url)), "..", "..", "..");

test("mixModel: ducking never ducks protectedBus and uses max attenuation per bus", () => {
  const d = duckMultipliers({ threat: true, announcer: true, voice: true });
  assert.equal(d.protected, 1);
  assert.equal(d.announcer, 1);
  assert.equal(d.voice, 1);
  // Threat (-5 dB) wins over announcer (-4.0 dB) on sfx; announcer (-5.5 dB) wins on music.
  assert.ok(Math.abs(20 * Math.log10(d.sfx) - -5.0) < 0.05);
  assert.ok(Math.abs(20 * Math.log10(d.music) - -5.5) < 0.05);
  assert.ok(Math.abs(20 * Math.log10(d.bed) - -6.5) < 0.05);
  // Personal/heavy impacts duck Operative voice and music while keeping protectedBus at unity.
  const imp = duckMultipliers({ threat: false, announcer: false, voice: false, personalImpact: true, heavyImpact: true });
  assert.equal(imp.protected, 1);
  assert.ok(20 * Math.log10(imp.voice) <= -4.0);
  assert.ok(20 * Math.log10(imp.music) <= -4.8);
  // Uplink channeling ducks music by >= 5 dB; crowd trims attenuate non-player noise further as density rises.
  const up = duckMultipliers({ threat: false, announcer: false, voice: false, uplinkChannel: true });
  assert.ok(20 * Math.log10(up.music) <= -5.0);
  // Major Programs duck crowd SFX & music audibly (-4.5 dB); death pulls back combat music immediately while protectedBus stays at unity.
  const prog = duckMultipliers({ threat: false, announcer: false, voice: false, programImpact: true });
  assert.equal(prog.protected, 1);
  assert.ok(20 * Math.log10(prog.sfx) <= -4.2 && 20 * Math.log10(prog.music) <= -4.2);
  // Incoming-damage sub-bus ducks cleanly underneath announcer lines, Operative voice lines, and interrupt alerts.
  assert.equal(incomingDuckGain({ announcer: false, voice: false, interrupt: false }), 1);
  assert.ok(20 * Math.log10(incomingDuckGain({ announcer: true, voice: false, interrupt: false })) <= -6.8);
  assert.ok(20 * Math.log10(incomingDuckGain({ announcer: false, voice: true, interrupt: false })) <= -4.8);
  assert.ok(20 * Math.log10(incomingDuckGain({ announcer: false, voice: false, interrupt: true })) <= -9.8);
  const deadDuck = duckMultipliers({ threat: false, announcer: false, voice: false, dead: true });
  assert.ok(20 * Math.log10(deadDuck.music) <= -7.0);
  const calmTrim = crowdTrimGains(0);
  const brawlTrim = crowdTrimGains(1);
  assert.ok(brawlTrim.crowd < calmTrim.crowd && brawlTrim.ambient < calmTrim.ambient);
});

test("mixModel: presets shift balance cleanly and Night preset reduces master & limiter threshold", () => {
  const idle = { threat: false, announcer: false, voice: false };
  const std = computeBusGains({ ...DEFAULT_AUDIO_SETTINGS, mixPreset: "standard" }, idle, false);
  const foc = computeBusGains({ ...DEFAULT_AUDIO_SETTINGS, mixPreset: "focused" }, idle, false);
  const brd = computeBusGains({ ...DEFAULT_AUDIO_SETTINGS, mixPreset: "broadcast" }, idle, false);
  const ngt = computeBusGains({ ...DEFAULT_AUDIO_SETTINGS, mixPreset: "night" }, idle, false);
  assert.ok(foc.protected > std.protected && foc.music < std.music && foc.bed < std.bed);
  assert.ok(brd.music > std.music && brd.announcer > std.announcer);
  assert.ok(ngt.master < std.master && ngt.limiterThresholdDb < std.limiterThresholdDb);
  const menuStd = computeBusGains({ ...DEFAULT_AUDIO_SETTINGS, mixPreset: "standard" }, idle, true);
  assert.ok(menuStd.music > std.music, "menu music gets calibrated boost over quiet match bed");
});

test("mixModel: zoom-invariant panning reaches its cap at the screen edge and mono forces pan = 0", () => {
  const farRight = spatialize(100, 0, 0, 0, 1, false);
  assert.equal(farRight.pan, MAX_PAN);
  assert.equal(farRight.gain, 0);
  const midRight = spatialize(10, 0, 0, 0, 1, false);
  assert.ok(midRight.gain === 1 && midRight.pan > 0 && midRight.pan <= MAX_PAN);
  assert.equal(spatialize(PAN_EDGE, 0, 0, 0, 1, false).pan, MAX_PAN, "the screen's edge is the full pan");
  assert.ok(Math.abs(spatialize(-PAN_EDGE / 2, 0, 0, 0, 1, false).pan + MAX_PAN / 2) < 1e-9, "half way to the left edge is half the pan");
  const mono = spatialize(10, 0, 0, 0, 1, true);
  assert.equal(mono.pan, 0);
  assert.equal(mono.gain, midRight.gain);
  // Zooming out 1.4x scales world distance proportionally so screen-relative pan stays invariant.
  const zoomedOut = spatialize(14, 0, 0, 0, 1.4, false);
  assert.ok(Math.abs(zoomedOut.pan - midRight.pan) < 1e-6);
});

test("VoicePool: reserved threat slots prevent routine SFX from starving critical alerts", () => {
  const pool = new VoicePool(10, 4); // 6 routine slots + 4 reserved threat slots
  const routine = { max: 10, gapMs: 0 };
  for (let i = 0; i < 6; i++) {
    const d = pool.decide(0.01 * i, `r${i}`, 5, routine);
    assert.ok(d.play && d.steal === null);
    pool.start(0.01 * i, `r${i}`, 5, 2.0, d.steal);
  }
  // 7th routine sound of lower priority is dropped even though total voices = 6 < 10.
  const low = pool.decide(0.1, "low", 2, routine);
  assert.ok(!low.play && low.reason === "full");
  // Critical threat sound (priority >= 8) immediately gets a reserved slot without stealing anything!
  const threat = pool.decide(0.11, "core_alarm", RESERVED_PRIORITY + 1, routine);
  assert.ok(threat.play && threat.steal === null);
  // Enemy shared-group attack must never drop the player's own Operative attack (priority >= RESERVED_PRIORITY) via groupGapMs.
  const opRule = { max: 3, gapMs: 80, capGroup: "op_atk", groupMax: 4, groupGapMs: 75 };
  const foeAtk = pool.decide(1.0, "op_atk_lux", 5, opRule);
  assert.ok(foeAtk.play);
  pool.start(1.0, "op_atk_lux", 5, 0.3, foeAtk.steal, "op_atk");
  const ownAtk = pool.decide(1.01, "op_atk_sudo", RESERVED_PRIORITY, opRule);
  assert.ok(ownAtk.play, "own Operative attack must bypass shared capGroup gap");

  // strictGap enforces rate limits across variants even at high priority (turns incoming poke/hit streams into controlled texture).
  const incRule = { max: 2, gapMs: 70, capGroup: "inc_dmg", groupMax: 2, groupGapMs: 115, strictGap: true };
  let incStarted = 0;
  for (let i = 0; i < 10; i++) {
    const t = 2.0 + i * 0.03;
    const id = `incoming_damage_${(i % 4) + 1}`;
    const d = pool.decide(t, id, 10, incRule);
    if (d.play) {
      pool.start(t, id, 10, 0.22, d.steal, "inc_dmg");
      incStarted++;
    }
  }
  assert.ok(incStarted <= 3, `strictGap should cap 10 hits in 0.27 s to <= 3 starts, got ${incStarted}`);
});

test("castSoundOf: distinguishes shapes, ally vs enemy, dash vs blink, shield and heal", () => {
  assert.equal(castSoundOf({ shape: "line", ally: true, look: "tech" }, "tech"), "prog_line_ally");
  assert.equal(castSoundOf({ shape: "line", ally: false, look: "tech" }, "tech"), "prog_line_enemy");
  assert.equal(castSoundOf({ shape: "cone", ally: true, look: "kinetic" }, "kinetic"), "prog_cone_ally");
  assert.equal(castSoundOf({ shape: "cone", ally: false, look: "kinetic" }, "kinetic"), "prog_cone_enemy");
  assert.equal(castSoundOf({ shape: "nova", ally: true, look: "override" }, "override"), "prog_nova_ally");
  assert.equal(castSoundOf({ shape: "nova", ally: false, look: "override" }, "override"), "prog_nova_enemy");
  assert.equal(castSoundOf({ shape: "target", ally: true, look: "tech" }, "tech"), "prog_target_ally");
  assert.equal(castSoundOf({ shape: "target", ally: false, look: "tech" }, "tech"), "prog_target_enemy");
  assert.equal(castSoundOf({ shape: "move", blink: false, ally: true, look: "none" }, "none"), "prog_move_dash");
  assert.equal(castSoundOf({ shape: "move", blink: true, ally: true, look: "none" }, "none"), "prog_move_blink");
  assert.equal(castSoundOf({ shape: "self", ally: true, look: "none", hasShield: true }, "none"), "shield_up");
  assert.equal(castSoundOf({ shape: "self", ally: true, look: "none", hasHeal: true }, "none"), "heal_pulse");
  // Protocol 7 block IDs (`def.shield`, `def.spell_shield`, `def.heal`) map cleanly to shield_up / heal_pulse.
  assert.equal(castSoundOf({ shape: "self", ally: true, look: "none", ...defensiveFlagsOf([{ block: "act.active" }, { block: "def.shield" }]) }, "none"), "shield_up");
  assert.equal(castSoundOf({ shape: "self", ally: true, look: "none", ...defensiveFlagsOf([{ block: "act.active" }, { block: "def.spell_shield" }]) }, "none"), "shield_up");
  assert.equal(castSoundOf({ shape: "self", ally: true, look: "none", ...defensiveFlagsOf([{ block: "act.active" }, { block: "def.heal" }]) }, "none"), "heal_pulse");
});

test("AnnouncerQueue: priorities, expiry, compound tags, sponsor once-per-match & anti-chatter", () => {
  const q = new AnnouncerQueue();
  assert.equal(Object.keys(ANNOUNCER_EVENTS).length, 43);
  // Queue low-priority kill and high-priority Gate down with compound lane + Core exposed tags.
  assert.ok(q.enqueue(10, "kill_ally"));
  assert.ok(q.enqueue(10.1, "gate_down_own", { lane: "top", coreFollowup: "core_exposed_own" }));
  // Anti-chatter drops routine death_ally while Gate call is queued.
  assert.ok(!q.enqueue(10.2, "death_ally"));
  assert.equal(q.stats.throttled, 1);

  const first = q.next(10.2);
  assert.equal(first?.event, "gate_down_own");
  assert.deepEqual(first?.followups.map((f) => f.event), ["lane_top", "core_exposed_own"]);
  assert.ok((first?.followups[0]?.delay ?? 1) <= 0.12, "lane tag follows tightly as one cohesive phrase");
  // Repeated top-lane calls rotate cleanly across 3 distinct takes instead of repeating one clip identically.
  const qLane = new AnnouncerQueue();
  const topFiles: string[] = [];
  for (let i = 0; i < 3; i++) {
    qLane.enqueue(10 + i * 5, "node_destroyed_enemy", { lane: "top" });
    const call = qLane.next(10 + i * 5);
    topFiles.push(call?.followups[0]?.file ?? "");
  }
  assert.deepEqual(topFiles, ["lane_top", "lane_top_2", "lane_top_3"]);
  // Channel lock blocks overlapping calls even if estimated busyUntil elapsed.
  q.setChannelLocked(true);
  q.markBusy(11.0);
  q.enqueue(11.5, "kill_you");
  assert.equal(q.next(12.0), null);
  q.setChannelLocked(false);
  q.markBusy(12.5);
  // After 2.3 s, the queued kill_ally (ttl 1.5 s) has expired cleanly, while fresh kill_you pops at 12.6 s.
  const popped = q.next(12.6);
  assert.equal(popped?.event, "kill_you");
  assert.equal(q.stats.expired, 1);

  // Match end never expires, clears lower chatter, and flushes late queued calls so nothing speaks after Victory/Defeat.
  q.enqueue(20, "kill_you");
  q.enqueue(20.05, "core_destroyed_enemy");
  q.enqueue(20.1, "victory");
  q.markBusy(30);
  const end = q.next(31);
  assert.equal(end?.event, "victory");
  assert.equal(q.next(32), null);

  // Sponsor variant plays at most once per match across all events.
  const q2 = new AnnouncerQueue();
  let sponsorCount = 0;
  for (let i = 0; i < 6; i++) {
    q2.enqueue(100 + i * 20, "node_lost_own");
    const c = q2.next(100 + i * 20);
    if (c?.file === "node_lost_own_2") sponsorCount++;
  }
  q2.enqueue(300, "victory");
  const v = q2.next(300);
  if (v?.file === "victory_2") sponsorCount++;
  assert.ok(sponsorCount <= 1, `sponsor variants played ${sponsorCount} times (max 1)`);
});

test("KillStreakTracker: replaces plain kills with multi-takedowns and shutdowns, appends streaks", () => {
  const kt = new KillStreakTracker();
  const teamOf = (s: number) => (s < 4 ? "A" : "B");
  assert.deepEqual(kt.onKill(10, 0, 4, 0, "A", teamOf), ["kill_you"]);
  assert.deepEqual(kt.onKill(14, 0, 5, 0, "A", teamOf), ["multi2_own"]);
  assert.deepEqual(kt.onKill(18, 0, 6, 0, "A", teamOf), ["multi3_own", "streak3_you"]);
  // Enemy kills seat 0 (on 3-kill streak) -> shutdown_enemy!
  assert.deepEqual(kt.onKill(35, 4, 0, 0, "A", teamOf), ["shutdown_enemy"]);
});

test("VoiceDirector: yields to threats and has subtitle text for all 37 lines", () => {
  const vd = new VoiceDirector(6.0);
  vd.setThreatBusy(15);
  assert.equal(vd.request(12, "lux", "skillshotHit", VOICE_PRIORITY.own), null);
  assert.equal(vd.stats.yieldedThreat, 1);
  assert.ok(vd.request(12.5, "halo", "select", VOICE_PRIORITY.own));
  assert.ok(vd.request(15.1, "lux", "kill", VOICE_PRIORITY.own));
  // Every single recorded Operative voice line has exact subtitle text.
  for (const lines of Object.values(VOICE_LINES)) {
    for (const id of Object.values(lines)) {
      assert.ok(VOICE_TEXT[id] && VOICE_TEXT[id].length > 0, `missing subtitle text for ${id}`);
    }
  }
});

test("MusicDirector: escalates immediately, holds 10 s on exit, aligns bar boundaries", () => {
  const md = new MusicDirector();
  assert.equal(md.state, "calm");
  assert.equal(md.update(10, { coreExposed: false, objectiveActive: true, heavyFight: false }), "objective");
  // Trigger ends at 12 s: holds objective for EXIT_HOLD_SECONDS (10 s).
  assert.equal(md.update(15, { coreExposed: false, objectiveActive: false, heavyFight: false }), null);
  assert.equal(md.state, "objective");
  assert.equal(md.update(10 + EXIT_HOLD_SECONDS + 0.1, { coreExposed: false, objectiveActive: false, heavyFight: false }), "calm");
  // Core exposed jumps straight to core.
  assert.equal(md.update(30, { coreExposed: true, objectiveActive: false, heavyFight: false }), "core");
  const bar = nextBarTime(10.5, 10.0, MATCH_BAR_SECONDS);
  assert.ok(Math.abs(bar - (10.0 + MATCH_BAR_SECONDS)) < 1e-6);

  // Death immediately pulls back to base (clearing stale objective hold); respawn holds calm base; leaving base resumes lane calm.
  const md2 = new MusicDirector();
  assert.equal(md2.update(5, { coreExposed: false, objectiveActive: true, heavyFight: true }), "objective");
  assert.equal(md2.update(6, { coreExposed: false, objectiveActive: true, heavyFight: true, dead: true }), "base");
  md2.resetToBase(10);
  assert.equal(md2.state, "base");
  assert.equal(md2.update(11, { coreExposed: false, objectiveActive: false, heavyFight: false, inSafeBase: true }), null);
  assert.equal(md2.update(16, { coreExposed: false, objectiveActive: false, heavyFight: false, inSafeBase: false }), "calm");
  // Safe-base sanctuary holds even while CORE EXPOSED is active (e.g. Uplink touchdown), then ramps straight back to core on exit.
  const md3 = new MusicDirector();
  assert.equal(md3.update(20, { coreExposed: true, objectiveActive: false, heavyFight: false, inSafeBase: false }), "core");
  assert.equal(md3.update(21, { coreExposed: true, objectiveActive: false, heavyFight: false, inSafeBase: true }), "base");
  assert.equal(md3.update(24, { coreExposed: true, objectiveActive: false, heavyFight: false, inSafeBase: false }), "core");
  assert.ok(existsSync(join(repo, "art/audio/music/match_base.ogg")), "calm safe-base music stem exists on disk");
});

test("Announcer assets: Robot System is default and all 53 lines exist on disk for every selectable candidate voice", () => {
  assert.equal(DEFAULT_AUDIO_SETTINGS.announcer, "robot_system");
  assert.equal(ANNOUNCER_VOICES.length, 6);
  assert.equal(parseAnnouncerVoice("robot_arena"), "robot_arena");
  assert.equal(parseAnnouncerVoice("robot_system"), "robot_system");
  assert.equal(parseAnnouncerVoice("robot_mascot"), "robot_mascot");
  assert.equal(parseAnnouncerVoice("robot"), "robot_system");
  for (const voice of ANNOUNCER_VOICES) {
    for (const spec of Object.values(ANNOUNCER_EVENTS)) {
      for (const v of spec.variants) {
        const p = join(repo, "art/audio/announcer", voice.value, `${v.file}.mp3`);
        assert.ok(existsSync(p), `missing announcer line: ${voice.value}/${v.file}.mp3`);
      }
    }
  }
});

test("AudioCuesModel: wraps subtitles <=2 lines x 40 chars and enforces fog-safe directional cues", () => {
  const long = "Let us be gentle with each other... as far as the rules allow in this sealed district tonight.";
  const wrapped = wrapSubtitle(long);
  assert.ok(wrapped.length <= SUBTITLE_MAX_LINES);
  for (const l of wrapped) assert.ok(l.length <= SUBTITLE_MAX_CHARS, `line too long: "${l}" (${l.length})`);

  // Fog safety: null source MUST return "center" so unseen attackers never leak direction!
  assert.equal(cueDirection(null, 50, 50), "center");
  assert.equal(cueDirection({ x: 20, y: 50 }, 50, 50), "left");
  assert.equal(cueDirection({ x: 80, y: 50 }, 50, 50), "right");
  assert.equal(cueDirection({ x: 50, y: 20 }, 50, 50), "top");
  assert.equal(cueDirection({ x: 50, y: 80 }, 50, 50), "bottom");

  const model = new AudioCuesModel();
  model.pushSubtitle(1, "MERIDIAN", "Enemy Gate breached.", "announcer", 1.5);
  model.setThreats({ structureLock: true, coreUnderFire: true, coreExposed: true, hardControl: "stunned" });
  model.pushEdgeCue(1, null, 50, 50, "AMBUSH", "warn", 1.5);
  const snap = model.snapshot(1.5);
  assert.equal(snap.subtitles.length, 1);
  assert.deepEqual(snap.badges.map((b) => b.id), ["structure_lock", "hard_control", "core_under_fire"]);
  assert.equal(snap.edges[0].direction, "center");
});

test("Audio cue presentation groups visible cues and applies independent settings", () => {
  const model = new AudioCuesModel();
  model.setThreats({ structureLock: true, coreExposed: false, coreUnderFire: false, hardControl: null });
  model.pushSubtitle(1, "MERIDIAN", "Enemy Gate breached.", "announcer", 1.5);
  model.pushEdgeCue(1, null, 0, 0, "Ambush", "danger");
  model.pushEdgeCue(1, { x: 0, y: -4 }, 0, 0, "Structure lock", "warn");
  model.pushEdgeCue(1, { x: -4, y: 0 }, 0, 0, "Objective", "objective");

  const visible = model.presentation(1, { subtitles: false, visualCues: true, subtitleScale: 1 });
  assert.deepEqual(visible.subtitles, []);
  assert.deepEqual(visible.badges.map((b) => b.id), ["structure_lock"]);
  assert.deepEqual(visible.edges.get("upperCues")?.map((edge) => edge.direction), ["center", "top"]);
  assert.equal(visible.edges.get("leftCues")?.[0].label, "Objective");

  const captions = model.presentation(1, { subtitles: true, visualCues: false, subtitleScale: 2 });
  assert.equal(captions.subtitles[0].speaker, "MERIDIAN");
  assert.equal(captions.scale, 2);
  assert.deepEqual(captions.badges, []);
  assert.equal(captions.edges.size, 0);
});

test("a spoken line ducks combat sounds by 4 dB and is not ducked itself", () => {
  const speaking = duckMultipliers({ threat: false, announcer: false, voice: true });
  assert.ok(20 * Math.log10(speaking.sfx) <= -3.99);
  assert.equal(speaking.voice, 1);
});
