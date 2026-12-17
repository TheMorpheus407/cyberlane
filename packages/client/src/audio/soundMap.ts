// Match sound rules (pure: no Web Audio, no DOM, so tests run in Node).
// Sound IDs match art/audio/sfx/<group>/<id>.ogg 1:1. Re-exports VoicePool and VoiceDirector for callers/tests.
import { hitPriority, hitScale } from "../game/hitFeedbackModel.ts";
import type { AudioBus } from "./mixModel.ts";
import type { PoolRule } from "./pool.ts";
export { RESERVED_PRIORITY, TARGET_MERGE_MS, VoicePool } from "./pool.ts";
export type { PoolDecision, PoolRule, PoolVoice } from "./pool.ts";
export { VOICE_COOLDOWN, VOICE_LINES, VOICE_PRIORITY, VOICE_STALE, VOICE_TEXT, VoiceDirector } from "./voiceDirector.ts";
export type { VoiceGo, VoiceOccasion } from "./voiceDirector.ts";

export type SoundGroup = "lane" | "structures" | "jungle" | "programs" | "combat" | "ui" | "ambience";

export interface SoundInfo extends PoolRule {
  group: SoundGroup;
  /** Output bus: protected (never ducked), sfx (world combat), bed (loops/ambience), music (stingers). */
  bus: AudioBus;
  /** Higher wins a place in the pool; >= 8 uses reserved threat/protected slots. */
  priority: number;
  /** Linear gain trim on top of the file's loudness-class target. */
  gain: number;
  /** Whether this sound triggers brief threat ducking on lower-priority buses. */
  duck: "none" | "threat";
  /** Status in docs/audio/sound-list.md (all items rebuilt to final!). */
  status: "final" | "usable" | "open";
}

interface ExtraRule {
  bus?: AudioBus;
  capGroup?: string;
  groupMax?: number;
  groupGapMs?: number;
  strictGap?: boolean;
  duck?: "none" | "threat";
  status?: SoundInfo["status"];
}

const S = (
  group: SoundGroup,
  priority: number,
  gain: number,
  max: number,
  gapMs: number,
  extra: ExtraRule = {},
): SoundInfo => ({
  group,
  bus: extra.bus ?? (priority >= 8 ? "protected" : "sfx"),
  priority,
  gain,
  max,
  gapMs,
  capGroup: extra.capGroup,
  groupMax: extra.groupMax,
  groupGapMs: extra.groupGapMs,
  strictGap: extra.strictGap,
  duck: extra.duck ?? "none",
  status: extra.status ?? "final",
});

/** Every effect in art/audio/sfx/<group>/*.ogg with its bus, pool cap, group cap, gap, and trim gain. */
export const SOUNDS: Record<string, SoundInfo> = {
  // Lane drones (loops on bed bus; metal hits & wave attacks strictly group-capped so waves never drown fights)
  drone_melee_move_loop: S("lane", 1, 0.52, 1, 0, { bus: "bed" }),
  drone_ranged_move_loop: S("lane", 1, 0.50, 1, 0, { bus: "bed" }),
  drone_siege_move_loop: S("lane", 1, 0.58, 1, 0, { bus: "bed" }),
  drone_melee_attack: S("lane", 2, 0.22, 2, 165, { capGroup: "drone_atk", groupMax: 2, groupGapMs: 155 }),
  drone_ranged_shot: S("lane", 2, 0.25, 2, 165, { capGroup: "drone_atk", groupMax: 2, groupGapMs: 155 }),
  drone_siege_mortar_fire: S("lane", 3, 0.62, 2, 160),
  drone_siege_mortar_impact: S("lane", 3, 0.68, 2, 160),
  drone_hit_metal_01: S("lane", 1, 0.18, 1, 180, { capGroup: "drone_metal", groupMax: 2, groupGapMs: 170 }),
  drone_hit_metal_02: S("lane", 1, 0.18, 1, 180, { capGroup: "drone_metal", groupMax: 2, groupGapMs: 170 }),
  drone_hit_metal_03: S("lane", 1, 0.18, 1, 180, { capGroup: "drone_metal", groupMax: 2, groupGapMs: 170 }),
  drone_melee_death: S("lane", 3, 0.54, 2, 130, { capGroup: "drone_die", groupMax: 2, groupGapMs: 110 }),
  drone_ranged_death: S("lane", 3, 0.54, 2, 130, { capGroup: "drone_die", groupMax: 2, groupGapMs: 110 }),
  drone_siege_death: S("lane", 4, 0.74, 2, 130),

  // Combat & Material hits (distinct Operative / Structure / Shield / Death / Respawn)
  op_attack_ranged: S("combat", 5, 0.84, 3, 80, { capGroup: "op_atk", groupMax: 2, groupGapMs: 75 }),
  op_attack_melee: S("combat", 5, 0.86, 3, 80, { capGroup: "op_melee", groupMax: 2, groupGapMs: 75 }),
  // Per-Operative signature attack release cues (3 round-robin takes per figure to prevent machine-gun repetition).
  op_atk_sudo: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_sudo_2: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_sudo_3: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_hush: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_hush_2: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_hush_3: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_lux: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_lux_2: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_lux_3: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_magpie: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_magpie_2: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_magpie_3: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_volty: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_volty_2: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_volty_3: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_halo: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_halo_2: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_halo_3: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_afk: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_afk_2: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_afk_3: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_oma: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_oma_2: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_oma_3: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_opal: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_opal_2: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_opal_3: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_mvp: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_mvp_2: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  op_atk_mvp_3: S("combat", 5, 0.96, 3, 80, { capGroup: "op_atk", groupMax: 4, groupGapMs: 25 }),
  // Per-Operative material-matched contact impact cues (foregrounded on contact, never drowned by own_hit_confirm).
  op_hit_sudo: S("combat", 6, 0.92, 3, 55, { capGroup: "op_hit", groupMax: 3, groupGapMs: 45 }),
  op_hit_hush: S("combat", 6, 1.00, 3, 55, { capGroup: "op_hit", groupMax: 3, groupGapMs: 45 }),
  op_hit_lux: S("combat", 6, 0.92, 3, 55, { capGroup: "op_hit", groupMax: 3, groupGapMs: 45 }),
  op_hit_magpie: S("combat", 6, 1.02, 3, 55, { capGroup: "op_hit", groupMax: 3, groupGapMs: 45 }),
  op_hit_volty: S("combat", 6, 0.92, 3, 55, { capGroup: "op_hit", groupMax: 3, groupGapMs: 45 }),
  op_hit_halo: S("combat", 6, 0.96, 3, 55, { capGroup: "op_hit", groupMax: 3, groupGapMs: 45 }),
  op_hit_afk: S("combat", 6, 0.92, 3, 55, { capGroup: "op_hit", groupMax: 3, groupGapMs: 45 }),
  op_hit_oma: S("combat", 6, 0.96, 3, 55, { capGroup: "op_hit", groupMax: 3, groupGapMs: 45 }),
  op_hit_opal: S("combat", 6, 0.98, 3, 55, { capGroup: "op_hit", groupMax: 3, groupGapMs: 45 }),
  op_hit_mvp: S("combat", 6, 0.96, 3, 55, { capGroup: "op_hit", groupMax: 3, groupGapMs: 45 }),
  // Dedicated local-player hit confirmation, heavy hit punch, scaled & rate-limited incoming damage, and <30% distress cue.
  own_hit_confirm: S("combat", 9, 0.82, 3, 45, { bus: "protected" }),
  own_hit_heavy: S("combat", 10, 1.04, 2, 70, { bus: "protected" }),
  heavy_hit_impact: S("combat", 8, 0.92, 2, 85, { bus: "sfx" }),
  incoming_damage_light_1: S("combat", 7, 0.78, 1, 160, { bus: "protected", capGroup: "inc_light", groupMax: 1, groupGapMs: 210, strictGap: true }),
  incoming_damage_light_2: S("combat", 7, 0.78, 1, 160, { bus: "protected", capGroup: "inc_light", groupMax: 1, groupGapMs: 210, strictGap: true }),
  incoming_damage_light_3: S("combat", 7, 0.78, 1, 160, { bus: "protected", capGroup: "inc_light", groupMax: 1, groupGapMs: 210, strictGap: true }),
  incoming_damage_light_4: S("combat", 7, 0.78, 1, 160, { bus: "protected", capGroup: "inc_light", groupMax: 1, groupGapMs: 210, strictGap: true }),
  incoming_damage: S("combat", 10, 0.96, 2, 70, { bus: "protected", capGroup: "inc_dmg", groupMax: 2, groupGapMs: 115, strictGap: true }),
  incoming_damage_2: S("combat", 10, 0.96, 2, 70, { bus: "protected", capGroup: "inc_dmg", groupMax: 2, groupGapMs: 115, strictGap: true }),
  incoming_damage_3: S("combat", 10, 0.96, 2, 70, { bus: "protected", capGroup: "inc_dmg", groupMax: 2, groupGapMs: 115, strictGap: true }),
  incoming_damage_4: S("combat", 10, 0.96, 2, 70, { bus: "protected", capGroup: "inc_dmg", groupMax: 2, groupGapMs: 115, strictGap: true }),
  incoming_damage_low: S("combat", 11, 1.04, 2, 80, { bus: "protected", capGroup: "inc_dmg", groupMax: 2, groupGapMs: 115, strictGap: true }),
  incoming_damage_low_2: S("combat", 11, 1.04, 2, 80, { bus: "protected", capGroup: "inc_dmg", groupMax: 2, groupGapMs: 115, strictGap: true }),
  incoming_damage_low_3: S("combat", 11, 1.04, 2, 80, { bus: "protected", capGroup: "inc_dmg", groupMax: 2, groupGapMs: 115, strictGap: true }),
  incoming_distress: S("combat", 10, 0.90, 1, 1200, { bus: "protected" }),
  op_hit: S("combat", 4, 0.56, 3, 85, { capGroup: "op_hit", groupMax: 2, groupGapMs: 75 }),
  structure_hit: S("combat", 3, 0.64, 2, 140, { capGroup: "struct_hit", groupMax: 2, groupGapMs: 130 }),
  shield_hit: S("combat", 6, 0.80, 2, 95),
  shield_up: S("combat", 6, 0.74, 2, 160),
  heal_pulse: S("combat", 5, 0.60, 1, 650),
  op_death_enemy: S("combat", 8, 0.92, 2, 120, { bus: "protected" }),
  op_death_ally: S("combat", 8, 0.88, 2, 120, { bus: "protected" }),
  // Grounded 500 ms power-up cue sitting ~6 dB beneath announcer voice.
  op_respawn: S("combat", 11, 0.68, 1, 500, { bus: "protected" }),
  // The own Operative is eliminated (sound v6): the suit powering down, in place of op_death_ally for oneself.
  op_death_self: S("combat", 11, 0.90, 1, 500, { bus: "protected" }),
  low_health_pulse: S("combat", 9, 0.78, 1, 1800, { bus: "protected", duck: "threat" }),

  // Structures & Objectives
  node_shot: S("structures", 5, 0.76, 2, 130),
  gate_volley: S("structures", 6, 0.82, 1, 220),
  structure_target_warning: S("structures", 9, 0.88, 1, 450, { bus: "protected", duck: "threat" }),
  node_destroyed: S("structures", 8, 0.92, 1, 0, { bus: "protected" }),
  gate_destroyed: S("structures", 9, 0.96, 1, 0, { bus: "protected", duck: "threat" }),
  gate_recharge: S("structures", 6, 0.72, 1, 0),
  gate_online: S("structures", 7, 0.82, 1, 0),
  core_alarm: S("structures", 9, 0.90, 1, 1200, { bus: "protected", duck: "threat" }),
  core_damage_stage: S("structures", 8, 0.92, 1, 500, { bus: "protected", duck: "threat" }),
  core_destroyed: S("structures", 10, 1.0, 1, 0, { bus: "protected", duck: "threat" }),
  obj_relay_own: S("structures", 8, 0.86, 1, 300, { bus: "protected" }),
  obj_relay_enemy: S("structures", 8, 0.86, 1, 300, { bus: "protected", duck: "threat" }),
  obj_relay_tick: S("structures", 4, 0.55, 1, 450, { bus: "sfx" }),
  obj_wrecker_spawn: S("structures", 9, 0.90, 1, 500, { bus: "protected", duck: "threat" }),
  obj_wrecker_own: S("structures", 8, 1.10, 1, 300, { bus: "sfx" }),
  obj_wrecker_enemy: S("structures", 8, 1.12, 1, 300, { bus: "sfx", duck: "threat" }),
  obj_core_exposed_own: S("structures", 9, 0.92, 1, 500, { bus: "protected", duck: "threat" }),
  obj_core_exposed_enemy: S("structures", 9, 0.90, 1, 500, { bus: "protected" }),
  // News of the whole map (sound v6): a Node or a Gate fell where the listener is not, the Relay opened or is being taken.
  // They sound on the incoming sub-bus, which steps back 7 dB under the announcer's call that follows them.
  obj_node_own: S("structures", 9, 0.86, 1, 300, { bus: "protected", duck: "threat" }),
  obj_node_enemy: S("structures", 8, 0.86, 1, 300, { bus: "protected" }),
  obj_gate_own: S("structures", 9, 0.92, 1, 500, { bus: "protected", duck: "threat" }),
  obj_gate_enemy: S("structures", 9, 0.90, 1, 500, { bus: "protected" }),
  obj_relay_open: S("structures", 7, 0.80, 1, 500, { bus: "protected" }),
  obj_relay_contested: S("structures", 9, 0.86, 1, 1200, { bus: "protected", duck: "threat" }),

  // Jungle & Camps
  hound_growl: S("jungle", 3, 0.68, 1, 1500),
  hound_bite: S("jungle", 3, 0.60, 2, 95),
  hound_death: S("jungle", 4, 0.72, 2, 0),
  vendor_rattle: S("jungle", 3, 0.68, 1, 1500),
  vendor_snap: S("jungle", 3, 0.62, 2, 95),
  vendor_can_drop: S("jungle", 4, 0.72, 1, 0),
  wrecker_step: S("jungle", 4, 0.72, 2, 260),
  wrecker_swing: S("jungle", 5, 0.82, 1, 220),
  wrecker_impact: S("jungle", 6, 0.86, 1, 220),
  wrecker_collapse: S("jungle", 9, 1.04, 1, 0, { bus: "protected", duck: "threat" }),
  wrecker_ground_impact: S("jungle", 10, 1.06, 1, 0, { bus: "protected", duck: "threat" }),
  wrecker_despawn: S("jungle", 7, 0.84, 1, 400, { bus: "protected" }),
  swarm_hum_loop: S("jungle", 1, 0.55, 1, 0, { bus: "bed" }),
  swarm_attack: S("jungle", 2, 0.45, 2, 90),
  swarm_death: S("jungle", 3, 0.65, 2, 60),
  buff_escort_pickup: S("jungle", 7, 0.84, 1, 0, { bus: "protected" }),
  buff_bite_pickup: S("jungle", 7, 0.84, 1, 0, { bus: "protected" }),
  buff_overclock_pickup: S("jungle", 7, 0.84, 1, 0, { bus: "protected" }),
  // A camp buff of the own Operative ran out (sound v6).
  buff_expired: S("jungle", 6, 0.84, 1, 400, { bus: "protected" }),

  // Programs (by damage family + shape + ally/enemy + hard-control CC; area/AoE group-capped so 8-player brawls stay clear)
  kinetic_cast: S("programs", 6, 0.82, 3, 50),
  kinetic_hit: S("programs", 5, 0.80, 3, 55, { capGroup: "prog_hit", groupMax: 4, groupGapMs: 40 }),
  kinetic_area: S("programs", 6, 0.88, 2, 130, { capGroup: "prog_area", groupMax: 2, groupGapMs: 110 }),
  tech_cast: S("programs", 6, 0.82, 3, 50),
  tech_hit: S("programs", 5, 0.82, 3, 55, { capGroup: "prog_hit", groupMax: 4, groupGapMs: 40 }),
  tech_area: S("programs", 6, 0.88, 2, 130, { capGroup: "prog_area", groupMax: 2, groupGapMs: 110 }),
  override_cast: S("programs", 6, 0.84, 3, 50),
  override_hit: S("programs", 5, 0.84, 3, 55, { capGroup: "prog_hit", groupMax: 4, groupGapMs: 40 }),
  override_area: S("programs", 6, 0.88, 2, 130, { capGroup: "prog_area", groupMax: 2, groupGapMs: 110 }),
  prog_line_ally: S("programs", 7, 0.94, 3, 55),
  prog_line_enemy: S("programs", 8, 1.02, 3, 55, { bus: "protected" }),
  prog_cone_ally: S("programs", 6, 0.82, 2, 70, { capGroup: "prog_aoe", groupMax: 2, groupGapMs: 95 }),
  prog_cone_enemy: S("programs", 7, 0.88, 2, 70, { capGroup: "prog_aoe", groupMax: 2, groupGapMs: 95 }),
  prog_circle_warn: S("programs", 8, 0.82, 2, 120, { bus: "protected" }),
  prog_nova_ally: S("programs", 6, 0.84, 2, 90, { capGroup: "prog_aoe", groupMax: 2, groupGapMs: 95 }),
  prog_nova_enemy: S("programs", 7, 0.90, 2, 90, { capGroup: "prog_aoe", groupMax: 2, groupGapMs: 95 }),
  prog_target_ally: S("programs", 6, 0.76, 3, 55),
  prog_target_enemy: S("programs", 7, 0.82, 3, 55),
  prog_move_dash: S("programs", 6, 0.74, 2, 75),
  prog_move_blink: S("programs", 6, 0.78, 2, 75),
  prog_cc_hit: S("programs", 9, 0.90, 2, 110, { bus: "protected", duck: "threat" }),
  // Uplink channel loop (pitch/cadence rises with progress), break, departure, and base-pad arrival.
  uplink_channel_loop: S("programs", 6, 0.95, 1, 0, { bus: "sfx" }),
  uplink_break: S("programs", 9, 1.02, 2, 80, { bus: "protected", duck: "threat" }),
  uplink_depart: S("programs", 8, 0.92, 2, 80, { bus: "sfx" }),
  uplink_arrive: S("programs", 9, 0.96, 2, 80, { bus: "protected" }),

  // UI, Private Confirmations & Stingers
  confirm_lasthit: S("ui", 9, 0.86, 2, 55, { bus: "protected" }),
  confirm_deny: S("ui", 9, 0.84, 1, 70, { bus: "protected" }),
  confirm_kill: S("ui", 9, 0.94, 1, 140, { bus: "protected" }),
  confirm_assist: S("ui", 8, 0.82, 1, 140, { bus: "protected" }),
  ui_click: S("ui", 5, 0.70, 1, 45, { bus: "protected" }),
  ui_purchase: S("ui", 9, 0.85, 1, 100, { bus: "protected" }),
  ui_quote: S("ui", 3, 0.55, 1, 150, { bus: "protected" }),
  ui_insufficient: S("ui", 9, 0.84, 1, 280, { bus: "protected" }),
  ui_ping: S("ui", 7, 0.75, 1, 250, { bus: "protected" }),
  // The three seconds before the horn (sound v6).
  countdown_tick: S("ui", 9, 0.80, 1, 300, { bus: "protected" }),
  match_start_horn: S("ui", 10, 0.95, 1, 0, { bus: "protected" }),
  victory: S("ui", 10, 0.95, 1, 0, { bus: "music" }),
  defeat: S("ui", 10, 0.95, 1, 0, { bus: "music" }),

  // Ambience (bed bus)
  district_bluehour_loop: S("ambience", 0, 0.85, 1, 0, { bus: "bed" }),
  district_rain_loop: S("ambience", 0, 1, 1, 0, { bus: "bed" }),
};

/** Routing tier for threat-ranked crowd filtering (`own` = dry full-range, `crowd` = softened, `ambient` = recessed). */
export type MixTier = "own" | "crowd" | "ambient";
/** Optional sidechain ducking trigger carried by an individual occurrence. */
export type ImpactDuck = "none" | "threat" | "personal" | "heavy" | "program" | "incomingSkillshot" | "interrupt";

/** A sound to play: at a place on the map (x, y in metres) or unplaced for UI/global cues. */
export interface SoundRequest {
  id: string;
  x?: number;
  y?: number;
  /** Extra linear gain multiplier for this occurrence. */
  gain?: number;
  /** Raises or lowers the priority of this occurrence (own Operative's actions). */
  boost?: number;
  /** Optional target merge key so multiple simultaneous hits on one unit collapse cleanly. */
  targetKey?: string;
  /** Override bus (e.g. own CC hit on protectedBus vs distant CC hit on sfxBus). */
  bus?: AudioBus;
  /** Route local player's own ability casts through the duckable ownCast sub-bus so incoming skillshots cut through. */
  ownCast?: boolean;
  /** Route local incoming-damage cues through incomingBus so announcer, voice, and interrupt cues duck them cleanly. */
  incoming?: boolean;
  /** Optional Web Audio start delay in seconds (e.g. staggering arrival after departure). */
  delay?: number;
  /** Optional playback rate multiplier (scales pitch/speed slightly for light vs heavy hits or round-robin drift). */
  rate?: number;
  /** Subtle high-shelf filter tilt in dB (±1.5 dB) for round-robin organic timbre drift. */
  filterTiltDb?: number;
  /** Threat-ranked mix tier for spectral recession of non-player crowd and drone noise. */
  tier?: MixTier;
  /** Multiplier on computed stereo pan (0 = dead center for incoming damage, 0.25 = tight center for own hits). */
  panScale?: number;
  /** Optional per-occurrence sidechain duck trigger (voice & music yield under own hits / incoming damage / heavy strikes / Programs). */
  duck?: ImpactDuck;
}

/** What the rules need to know about a unit when its event plays. */
export interface UnitInfo {
  kind: "operative" | "drone" | "neutral" | "projectile" | "pickup" | "sensor" | "structure";
  subtype: string;
  x: number;
  y: number;
  team?: string;
  maxIntegrity?: number;
  integrity?: number;
}

export interface CastMeta {
  shape: "line" | "cone" | "circle" | "nova" | "target" | "move" | "self";
  blink?: boolean;
  ally: boolean;
  look: string;
  hasShield?: boolean;
  hasHeal?: boolean;
  recall?: boolean;
}

export interface EventContext {
  /** The unit or structure behind a handle, as last drawn; null if unknown. */
  unit(id: number | null): UnitInfo | null;
  selfId: number;
  myTeam?: string;
  /** Local Operative's current integrity share (0..1) so incoming damage shifts darker below 40%. */
  selfIntegrityRatio?: number;
  /** Damage look of a seen Program cast or hit: kinetic, tech, override or none. */
  look(casterId: number | null, program: string | null): string;
  /** Optional detailed cast metadata (shape, blink, ally/enemy, shield/heal) for distinct Program audio. */
  castMeta?(casterId: number | null, program: string | null): CastMeta | null;
  /** Optional attacker range indicator for Operative melee vs ranged basic attack (default ranged). */
  isMelee?(attackerId: number, targetId?: number | null): boolean;
  /** Optional figure id behind an Operative handle, for per-figure release and impact cues. */
  figureOf?(unitId: number | null): string | null;
}

/** Per-Operative attack release cue ids (level-matched to op_attack_ranged). */
export const FIGURE_ATTACK_CUE: Readonly<Record<string, string>> = {
  sudo: "op_atk_sudo",
  hush: "op_atk_hush",
  lux: "op_atk_lux",
  magpie: "op_atk_magpie",
  volty: "op_atk_volty",
  halo: "op_atk_halo",
  afk: "op_atk_afk",
  oma: "op_atk_oma",
  opal: "op_atk_opal",
  mvp: "op_atk_mvp",
};

/** Per-Operative material-matched impact cue ids. */
export const FIGURE_HIT_CUE: Readonly<Record<string, string>> = {
  sudo: "op_hit_sudo",
  hush: "op_hit_hush",
  lux: "op_hit_lux",
  magpie: "op_hit_magpie",
  volty: "op_hit_volty",
  halo: "op_hit_halo",
  afk: "op_hit_afk",
  oma: "op_hit_oma",
  opal: "op_hit_opal",
  mvp: "op_hit_mvp",
};

/** Release cue id for an Operative figure (primary take), or null if none is registered. */
export function figureAttackCue(figure: string | null | undefined): string | null {
  if (!figure) return null;
  return FIGURE_ATTACK_CUE[figure] ?? null;
}

/** All 3 round-robin release cue ids for an Operative figure. */
export function figureAttackVariants(figure: string | null | undefined): readonly string[] {
  const base = figureAttackCue(figure);
  return base ? [base, `${base}_2`, `${base}_3`] : [];
}

/** Impact cue id for an Operative figure, or null if none is registered. */
export function figureHitCue(figure: string | null | undefined): string | null {
  if (!figure) return null;
  return FIGURE_HIT_CUE[figure] ?? null;
}

const figureAtkTurn = new Map<string, number>();
const DRIFT_RATES = [1.0, 1.024, 0.977, 1.013, 0.988, 1.028] as const;
const DRIFT_TILT_DB = [0, 1.4, -1.4, -0.9, 1.1, -1.2] as const;

/** Sound requests for an Operative basic attack (ranged or melee), rotating 3 round-robin takes + subtle pitch/filter drift. */
export function operativeAttackSounds(
  figure: string | null | undefined,
  melee: boolean,
  own: boolean,
  pos: { x?: number; y?: number },
): SoundRequest[] {
  const variants = figureAttackVariants(figure);
  const common = own
    ? { boost: 3, bus: "protected" as const, tier: "own" as const, panScale: 0.25 }
    : { boost: 0, tier: "crowd" as const };
  if (variants.length === 0) {
    return [{ id: melee ? "op_attack_melee" : "op_attack_ranged", ...pos, gain: own ? 1.05 : 0.44, ...common }];
  }
  const key = figure!;
  const turn = figureAtkTurn.get(key) ?? 0;
  figureAtkTurn.set(key, turn + 1);
  const cue = variants[turn % variants.length];
  const rate = DRIFT_RATES[turn % DRIFT_RATES.length];
  const filterTiltDb = DRIFT_TILT_DB[turn % DRIFT_TILT_DB.length];
  if (melee) {
    return [
      { id: cue, ...pos, gain: own ? 1.06 : 0.42, rate, filterTiltDb, ...common },
      { id: "op_attack_melee", ...pos, gain: own ? 0.28 : 0.18, rate, ...common },
    ];
  }
  return [{ id: cue, ...pos, gain: own ? 1.08 : 0.44, rate, filterTiltDb, ...common }];
}

/** The view events this table answers. */
export type SoundEvent =
  | { type: "attack"; attacker: number; target: number | null }
  | { type: "damage"; target: number; attacker: number | null; damageType: string; sourceKind: string; program?: string | null; amount: number; absorbed?: number }
  | { type: "death"; entity: number }
  | { type: "heal"; target: number; amount: number }
  | { type: "lastHit"; denied: boolean; credits: number; target?: number | null }
  | { type: "cast"; caster: number; program: string }
  | { type: "pickup"; entity: number; buff: string }
  | { type: "purchase" }
  | { type: "structure"; structure: number; change: string };

const METAL = ["drone_hit_metal_01", "drone_hit_metal_02", "drone_hit_metal_03"];
const INC_LIGHT = ["incoming_damage_light_1", "incoming_damage_light_2", "incoming_damage_light_3", "incoming_damage_light_4"] as const;
const INC_MED = ["incoming_damage", "incoming_damage_2", "incoming_damage_3", "incoming_damage_4"] as const;
const INC_LOW = ["incoming_damage_low", "incoming_damage_low_2", "incoming_damage_low_3"] as const;
const INC_DRIFT = [1.0, 1.024, 0.978, 1.012] as const;
const INC_TILT = [0, 1.1, -1.2, -0.7] as const;
let metalTurn = 0;
let incLightTurn = 0;
let incMedTurn = 0;
let incLowTurn = 0;

function at(u: UnitInfo | null): { x?: number; y?: number } {
  return u ? { x: u.x, y: u.y } : {};
}

function attackSound(u: UnitInfo, melee: boolean): string | null {
  if (u.kind === "drone" && u.subtype === "wrecker") return "wrecker_swing";
  if (u.kind === "drone") return u.subtype === "ranged" ? "drone_ranged_shot" : u.subtype === "siege" ? "drone_siege_mortar_fire" : "drone_melee_attack";
  if (u.kind === "structure") return u.subtype === "gate" ? "gate_volley" : "node_shot";
  if (u.kind === "operative") return melee ? "op_attack_melee" : "op_attack_ranged";
  if (u.kind === "neutral") {
    switch (u.subtype) {
      case "hounds":
        return "hound_bite";
      case "discs":
        return "swarm_attack";
      case "vendor":
        return "vendor_snap";
      case "wrecker":
        return "wrecker_swing";
      case "strays":
        return "drone_melee_attack";
      default:
        return null;
    }
  }
  return null;
}

function deathSound(u: UnitInfo, myTeam: string | undefined): string | null {
  if (u.kind === "drone" && u.subtype === "wrecker") return "wrecker_collapse";
  if (u.kind === "drone") return u.subtype === "ranged" ? "drone_ranged_death" : u.subtype === "siege" ? "drone_siege_death" : "drone_melee_death";
  if (u.kind === "sensor") return "swarm_death";
  if (u.kind === "operative") return myTeam && u.team === myTeam ? "op_death_ally" : "op_death_enemy";
  if (u.kind === "neutral") {
    switch (u.subtype) {
      case "hounds":
        return "hound_death";
      case "discs":
        return "swarm_death";
      case "vendor":
        return "vendor_can_drop";
      case "wrecker":
        return "wrecker_collapse";
      case "strays":
        return "drone_melee_death";
      default:
        return null;
    }
  }
  return null;
}

function lookSound(look: string, what: "cast" | "hit" | "area"): string {
  const type = look === "kinetic" || look === "override" ? look : "tech";
  return `${type}_${what}`;
}

/** Extracts shield/heal flags from compiled Program blocks (protocol 7 `def.*` plus legacy `st.*`). */
export function defensiveFlagsOf(nodes: readonly { block: string }[]): { hasShield: boolean; hasHeal: boolean } {
  let hasShield = false;
  let hasHeal = false;
  for (const n of nodes) {
    if (n.block === "def.shield" || n.block === "def.spell_shield" || n.block === "st.shield") hasShield = true;
    else if (n.block === "def.heal" || n.block === "st.heal") hasHeal = true;
  }
  return { hasShield, hasHeal };
}

/** Picks the best Program cast signature from shape + ally/enemy + defensive blocks, falling back to damage look. */
export function castSoundOf(meta: CastMeta | null, fallbackLook: string): string {
  if (!meta) return lookSound(fallbackLook, "cast");
  switch (meta.shape) {
    case "move":
      return meta.blink ? "prog_move_blink" : "prog_move_dash";
    case "line":
      return meta.ally ? "prog_line_ally" : "prog_line_enemy";
    case "cone":
      return meta.ally ? "prog_cone_ally" : "prog_cone_enemy";
    case "nova":
      return meta.ally ? "prog_nova_ally" : "prog_nova_enemy";
    case "target":
      return meta.ally ? "prog_target_ally" : "prog_target_enemy";
    case "self":
      if (meta.hasShield) return "shield_up";
      if (meta.hasHeal) return "heal_pulse";
      return lookSound(meta.look, "cast");
    case "circle":
      return lookSound(meta.look, "cast");
  }
}

/** The sounds one view event makes at render time. */
export function eventSounds(ev: SoundEvent, ctx: EventContext): SoundRequest[] {
  switch (ev.type) {
    case "attack": {
      const a = ctx.unit(ev.attacker);
      if (!a) return [];
      const own = ev.attacker === ctx.selfId;
      const melee = ctx.isMelee?.(ev.attacker, ev.target) ?? false;
      if (a.kind === "operative") {
        return operativeAttackSounds(ctx.figureOf?.(ev.attacker), melee, own, at(a));
      }
      const id = attackSound(a, melee);
      if (!id) return [];
      const tier = a.kind === "drone" && a.subtype !== "wrecker" ? "ambient" : "crowd";
      return [{ id, ...at(a), gain: own ? 1.05 : tier === "ambient" ? 0.72 : 0.92, boost: own ? 3 : 0, tier }];
    }
    case "damage": {
      if (ev.sourceKind === "dot" || ev.sourceKind === "world") return [];
      const absorbed = ev.absorbed ?? 0;
      const total = ev.amount + absorbed;
      if (total < 0.5) return [];
      const t = ctx.unit(ev.target);
      if (!t) return [];
      const a = ctx.unit(ev.attacker);
      const prio = hitPriority(ctx.selfId, ev.attacker, ev.target, t.kind === "operative" || a?.kind === "operative");
      const maxHp = t.maxIntegrity ?? 0;
      const scale = maxHp > 0 ? hitScale(total, maxHp, prio, false) : null;
      const fraction = maxHp > 0 ? Math.min(1, total / maxHp) : 0;
      const heavy = Boolean(scale?.heavy) || (maxHp === 0 && total >= 160);
      const light = maxHp > 0 && fraction < 0.08;
      const rate = heavy ? 0.93 : light ? 1.06 : 1.0;
      const sizeGain = maxHp > 0 ? 0.84 + 0.34 * Math.min(1, fraction / 0.20) : 1.0;
      const targetKey = `hit:${ev.target}`;
      const shieldAbsorbed = absorbed > 0 && absorbed >= ev.amount;

      // 1) Incoming damage to the local player (danger): scaled by share of maxIntegrity, varied, rate-limited, and duckable under speech/interrupts.
      if (prio === "danger") {
        const reqs: SoundRequest[] = [];
        const effFrac = maxHp > 0 ? fraction : Math.min(1, total / 600);
        const isPoke = !ev.program && !heavy && effFrac < 0.055 && (a?.kind !== "operative" || effFrac < 0.04);
        const lowHealth = (ctx.selfIntegrityRatio ?? 1) < 0.40;
        const postRatio =
          maxHp > 0 && t.integrity !== undefined ? Math.max(0, (t.integrity - ev.amount) / maxHp) : (ctx.selfIntegrityRatio ?? 1);
        const criticalHealth = (ctx.selfIntegrityRatio ?? 1) < 0.30 || postRatio < 0.30;

        if (shieldAbsorbed) {
          const duck: ImpactDuck = ev.program ? "incomingSkillshot" : isPoke ? "none" : "personal";
          reqs.push({ id: "shield_hit", ...at(t), gain: isPoke ? 0.65 : 1.02, boost: isPoke ? 1 : 4, bus: "protected", incoming: true, tier: "own", panScale: 0, duck });
        } else if (isPoke) {
          const turn = incLightTurn++;
          const lightGain = 0.58 + 0.34 * Math.min(1, effFrac / 0.055);
          reqs.push({
            id: INC_LIGHT[turn % INC_LIGHT.length],
            ...at(t),
            gain: lightGain,
            boost: 0,
            bus: "protected",
            incoming: true,
            tier: "own",
            panScale: 0,
            rate: INC_DRIFT[turn % INC_DRIFT.length],
            filterTiltDb: INC_TILT[turn % INC_TILT.length],
            duck: "none",
          });
        } else {
          const duck: ImpactDuck = ev.program ? "incomingSkillshot" : heavy || lowHealth ? "heavy" : "personal";
          const scaleFrac = Math.max(0, Math.min(1, (effFrac - 0.055) / 0.145));
          const incGain = 0.86 + 0.32 * scaleFrac;
          const turn = lowHealth ? incLowTurn++ : incMedTurn++;
          const id = lowHealth ? INC_LOW[turn % INC_LOW.length] : INC_MED[turn % INC_MED.length];
          const baseRate = heavy ? 0.93 : 1.0;
          reqs.push({
            id,
            ...at(t),
            gain: incGain,
            boost: 5,
            bus: "protected",
            incoming: true,
            tier: "own",
            panScale: 0,
            rate: baseRate * INC_DRIFT[turn % INC_DRIFT.length],
            filterTiltDb: INC_TILT[turn % INC_TILT.length],
            duck,
          });
          if (criticalHealth) {
            reqs.push({
              id: "incoming_distress",
              ...at(t),
              gain: 0.92,
              boost: 4,
              bus: "protected",
              incoming: true,
              tier: "own",
              panScale: 0,
            });
          }
        }
        if (ev.program) {
          reqs.push({
            id: lookSound(ev.damageType, "hit"),
            ...at(t),
            gain: heavy ? 1.02 : 0.88,
            boost: 4,
            bus: "protected",
            incoming: true,
            tier: "own",
            panScale: 0.18,
            rate,
            duck: "incomingSkillshot",
          });
        } else if ((a?.kind === "neutral" || a?.kind === "drone") && a.subtype === "wrecker") {
          reqs.push({ id: "wrecker_impact", ...at(t), gain: 0.92, boost: 3, tier: "own", panScale: 0.25 });
        } else if (heavy && !shieldAbsorbed) {
          reqs.push({ id: "heavy_hit_impact", ...at(t), gain: 0.76, boost: 3, tier: "own", panScale: 0, rate: 0.94 });
        }
        return reqs;
      }

      // 2) Local player landing a hit (personal): warm centered confirmation + foregrounded figure/program contact material.
      if (prio === "personal") {
        const reqs: SoundRequest[] = [];
        const duck: ImpactDuck = ev.program ? "program" : heavy ? "heavy" : "personal";
        reqs.push({
          id: heavy ? "own_hit_heavy" : "own_hit_confirm",
          ...at(t),
          gain: heavy ? Math.min(1.16, 0.96 * sizeGain) : Math.min(0.92, 0.78 * sizeGain),
          boost: 4,
          bus: "protected",
          tier: "own",
          panScale: 0.18,
          rate,
          duck,
        });
        if (shieldAbsorbed) {
          reqs.push({ id: "shield_hit", ...at(t), gain: 0.90, boost: 3, bus: "protected", tier: "own", panScale: 0.24, targetKey });
          return reqs;
        }
        if (ev.program) {
          reqs.push({
            id: lookSound(ev.damageType, "hit"),
            ...at(t),
            gain: heavy ? 1.08 : 0.92,
            boost: 3,
            bus: "protected",
            tier: "own",
            panScale: 0.26,
            rate,
            targetKey,
            duck: "program",
          });
          return reqs;
        }
        if (t.kind === "structure") {
          reqs.push({ id: "structure_hit", ...at(t), gain: 0.90, boost: 2, bus: "protected", tier: "own", panScale: 0.28, rate, targetKey });
          return reqs;
        }
        const figHit = figureHitCue(ctx.figureOf?.(ev.attacker));
        if (figHit) {
          // Route figure contact impact to protected bus (10 ms behind tight confirm tick) so each Operative's material rings on contact!
          reqs.push({
            id: figHit,
            ...at(t),
            gain: t.kind === "operative" ? 1.10 : 0.86,
            boost: 4,
            bus: "protected",
            tier: "own",
            panScale: 0.24,
            delay: 0.010,
            rate,
            targetKey,
          });
          return reqs;
        }
        if (t.kind === "drone" || t.kind === "neutral" || t.kind === "sensor") {
          const id = METAL[metalTurn++ % METAL.length];
          reqs.push({ id, ...at(t), gain: 0.68, boost: 2, tier: "own", panScale: 0.30, rate, targetKey });
          return reqs;
        }
        return reqs;
      }

      // 3) Observed Operative combat (other players): recedes cleanly behind local player via crowd filter & lower gain.
      if (prio === "observed") {
        if (shieldAbsorbed) return [{ id: "shield_hit", ...at(t), gain: 0.56, tier: "crowd", targetKey }];
        if (ev.program) {
          return [{ id: lookSound(ev.damageType, "hit"), ...at(t), gain: heavy ? 0.82 : 0.60, boost: heavy ? 1 : 0, tier: "crowd", rate, targetKey, duck: heavy ? "heavy" : "none" }];
        }
        if (a?.kind === "drone" && a.subtype === "siege") return [{ id: "drone_siege_mortar_impact", ...at(t), gain: 0.62, tier: "crowd", targetKey }];
        if ((a?.kind === "neutral" || a?.kind === "drone") && a.subtype === "wrecker") return [{ id: "wrecker_impact", ...at(t), gain: 0.82, tier: "crowd", targetKey }];
        const reqs: SoundRequest[] = [];
        if (t.kind === "structure") {
          reqs.push({ id: "structure_hit", ...at(t), gain: 0.54, tier: "crowd", rate, targetKey });
        } else if (t.kind === "operative") {
          const figHit = a?.kind === "operative" ? figureHitCue(ctx.figureOf?.(ev.attacker)) : null;
          reqs.push({ id: figHit ?? "op_hit", ...at(t), gain: Math.min(0.54, 0.40 * sizeGain), tier: "crowd", rate, targetKey });
        } else {
          const id = METAL[metalTurn++ % METAL.length];
          reqs.push({ id, ...at(t), gain: 0.42, tier: "ambient", targetKey });
        }
        if (heavy) reqs.push({ id: "heavy_hit_impact", ...at(t), gain: 0.62, boost: 1, tier: "crowd", rate: 0.94 });
        return reqs;
      }

      // 4) Ambient non-Operative wave combat: heavily recessed so minion noise never blurs team fights.
      if (shieldAbsorbed) return [{ id: "shield_hit", ...at(t), gain: 0.42, tier: "ambient", targetKey }];
      if (ev.program) return [{ id: lookSound(ev.damageType, "hit"), ...at(t), gain: 0.48, tier: "ambient", rate, targetKey }];
      if (a?.kind === "drone" && a.subtype === "siege") return [{ id: "drone_siege_mortar_impact", ...at(t), gain: 0.54, tier: "ambient", targetKey }];
      if ((a?.kind === "neutral" || a?.kind === "drone") && a.subtype === "wrecker") return [{ id: "wrecker_impact", ...at(t), gain: 0.78, tier: "crowd", targetKey }];
      if (t.kind === "structure") return [{ id: "structure_hit", ...at(t), gain: 0.46, tier: "ambient", targetKey }];
      if (t.kind === "drone" || t.kind === "neutral" || t.kind === "sensor") {
        const id = METAL[metalTurn++ % METAL.length];
        return [{ id, ...at(t), gain: 0.40, tier: "ambient", targetKey }];
      }
      return [];
    }
    case "death": {
      const u = ctx.unit(ev.entity);
      const id = u ? deathSound(u, ctx.myTeam) : null;
      const tier = u && u.kind === "drone" && u.subtype !== "wrecker" ? "ambient" : "own";
      return u && id ? [{ id, ...at(u), boost: ev.entity === ctx.selfId ? 3 : 0, tier }] : [];
    }
    case "heal": {
      if (ev.amount < 45) return [];
      const u = ctx.unit(ev.target);
      if (!u) return [];
      const own = ev.target === ctx.selfId;
      return [{ id: "heal_pulse", ...(own ? {} : at(u)), gain: own ? 0.9 : 0.52, boost: own ? 2 : 0, tier: own ? "own" : "crowd" }];
    }
    case "lastHit":
      return [{ id: ev.denied ? "confirm_deny" : "confirm_lasthit" }];
    case "cast": {
      const u = ctx.unit(ev.caster);
      if (!u) return [];
      const meta = ctx.castMeta?.(ev.caster, ev.program) ?? null;
      // Uplink / recall Programs are driven by the dedicated rising channel loop, break, depart, and arrive cues.
      if (meta?.recall) return [];
      const id = castSoundOf(meta, ctx.look(ev.caster, ev.program));
      const own = ev.caster === ctx.selfId;
      const hostile = Boolean(meta && !meta.ally);
      const reqs: SoundRequest[] = [{
        id,
        ...at(u),
        gain: own ? 1.08 : hostile ? 0.98 : 0.64,
        boost: own ? 4 : hostile ? 3 : 0,
        bus: own || (hostile && meta?.shape === "line") ? "protected" : "sfx",
        ownCast: own,
        tier: own || hostile ? "own" : "crowd",
        panScale: own ? 0.25 : 1,
        duck: own ? "program" : hostile ? "program" : "none",
      }];
      const figCue = u.kind === "operative" ? figureAttackCue(ctx.figureOf?.(ev.caster)) : null;
      if (figCue && own) reqs.push({ id: figCue, ...at(u), gain: 0.24, boost: 1, ownCast: true, tier: "own", panScale: 0.25 });
      return reqs;
    }
    case "pickup": {
      const u = ctx.unit(ev.entity);
      const buff = ev.buff.toLowerCase();
      const id = buff === "escort" || buff === "bite" || buff === "overclock" ? `buff_${buff}_pickup` : null;
      return id ? [{ id, ...at(u) }] : [];
    }
    case "purchase":
      return [{ id: "ui_purchase" }];
    case "structure": {
      const s = ctx.unit(ev.structure);
      if (!s) return [];
      if (ev.change === "restored") return [{ id: "gate_online", ...at(s) }];
      if (s.subtype === "core") return [{ id: "core_destroyed", ...at(s), gain: 1 }];
      if (s.subtype === "gate") return [{ id: "gate_destroyed", ...at(s) }];
      return [{ id: "node_destroyed", ...at(s) }];
    }
  }
  return [];
}

/** The sound of a zone appearing or a telegraph landing, by the Program's look. */
export function areaSound(look: string): string {
  return lookSound(look, "area");
}
