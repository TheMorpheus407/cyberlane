// Match sound rules (pure: no Web Audio, no DOM, so tests run in Node).
// Sound IDs match art/audio/sfx/<group>/<id>.ogg 1:1. Re-exports VoicePool and VoiceDirector for callers/tests.
#include "client/audio/soundMap.h"

#include "client/game/hitFeedbackModel.h"

namespace cl::client {

namespace {
struct ExtraRule;
CL_ENUM(LookSoundWhat, cast, hit, area);
}  // namespace

static base::Ref<SoundInfo> S(SoundGroup group, double priority, double gain, double max, double gapMs, base::Ref<ExtraRule> extra);
static base::Ref<OperativeAttackSoundsPos> at(base::Null<base::Ref<UnitInfo>> u);
static base::Null<std::string> attackSound(base::Ref<UnitInfo> u, bool melee);
static base::Null<std::string> deathSound(base::Ref<UnitInfo> u, base::Opt<std::string> myTeam);
static std::string lookSound(std::string look, LookSoundWhat what);

static base::Map<std::string, double> figureAtkTurn();
static base::Array<double> DRIFT_RATES();
static base::Array<double> DRIFT_TILT_DB();
static base::Array<std::string> METAL();
static base::Array<std::string> INC_LIGHT();
static base::Array<std::string> INC_MED();
static base::Array<std::string> INC_LOW();
static base::Array<double> INC_DRIFT();
static base::Array<double> INC_TILT();
static base::Cell<double> metalTurn();
static base::Cell<double> incLightTurn();
static base::Cell<double> incMedTurn();
static base::Cell<double> incLowTurn();

namespace {
struct ExtraRule {
  base::Opt<AudioBus> bus = base::none;
  base::Opt<std::string> capGroup = base::none;
  base::Opt<double> groupMax = base::none;
  base::Opt<double> groupGapMs = base::none;
  base::Opt<bool> strictGap = base::none;
  base::Opt<SoundInfoDuck> duck = base::none;
  base::Opt<SoundInfoStatus> status = base::none;
};
CL_FIELDS(ExtraRule, bus, capGroup, groupMax, groupGapMs, strictGap, duck, status);
}  // namespace

static base::Ref<SoundInfo> S(SoundGroup group, double priority, double gain, double max, double gapMs,
                              base::Ref<ExtraRule> extra = base::make<ExtraRule>({})) {
  return base::make<SoundInfo>({{.max = max,
                                 .gapMs = gapMs,
                                 .capGroup = extra->capGroup,
                                 .groupMax = extra->groupMax,
                                 .groupGapMs = extra->groupGapMs,
                                 .strictGap = extra->strictGap},
                                group,
                                extra->bus.orElse(priority >= 8 ? AudioBus::protected_ : AudioBus::sfx),
                                priority,
                                gain,
                                extra->duck.orElse(SoundInfoDuck::none),
                                extra->status.orElse(SoundInfoStatus::final)});
}

base::Record<base::Ref<SoundInfo>> SOUNDS() {
  static thread_local const base::Record<base::Ref<SoundInfo>> value = {
      // Lane drones (loops on bed bus; metal hits & wave attacks strictly group-capped so waves never drown fights)
      {"drone_melee_move_loop", S(SoundGroup::lane, 1, 0.52, 1, 0, base::make<ExtraRule>({.bus = AudioBus::bed}))},
      {"drone_ranged_move_loop", S(SoundGroup::lane, 1, 0.50, 1, 0, base::make<ExtraRule>({.bus = AudioBus::bed}))},
      {"drone_siege_move_loop", S(SoundGroup::lane, 1, 0.58, 1, 0, base::make<ExtraRule>({.bus = AudioBus::bed}))},
      {"drone_melee_attack",
       S(SoundGroup::lane, 2, 0.22, 2, 165, base::make<ExtraRule>({.capGroup = "drone_atk", .groupMax = 2, .groupGapMs = 155}))},
      {"drone_ranged_shot", S(SoundGroup::lane, 2, 0.25, 2, 165, base::make<ExtraRule>({.capGroup = "drone_atk", .groupMax = 2, .groupGapMs = 155}))},
      {"drone_siege_mortar_fire", S(SoundGroup::lane, 3, 0.62, 2, 160)},
      {"drone_siege_mortar_impact", S(SoundGroup::lane, 3, 0.68, 2, 160)},
      {"drone_hit_metal_01",
       S(SoundGroup::lane, 1, 0.18, 1, 180, base::make<ExtraRule>({.capGroup = "drone_metal", .groupMax = 2, .groupGapMs = 170}))},
      {"drone_hit_metal_02",
       S(SoundGroup::lane, 1, 0.18, 1, 180, base::make<ExtraRule>({.capGroup = "drone_metal", .groupMax = 2, .groupGapMs = 170}))},
      {"drone_hit_metal_03",
       S(SoundGroup::lane, 1, 0.18, 1, 180, base::make<ExtraRule>({.capGroup = "drone_metal", .groupMax = 2, .groupGapMs = 170}))},
      {"drone_melee_death", S(SoundGroup::lane, 3, 0.54, 2, 130, base::make<ExtraRule>({.capGroup = "drone_die", .groupMax = 2, .groupGapMs = 110}))},
      {"drone_ranged_death",
       S(SoundGroup::lane, 3, 0.54, 2, 130, base::make<ExtraRule>({.capGroup = "drone_die", .groupMax = 2, .groupGapMs = 110}))},
      {"drone_siege_death", S(SoundGroup::lane, 4, 0.74, 2, 130)},

      // Combat & Material hits (distinct Operative / Structure / Shield / Death / Respawn)
      {"op_attack_ranged", S(SoundGroup::combat, 5, 0.84, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 2, .groupGapMs = 75}))},
      {"op_attack_melee", S(SoundGroup::combat, 5, 0.86, 3, 80, base::make<ExtraRule>({.capGroup = "op_melee", .groupMax = 2, .groupGapMs = 75}))},
      // Per-Operative signature attack release cues (3 round-robin takes per figure to prevent machine-gun repetition).
      {"op_atk_sudo", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_sudo_2", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_sudo_3", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_hush", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_hush_2", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_hush_3", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_lux", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_lux_2", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_lux_3", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_magpie", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_magpie_2", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_magpie_3", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_volty", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_volty_2", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_volty_3", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_halo", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_halo_2", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_halo_3", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_afk", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_afk_2", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_afk_3", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_oma", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_oma_2", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_oma_3", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_opal", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_opal_2", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_opal_3", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_mvp", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_mvp_2", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      {"op_atk_mvp_3", S(SoundGroup::combat, 5, 0.96, 3, 80, base::make<ExtraRule>({.capGroup = "op_atk", .groupMax = 4, .groupGapMs = 25}))},
      // Per-Operative material-matched contact impact cues (foregrounded on contact, never drowned by own_hit_confirm).
      {"op_hit_sudo", S(SoundGroup::combat, 6, 0.92, 3, 55, base::make<ExtraRule>({.capGroup = "op_hit", .groupMax = 3, .groupGapMs = 45}))},
      {"op_hit_hush", S(SoundGroup::combat, 6, 1.00, 3, 55, base::make<ExtraRule>({.capGroup = "op_hit", .groupMax = 3, .groupGapMs = 45}))},
      {"op_hit_lux", S(SoundGroup::combat, 6, 0.92, 3, 55, base::make<ExtraRule>({.capGroup = "op_hit", .groupMax = 3, .groupGapMs = 45}))},
      {"op_hit_magpie", S(SoundGroup::combat, 6, 1.02, 3, 55, base::make<ExtraRule>({.capGroup = "op_hit", .groupMax = 3, .groupGapMs = 45}))},
      {"op_hit_volty", S(SoundGroup::combat, 6, 0.92, 3, 55, base::make<ExtraRule>({.capGroup = "op_hit", .groupMax = 3, .groupGapMs = 45}))},
      {"op_hit_halo", S(SoundGroup::combat, 6, 0.96, 3, 55, base::make<ExtraRule>({.capGroup = "op_hit", .groupMax = 3, .groupGapMs = 45}))},
      {"op_hit_afk", S(SoundGroup::combat, 6, 0.92, 3, 55, base::make<ExtraRule>({.capGroup = "op_hit", .groupMax = 3, .groupGapMs = 45}))},
      {"op_hit_oma", S(SoundGroup::combat, 6, 0.96, 3, 55, base::make<ExtraRule>({.capGroup = "op_hit", .groupMax = 3, .groupGapMs = 45}))},
      {"op_hit_opal", S(SoundGroup::combat, 6, 0.98, 3, 55, base::make<ExtraRule>({.capGroup = "op_hit", .groupMax = 3, .groupGapMs = 45}))},
      {"op_hit_mvp", S(SoundGroup::combat, 6, 0.96, 3, 55, base::make<ExtraRule>({.capGroup = "op_hit", .groupMax = 3, .groupGapMs = 45}))},
      // Dedicated local-player hit confirmation, heavy hit punch, scaled & rate-limited incoming damage, and <30% distress cue.
      {"own_hit_confirm", S(SoundGroup::combat, 9, 0.82, 3, 45, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      {"own_hit_heavy", S(SoundGroup::combat, 10, 1.04, 2, 70, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      {"heavy_hit_impact", S(SoundGroup::combat, 8, 0.92, 2, 85, base::make<ExtraRule>({.bus = AudioBus::sfx}))},
      {"incoming_damage_light_1",
       S(SoundGroup::combat, 7, 0.78, 1, 160,
         base::make<ExtraRule>({.bus = AudioBus::protected_, .capGroup = "inc_light", .groupMax = 1, .groupGapMs = 210, .strictGap = true}))},
      {"incoming_damage_light_2",
       S(SoundGroup::combat, 7, 0.78, 1, 160,
         base::make<ExtraRule>({.bus = AudioBus::protected_, .capGroup = "inc_light", .groupMax = 1, .groupGapMs = 210, .strictGap = true}))},
      {"incoming_damage_light_3",
       S(SoundGroup::combat, 7, 0.78, 1, 160,
         base::make<ExtraRule>({.bus = AudioBus::protected_, .capGroup = "inc_light", .groupMax = 1, .groupGapMs = 210, .strictGap = true}))},
      {"incoming_damage_light_4",
       S(SoundGroup::combat, 7, 0.78, 1, 160,
         base::make<ExtraRule>({.bus = AudioBus::protected_, .capGroup = "inc_light", .groupMax = 1, .groupGapMs = 210, .strictGap = true}))},
      {"incoming_damage",
       S(SoundGroup::combat, 10, 0.96, 2, 70,
         base::make<ExtraRule>({.bus = AudioBus::protected_, .capGroup = "inc_dmg", .groupMax = 2, .groupGapMs = 115, .strictGap = true}))},
      {"incoming_damage_2",
       S(SoundGroup::combat, 10, 0.96, 2, 70,
         base::make<ExtraRule>({.bus = AudioBus::protected_, .capGroup = "inc_dmg", .groupMax = 2, .groupGapMs = 115, .strictGap = true}))},
      {"incoming_damage_3",
       S(SoundGroup::combat, 10, 0.96, 2, 70,
         base::make<ExtraRule>({.bus = AudioBus::protected_, .capGroup = "inc_dmg", .groupMax = 2, .groupGapMs = 115, .strictGap = true}))},
      {"incoming_damage_4",
       S(SoundGroup::combat, 10, 0.96, 2, 70,
         base::make<ExtraRule>({.bus = AudioBus::protected_, .capGroup = "inc_dmg", .groupMax = 2, .groupGapMs = 115, .strictGap = true}))},
      {"incoming_damage_low",
       S(SoundGroup::combat, 11, 1.04, 2, 80,
         base::make<ExtraRule>({.bus = AudioBus::protected_, .capGroup = "inc_dmg", .groupMax = 2, .groupGapMs = 115, .strictGap = true}))},
      {"incoming_damage_low_2",
       S(SoundGroup::combat, 11, 1.04, 2, 80,
         base::make<ExtraRule>({.bus = AudioBus::protected_, .capGroup = "inc_dmg", .groupMax = 2, .groupGapMs = 115, .strictGap = true}))},
      {"incoming_damage_low_3",
       S(SoundGroup::combat, 11, 1.04, 2, 80,
         base::make<ExtraRule>({.bus = AudioBus::protected_, .capGroup = "inc_dmg", .groupMax = 2, .groupGapMs = 115, .strictGap = true}))},
      {"incoming_distress", S(SoundGroup::combat, 10, 0.90, 1, 1200, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      {"op_hit", S(SoundGroup::combat, 4, 0.56, 3, 85, base::make<ExtraRule>({.capGroup = "op_hit", .groupMax = 2, .groupGapMs = 75}))},
      {"structure_hit", S(SoundGroup::combat, 3, 0.64, 2, 140, base::make<ExtraRule>({.capGroup = "struct_hit", .groupMax = 2, .groupGapMs = 130}))},
      {"shield_hit", S(SoundGroup::combat, 6, 0.80, 2, 95)},
      {"shield_up", S(SoundGroup::combat, 6, 0.74, 2, 160)},
      {"heal_pulse", S(SoundGroup::combat, 5, 0.60, 1, 650)},
      {"op_death_enemy", S(SoundGroup::combat, 8, 0.92, 2, 120, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      {"op_death_ally", S(SoundGroup::combat, 8, 0.88, 2, 120, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      // Grounded 500 ms power-up cue sitting ~6 dB beneath announcer voice.
      {"op_respawn", S(SoundGroup::combat, 11, 0.68, 1, 500, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      // The own Operative is eliminated (sound v6): the suit powering down, in place of op_death_ally for oneself.
      {"op_death_self", S(SoundGroup::combat, 11, 0.90, 1, 500, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      {"low_health_pulse",
       S(SoundGroup::combat, 9, 0.78, 1, 1800, base::make<ExtraRule>({.bus = AudioBus::protected_, .duck = SoundInfoDuck::threat}))},

      // Structures & Objectives
      {"node_shot", S(SoundGroup::structures, 5, 0.76, 2, 130)},
      {"gate_volley", S(SoundGroup::structures, 6, 0.82, 1, 220)},
      {"structure_target_warning",
       S(SoundGroup::structures, 9, 0.88, 1, 450, base::make<ExtraRule>({.bus = AudioBus::protected_, .duck = SoundInfoDuck::threat}))},
      {"node_destroyed", S(SoundGroup::structures, 8, 0.92, 1, 0, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      {"gate_destroyed",
       S(SoundGroup::structures, 9, 0.96, 1, 0, base::make<ExtraRule>({.bus = AudioBus::protected_, .duck = SoundInfoDuck::threat}))},
      {"gate_recharge", S(SoundGroup::structures, 6, 0.72, 1, 0)},
      {"gate_online", S(SoundGroup::structures, 7, 0.82, 1, 0)},
      {"core_alarm",
       S(SoundGroup::structures, 9, 0.90, 1, 1200, base::make<ExtraRule>({.bus = AudioBus::protected_, .duck = SoundInfoDuck::threat}))},
      {"core_damage_stage",
       S(SoundGroup::structures, 8, 0.92, 1, 500, base::make<ExtraRule>({.bus = AudioBus::protected_, .duck = SoundInfoDuck::threat}))},
      {"core_destroyed",
       S(SoundGroup::structures, 10, 1.0, 1, 0, base::make<ExtraRule>({.bus = AudioBus::protected_, .duck = SoundInfoDuck::threat}))},
      {"obj_relay_own", S(SoundGroup::structures, 8, 0.86, 1, 300, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      {"obj_relay_enemy",
       S(SoundGroup::structures, 8, 0.86, 1, 300, base::make<ExtraRule>({.bus = AudioBus::protected_, .duck = SoundInfoDuck::threat}))},
      {"obj_relay_tick", S(SoundGroup::structures, 4, 0.55, 1, 450, base::make<ExtraRule>({.bus = AudioBus::sfx}))},
      {"obj_wrecker_spawn",
       S(SoundGroup::structures, 9, 0.90, 1, 500, base::make<ExtraRule>({.bus = AudioBus::protected_, .duck = SoundInfoDuck::threat}))},
      {"obj_wrecker_own", S(SoundGroup::structures, 8, 1.10, 1, 300, base::make<ExtraRule>({.bus = AudioBus::sfx}))},
      {"obj_wrecker_enemy", S(SoundGroup::structures, 8, 1.12, 1, 300, base::make<ExtraRule>({.bus = AudioBus::sfx, .duck = SoundInfoDuck::threat}))},
      {"obj_core_exposed_own",
       S(SoundGroup::structures, 9, 0.92, 1, 500, base::make<ExtraRule>({.bus = AudioBus::protected_, .duck = SoundInfoDuck::threat}))},
      {"obj_core_exposed_enemy", S(SoundGroup::structures, 9, 0.90, 1, 500, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      // News of the whole map (sound v6): a Node or a Gate fell where the listener is not, the Relay opened or is being taken.
      // They sound on the incoming sub-bus, which steps back 7 dB under the announcer's call that follows them.
      {"obj_node_own",
       S(SoundGroup::structures, 9, 0.86, 1, 300, base::make<ExtraRule>({.bus = AudioBus::protected_, .duck = SoundInfoDuck::threat}))},
      {"obj_node_enemy", S(SoundGroup::structures, 8, 0.86, 1, 300, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      {"obj_gate_own",
       S(SoundGroup::structures, 9, 0.92, 1, 500, base::make<ExtraRule>({.bus = AudioBus::protected_, .duck = SoundInfoDuck::threat}))},
      {"obj_gate_enemy", S(SoundGroup::structures, 9, 0.90, 1, 500, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      {"obj_relay_open", S(SoundGroup::structures, 7, 0.80, 1, 500, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      {"obj_relay_contested",
       S(SoundGroup::structures, 9, 0.86, 1, 1200, base::make<ExtraRule>({.bus = AudioBus::protected_, .duck = SoundInfoDuck::threat}))},

      // Jungle & Camps
      {"hound_growl", S(SoundGroup::jungle, 3, 0.68, 1, 1500)},
      {"hound_bite", S(SoundGroup::jungle, 3, 0.60, 2, 95)},
      {"hound_death", S(SoundGroup::jungle, 4, 0.72, 2, 0)},
      {"vendor_rattle", S(SoundGroup::jungle, 3, 0.68, 1, 1500)},
      {"vendor_snap", S(SoundGroup::jungle, 3, 0.62, 2, 95)},
      {"vendor_can_drop", S(SoundGroup::jungle, 4, 0.72, 1, 0)},
      {"wrecker_step", S(SoundGroup::jungle, 4, 0.72, 2, 260)},
      {"wrecker_swing", S(SoundGroup::jungle, 5, 0.82, 1, 220)},
      {"wrecker_impact", S(SoundGroup::jungle, 6, 0.86, 1, 220)},
      {"wrecker_collapse", S(SoundGroup::jungle, 9, 1.04, 1, 0, base::make<ExtraRule>({.bus = AudioBus::protected_, .duck = SoundInfoDuck::threat}))},
      {"wrecker_ground_impact",
       S(SoundGroup::jungle, 10, 1.06, 1, 0, base::make<ExtraRule>({.bus = AudioBus::protected_, .duck = SoundInfoDuck::threat}))},
      {"wrecker_despawn", S(SoundGroup::jungle, 7, 0.84, 1, 400, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      {"swarm_hum_loop", S(SoundGroup::jungle, 1, 0.55, 1, 0, base::make<ExtraRule>({.bus = AudioBus::bed}))},
      {"swarm_attack", S(SoundGroup::jungle, 2, 0.45, 2, 90)},
      {"swarm_death", S(SoundGroup::jungle, 3, 0.65, 2, 60)},
      {"buff_escort_pickup", S(SoundGroup::jungle, 7, 0.84, 1, 0, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      {"buff_bite_pickup", S(SoundGroup::jungle, 7, 0.84, 1, 0, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      {"buff_overclock_pickup", S(SoundGroup::jungle, 7, 0.84, 1, 0, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      // A camp buff of the own Operative ran out (sound v6).
      {"buff_expired", S(SoundGroup::jungle, 6, 0.84, 1, 400, base::make<ExtraRule>({.bus = AudioBus::protected_}))},

      // Programs (by damage family + shape + ally/enemy + hard-control CC; area/AoE group-capped so 8-player brawls stay clear)
      {"kinetic_cast", S(SoundGroup::programs, 6, 0.82, 3, 50)},
      {"kinetic_hit", S(SoundGroup::programs, 5, 0.80, 3, 55, base::make<ExtraRule>({.capGroup = "prog_hit", .groupMax = 4, .groupGapMs = 40}))},
      {"kinetic_area", S(SoundGroup::programs, 6, 0.88, 2, 130, base::make<ExtraRule>({.capGroup = "prog_area", .groupMax = 2, .groupGapMs = 110}))},
      {"tech_cast", S(SoundGroup::programs, 6, 0.82, 3, 50)},
      {"tech_hit", S(SoundGroup::programs, 5, 0.82, 3, 55, base::make<ExtraRule>({.capGroup = "prog_hit", .groupMax = 4, .groupGapMs = 40}))},
      {"tech_area", S(SoundGroup::programs, 6, 0.88, 2, 130, base::make<ExtraRule>({.capGroup = "prog_area", .groupMax = 2, .groupGapMs = 110}))},
      {"override_cast", S(SoundGroup::programs, 6, 0.84, 3, 50)},
      {"override_hit", S(SoundGroup::programs, 5, 0.84, 3, 55, base::make<ExtraRule>({.capGroup = "prog_hit", .groupMax = 4, .groupGapMs = 40}))},
      {"override_area", S(SoundGroup::programs, 6, 0.88, 2, 130, base::make<ExtraRule>({.capGroup = "prog_area", .groupMax = 2, .groupGapMs = 110}))},
      {"prog_line_ally", S(SoundGroup::programs, 7, 0.94, 3, 55)},
      {"prog_line_enemy", S(SoundGroup::programs, 8, 1.02, 3, 55, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      {"prog_cone_ally", S(SoundGroup::programs, 6, 0.82, 2, 70, base::make<ExtraRule>({.capGroup = "prog_aoe", .groupMax = 2, .groupGapMs = 95}))},
      {"prog_cone_enemy", S(SoundGroup::programs, 7, 0.88, 2, 70, base::make<ExtraRule>({.capGroup = "prog_aoe", .groupMax = 2, .groupGapMs = 95}))},
      {"prog_circle_warn", S(SoundGroup::programs, 8, 0.82, 2, 120, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      {"prog_nova_ally", S(SoundGroup::programs, 6, 0.84, 2, 90, base::make<ExtraRule>({.capGroup = "prog_aoe", .groupMax = 2, .groupGapMs = 95}))},
      {"prog_nova_enemy", S(SoundGroup::programs, 7, 0.90, 2, 90, base::make<ExtraRule>({.capGroup = "prog_aoe", .groupMax = 2, .groupGapMs = 95}))},
      {"prog_target_ally", S(SoundGroup::programs, 6, 0.76, 3, 55)},
      {"prog_target_enemy", S(SoundGroup::programs, 7, 0.82, 3, 55)},
      {"prog_move_dash", S(SoundGroup::programs, 6, 0.74, 2, 75)},
      {"prog_move_blink", S(SoundGroup::programs, 6, 0.78, 2, 75)},
      {"prog_cc_hit", S(SoundGroup::programs, 9, 0.90, 2, 110, base::make<ExtraRule>({.bus = AudioBus::protected_, .duck = SoundInfoDuck::threat}))},
      // Uplink channel loop (pitch/cadence rises with progress), break, departure, and base-pad arrival.
      {"uplink_channel_loop", S(SoundGroup::programs, 6, 0.95, 1, 0, base::make<ExtraRule>({.bus = AudioBus::sfx}))},
      {"uplink_break", S(SoundGroup::programs, 9, 1.02, 2, 80, base::make<ExtraRule>({.bus = AudioBus::protected_, .duck = SoundInfoDuck::threat}))},
      {"uplink_depart", S(SoundGroup::programs, 8, 0.92, 2, 80, base::make<ExtraRule>({.bus = AudioBus::sfx}))},
      {"uplink_arrive", S(SoundGroup::programs, 9, 0.96, 2, 80, base::make<ExtraRule>({.bus = AudioBus::protected_}))},

      // UI, Private Confirmations & Stingers
      {"confirm_lasthit", S(SoundGroup::ui, 9, 0.86, 2, 55, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      {"confirm_deny", S(SoundGroup::ui, 9, 0.84, 1, 70, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      {"confirm_kill", S(SoundGroup::ui, 9, 0.94, 1, 140, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      {"confirm_assist", S(SoundGroup::ui, 8, 0.82, 1, 140, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      {"ui_click", S(SoundGroup::ui, 5, 0.70, 1, 45, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      {"ui_purchase", S(SoundGroup::ui, 9, 0.85, 1, 100, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      {"ui_quote", S(SoundGroup::ui, 3, 0.55, 1, 150, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      {"ui_insufficient", S(SoundGroup::ui, 9, 0.84, 1, 280, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      {"ui_ping", S(SoundGroup::ui, 7, 0.75, 1, 250, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      // The three seconds before the horn (sound v6).
      {"countdown_tick", S(SoundGroup::ui, 9, 0.80, 1, 300, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      {"match_start_horn", S(SoundGroup::ui, 10, 0.95, 1, 0, base::make<ExtraRule>({.bus = AudioBus::protected_}))},
      {"victory", S(SoundGroup::ui, 10, 0.95, 1, 0, base::make<ExtraRule>({.bus = AudioBus::music}))},
      {"defeat", S(SoundGroup::ui, 10, 0.95, 1, 0, base::make<ExtraRule>({.bus = AudioBus::music}))},

      // Ambience (bed bus)
      {"district_bluehour_loop", S(SoundGroup::ambience, 0, 0.85, 1, 0, base::make<ExtraRule>({.bus = AudioBus::bed}))},
      {"district_rain_loop", S(SoundGroup::ambience, 0, 1, 1, 0, base::make<ExtraRule>({.bus = AudioBus::bed}))},
  };
  return value;
}

base::Record<std::string> FIGURE_ATTACK_CUE() {
  static thread_local const base::Record<std::string> value = {
      {"sudo", "op_atk_sudo"}, {"hush", "op_atk_hush"}, {"lux", "op_atk_lux"}, {"magpie", "op_atk_magpie"}, {"volty", "op_atk_volty"},
      {"halo", "op_atk_halo"}, {"afk", "op_atk_afk"},   {"oma", "op_atk_oma"}, {"opal", "op_atk_opal"},     {"mvp", "op_atk_mvp"},
  };
  return value;
}

base::Record<std::string> FIGURE_HIT_CUE() {
  static thread_local const base::Record<std::string> value = {
      {"sudo", "op_hit_sudo"}, {"hush", "op_hit_hush"}, {"lux", "op_hit_lux"}, {"magpie", "op_hit_magpie"}, {"volty", "op_hit_volty"},
      {"halo", "op_hit_halo"}, {"afk", "op_hit_afk"},   {"oma", "op_hit_oma"}, {"opal", "op_hit_opal"},     {"mvp", "op_hit_mvp"},
  };
  return value;
}

/** Release cue id for an Operative figure (primary take), or null if none is registered. */
base::Null<std::string> figureAttackCue(base::Opt<base::Null<std::string>> figure) {
  if (!figure.has() || !figure->has() || (**figure).empty()) return base::none;
  return FIGURE_ATTACK_CUE().get(**figure);
}

/** All 3 round-robin release cue ids for an Operative figure. */
base::Array<std::string> figureAttackVariants(base::Opt<base::Null<std::string>> figure) {
  const auto base_ = figureAttackCue(figure);
  return base_.has() && !base_->empty() ? base::Array<std::string>{*base_, base::cat(*base_, "_2"), base::cat(*base_, "_3")}
                                        : base::Array<std::string>{};
}

/** Impact cue id for an Operative figure, or null if none is registered. */
base::Null<std::string> figureHitCue(base::Opt<base::Null<std::string>> figure) {
  if (!figure.has() || !figure->has() || (**figure).empty()) return base::none;
  return FIGURE_HIT_CUE().get(**figure);
}

static base::Map<std::string, double> figureAtkTurn() {
  static thread_local const base::Map<std::string, double> value{};
  return value;
}

static base::Array<double> DRIFT_RATES() {
  static thread_local const base::Array<double> value = {1.0, 1.024, 0.977, 1.013, 0.988, 1.028};
  return value;
}

static base::Array<double> DRIFT_TILT_DB() {
  static thread_local const base::Array<double> value = {0, 1.4, -1.4, -0.9, 1.1, -1.2};
  return value;
}

/** Sound requests for an Operative basic attack (ranged or melee), rotating 3 round-robin takes + subtle pitch/filter drift. */
base::Array<base::Ref<SoundRequest>> operativeAttackSounds(base::Opt<base::Null<std::string>> figure, bool melee, bool own,
                                                           base::Ref<OperativeAttackSoundsPos> pos) {
  const auto variants = figureAttackVariants(figure);
  const auto common = own ? base::make<SoundRequest>({.id = {}, .boost = 3, .bus = AudioBus::protected_, .tier = MixTier::own, .panScale = 0.25})
                          : base::make<SoundRequest>({.id = {}, .boost = 0, .tier = MixTier::crowd});
  if (variants.length() == 0) {
    return {base::make<SoundRequest>({.id = melee ? "op_attack_melee" : "op_attack_ranged",
                                      .x = pos->x,
                                      .y = pos->y,
                                      .gain = own ? 1.05 : 0.44,
                                      .boost = common->boost,
                                      .bus = common->bus,
                                      .tier = common->tier,
                                      .panScale = common->panScale})};
  }
  const auto key = **figure;
  const double turn = figureAtkTurn().get(key).orElse(0);
  figureAtkTurn().set(key, turn + 1);
  const auto cue = variants[base::mod(turn, variants.length())];
  const double rate = DRIFT_RATES()[base::mod(turn, DRIFT_RATES().length())];
  const double filterTiltDb = DRIFT_TILT_DB()[base::mod(turn, DRIFT_TILT_DB().length())];
  if (melee) {
    return {base::make<SoundRequest>({.id = cue,
                                      .x = pos->x,
                                      .y = pos->y,
                                      .gain = own ? 1.06 : 0.42,
                                      .boost = common->boost,
                                      .bus = common->bus,
                                      .rate = rate,
                                      .filterTiltDb = filterTiltDb,
                                      .tier = common->tier,
                                      .panScale = common->panScale}),
            base::make<SoundRequest>({.id = "op_attack_melee",
                                      .x = pos->x,
                                      .y = pos->y,
                                      .gain = own ? 0.28 : 0.18,
                                      .boost = common->boost,
                                      .bus = common->bus,
                                      .rate = rate,
                                      .tier = common->tier,
                                      .panScale = common->panScale})};
  }
  return {base::make<SoundRequest>({.id = cue,
                                    .x = pos->x,
                                    .y = pos->y,
                                    .gain = own ? 1.08 : 0.44,
                                    .boost = common->boost,
                                    .bus = common->bus,
                                    .rate = rate,
                                    .filterTiltDb = filterTiltDb,
                                    .tier = common->tier,
                                    .panScale = common->panScale})};
}

base::Array<base::Ref<SoundRequest>> rivalAttackSounds(base::Opt<base::Null<std::string>> figure, bool melee, bool atSelf,
                                                       base::Ref<OperativeAttackSoundsPos> pos) {
  const double below = dbToGain(atSelf ? -5.0 : -1.0);
  const base::Array<base::Ref<SoundRequest>> out{};
  for (const auto& own : operativeAttackSounds(figure, melee, true, pos)) {
    out.push(base::make<SoundRequest>({.id = own->id,
                                       .x = own->x,
                                       .y = own->y,
                                       .gain = own->gain.orElse(1) * below,
                                       .boost = 0,
                                       .bus = atSelf ? AudioBus::protected_ : AudioBus::sfx,
                                       .rate = own->rate,
                                       .filterTiltDb = own->filterTiltDb,
                                       .tier = atSelf ? base::Opt<MixTier>{} : MixTier::crowd}));
  }
  return out;
}

static base::Array<std::string> METAL() {
  static thread_local const base::Array<std::string> value = {"drone_hit_metal_01", "drone_hit_metal_02", "drone_hit_metal_03"};
  return value;
}

static base::Array<std::string> INC_LIGHT() {
  static thread_local const base::Array<std::string> value = {"incoming_damage_light_1", "incoming_damage_light_2", "incoming_damage_light_3",
                                                              "incoming_damage_light_4"};
  return value;
}

static base::Array<std::string> INC_MED() {
  static thread_local const base::Array<std::string> value = {"incoming_damage", "incoming_damage_2", "incoming_damage_3", "incoming_damage_4"};
  return value;
}

static base::Array<std::string> INC_LOW() {
  static thread_local const base::Array<std::string> value = {"incoming_damage_low", "incoming_damage_low_2", "incoming_damage_low_3"};
  return value;
}

static base::Array<double> INC_DRIFT() {
  static thread_local const base::Array<double> value = {1.0, 1.024, 0.978, 1.012};
  return value;
}

static base::Array<double> INC_TILT() {
  static thread_local const base::Array<double> value = {0, 1.1, -1.2, -0.7};
  return value;
}

static base::Cell<double> metalTurn() {
  static thread_local const base::Cell<double> value(0);
  return value;
}

static base::Cell<double> incLightTurn() {
  static thread_local const base::Cell<double> value(0);
  return value;
}

static base::Cell<double> incMedTurn() {
  static thread_local const base::Cell<double> value(0);
  return value;
}

static base::Cell<double> incLowTurn() {
  static thread_local const base::Cell<double> value(0);
  return value;
}

static base::Ref<OperativeAttackSoundsPos> at(base::Null<base::Ref<UnitInfo>> u) {
  return u ? base::make<OperativeAttackSoundsPos>({.x = u->x, .y = u->y}) : base::make<OperativeAttackSoundsPos>({});
}

static base::Null<std::string> attackSound(base::Ref<UnitInfo> u, bool melee) {
  if (u->kind == UnitInfoKind::drone && u->subtype == "wrecker") return "wrecker_swing";
  if (u->kind == UnitInfoKind::drone)
    return u->subtype == "ranged" ? "drone_ranged_shot" : u->subtype == "siege" ? "drone_siege_mortar_fire" : "drone_melee_attack";
  if (u->kind == UnitInfoKind::structure) return u->subtype == "gate" ? "gate_volley" : "node_shot";
  if (u->kind == UnitInfoKind::operative) return melee ? "op_attack_melee" : "op_attack_ranged";
  if (u->kind == UnitInfoKind::neutral) {
    if (u->subtype == "hounds") return "hound_bite";
    if (u->subtype == "discs") return "swarm_attack";
    if (u->subtype == "vendor") return "vendor_snap";
    if (u->subtype == "wrecker") return "wrecker_swing";
    if (u->subtype == "strays") return "drone_melee_attack";
    return base::none;
  }
  return base::none;
}

static base::Null<std::string> deathSound(base::Ref<UnitInfo> u, base::Opt<std::string> myTeam) {
  if (u->kind == UnitInfoKind::drone && u->subtype == "wrecker") return "wrecker_collapse";
  if (u->kind == UnitInfoKind::drone)
    return u->subtype == "ranged" ? "drone_ranged_death" : u->subtype == "siege" ? "drone_siege_death" : "drone_melee_death";
  if (u->kind == UnitInfoKind::sensor) return "swarm_death";
  if (u->kind == UnitInfoKind::operative) return myTeam.has() && !myTeam->empty() && u->team == myTeam ? "op_death_ally" : "op_death_enemy";
  if (u->kind == UnitInfoKind::neutral) {
    if (u->subtype == "hounds") return "hound_death";
    if (u->subtype == "discs") return "swarm_death";
    if (u->subtype == "vendor") return "vendor_can_drop";
    if (u->subtype == "wrecker") return "wrecker_collapse";
    if (u->subtype == "strays") return "drone_melee_death";
    return base::none;
  }
  return base::none;
}

static std::string lookSound(std::string look, LookSoundWhat what) {
  const std::string type = look == "kinetic" || look == "override" ? look : "tech";
  return base::cat(type, "_", base::str(what));
}

/** Extracts shield/heal flags from compiled Program blocks (protocol 7 `def.*` plus legacy `st.*`). */
base::Ref<DefensiveFlagsOfResult> defensiveFlagsOf(base::Array<base::Ref<DefensiveFlagsOfNodes>> nodes) {
  bool hasShield = false;
  bool hasHeal = false;
  for (const auto& n : nodes) {
    if (n->block == "def.shield" || n->block == "def.spell_shield" || n->block == "st.shield")
      hasShield = true;
    else if (n->block == "def.heal" || n->block == "st.heal")
      hasHeal = true;
  }
  return base::make<DefensiveFlagsOfResult>({.hasShield = hasShield, .hasHeal = hasHeal});
}

/** Picks the best Program cast signature from shape + ally/enemy + defensive blocks, falling back to damage look. */
std::string castSoundOf(base::Null<base::Ref<CastMeta>> meta, std::string fallbackLook) {
  if (!meta) return lookSound(fallbackLook, LookSoundWhat::cast);
  switch (meta->shape) {
    case CastMetaShape::move:
      return meta->blink.orElse(false) ? "prog_move_blink" : "prog_move_dash";
    case CastMetaShape::line:
      return meta->ally ? "prog_line_ally" : "prog_line_enemy";
    case CastMetaShape::cone:
      return meta->ally ? "prog_cone_ally" : "prog_cone_enemy";
    case CastMetaShape::nova:
      return meta->ally ? "prog_nova_ally" : "prog_nova_enemy";
    case CastMetaShape::target:
      return meta->ally ? "prog_target_ally" : "prog_target_enemy";
    case CastMetaShape::self:
      if (meta->hasShield.orElse(false)) return "shield_up";
      if (meta->hasHeal.orElse(false)) return "heal_pulse";
      return lookSound(meta->look, LookSoundWhat::cast);
    case CastMetaShape::circle:
    default:
      return lookSound(meta->look, LookSoundWhat::cast);
  }
}

/** The sounds one view event makes at render time. */
base::Array<base::Ref<SoundRequest>> eventSounds(SoundEvent ev, base::Ref<EventContext> ctx) {
  switch (CL_GET(ev, type)) {
    case SoundEventTag::attack: {
      const auto evAttack = ev.as<SoundEventAttack>();
      const auto a = ctx->unit(evAttack->attacker);
      if (!a) return {};
      const auto own = evAttack->attacker == ctx->selfId;
      const auto melee = ctx->isMelee ? (*ctx->isMelee)(evAttack->attacker, evAttack->target) : false;
      if (a->kind == UnitInfoKind::operative) {
        return operativeAttackSounds((ctx->figureOf ? (*ctx->figureOf)(evAttack->attacker) : base::Null<std::string>{}), melee, own, at(a));
      }
      const auto id = attackSound(*a, melee);
      if (!id.has() || id->empty()) return {};
      const auto tier = a->kind == UnitInfoKind::drone && a->subtype != "wrecker" ? MixTier::ambient : MixTier::crowd;
      return base::Array<base::Ref<SoundRequest>>{[&] {
        const auto pos = at(a);
        return base::make<SoundRequest>({.id = *id,
                                         .x = pos->x,
                                         .y = pos->y,
                                         .gain = own                        ? 1.05
                                                 : tier == MixTier::ambient ? 0.72
                                                                            : 0.92,
                                         .boost = own ? 3 : 0,
                                         .tier = tier});
      }()};
    }
    case SoundEventTag::damage: {
      const auto evDamage = ev.as<SoundEventDamage>();
      if (evDamage->sourceKind == "dot" || evDamage->sourceKind == "world") return {};
      const auto absorbed = evDamage->absorbed.orElse(0);
      const auto total = evDamage->amount + absorbed;
      if (total < 0.5) return {};
      const auto t = ctx->unit(evDamage->target);
      if (!t) return {};
      const auto a = ctx->unit(evDamage->attacker);
      const auto prio = hitPriority(ctx->selfId, evDamage->attacker, evDamage->target,
                                    t->kind == UnitInfoKind::operative || (a && a->kind == UnitInfoKind::operative));
      const auto maxHp = t->maxIntegrity.orElse(0);
      const auto scale = maxHp > 0 ? hitScale(total, maxHp, prio, false) : base::Null<base::Ref<HitScaleResult>>{};
      const auto fraction = maxHp > 0 ? base::min(1, total / maxHp) : 0;
      const auto heavy = (scale && scale->heavy) || (maxHp == 0 && total >= 160);
      const auto light = maxHp > 0 && fraction < 0.08;
      const auto rate = heavy ? 0.93 : light ? 1.06 : 1.0;
      const auto sizeGain = maxHp > 0 ? 0.84 + 0.34 * base::min(1, fraction / 0.20) : 1.0;
      const auto targetKey = base::cat("hit:", evDamage->target);
      const auto shieldAbsorbed = absorbed > 0 && absorbed >= evDamage->amount;

      // 1) Incoming damage to the local player (danger): scaled by share of maxIntegrity, varied, rate-limited, and duckable under speech/interrupts.
      if (prio == HitPriority::danger) {
        const base::Array<base::Ref<SoundRequest>> reqs = {};
        const auto effFrac = maxHp > 0 ? fraction : base::min(1, total / 600);
        const auto isPoke = !(evDamage->program.has() && evDamage->program->has() && !(**evDamage->program).empty()) && !heavy && effFrac < 0.055 &&
                            ((!a || a->kind != UnitInfoKind::operative) || effFrac < 0.04);
        const auto lowHealth = (ctx->selfIntegrityRatio.orElse(1)) < 0.40;
        const auto postRatio =
            maxHp > 0 && t->integrity.has() ? base::max(0, (*t->integrity - evDamage->amount) / maxHp) : (ctx->selfIntegrityRatio.orElse(1));
        const auto criticalHealth = (ctx->selfIntegrityRatio.orElse(1)) < 0.30 || postRatio < 0.30;

        if (shieldAbsorbed) {
          const ImpactDuck duck = (evDamage->program.has() && evDamage->program->has() && !(**evDamage->program).empty())
                                      ? ImpactDuck::incomingSkillshot
                                  : isPoke ? ImpactDuck::none
                                           : ImpactDuck::personal;
          reqs.push([&] {
            const auto pos = at(t);
            return base::make<SoundRequest>({.id = "shield_hit",
                                             .x = pos->x,
                                             .y = pos->y,
                                             .gain = isPoke ? 0.65 : 1.02,
                                             .boost = isPoke ? 1 : 4,
                                             .bus = AudioBus::protected_,
                                             .incoming = true,
                                             .tier = MixTier::own,
                                             .panScale = 0,
                                             .duck = duck});
          }());
        } else if (isPoke) {
          const double turn = incLightTurn().get();
          incLightTurn().set(turn + 1);
          const auto lightGain = 0.58 + 0.34 * base::min(1, effFrac / 0.055);
          reqs.push([&] {
            const auto pos = at(t);
            return base::make<SoundRequest>({.id = INC_LIGHT()[base::mod(turn, INC_LIGHT().length())],
                                             .x = pos->x,
                                             .y = pos->y,
                                             .gain = lightGain,
                                             .boost = 0,
                                             .bus = AudioBus::protected_,
                                             .incoming = true,
                                             .rate = INC_DRIFT()[base::mod(turn, INC_DRIFT().length())],
                                             .filterTiltDb = INC_TILT()[base::mod(turn, INC_TILT().length())],
                                             .tier = MixTier::own,
                                             .panScale = 0,
                                             .duck = ImpactDuck::none});
          }());
        } else {
          const ImpactDuck duck = (evDamage->program.has() && evDamage->program->has() && !(**evDamage->program).empty())
                                      ? ImpactDuck::incomingSkillshot
                                  : heavy || lowHealth ? ImpactDuck::heavy
                                                       : ImpactDuck::personal;
          const auto scaleFrac = base::max(0, base::min(1, (effFrac - 0.055) / 0.145));
          const auto incGain = 0.86 + 0.32 * scaleFrac;
          const auto counter = lowHealth ? incLowTurn() : incMedTurn();
          const double turn = counter.get();
          counter.set(turn + 1);
          const auto id = lowHealth ? INC_LOW()[base::mod(turn, INC_LOW().length())] : INC_MED()[base::mod(turn, INC_MED().length())];
          const auto baseRate = heavy ? 0.93 : 1.0;
          reqs.push([&] {
            const auto pos = at(t);
            return base::make<SoundRequest>({.id = id,
                                             .x = pos->x,
                                             .y = pos->y,
                                             .gain = incGain,
                                             .boost = 5,
                                             .bus = AudioBus::protected_,
                                             .incoming = true,
                                             .rate = baseRate * INC_DRIFT()[base::mod(turn, INC_DRIFT().length())],
                                             .filterTiltDb = INC_TILT()[base::mod(turn, INC_TILT().length())],
                                             .tier = MixTier::own,
                                             .panScale = 0,
                                             .duck = duck});
          }());
          if (criticalHealth) {
            reqs.push([&] {
              const auto pos = at(t);
              return base::make<SoundRequest>({.id = "incoming_distress",
                                               .x = pos->x,
                                               .y = pos->y,
                                               .gain = 0.92,
                                               .boost = 4,
                                               .bus = AudioBus::protected_,
                                               .incoming = true,
                                               .tier = MixTier::own,
                                               .panScale = 0});
            }());
          }
        }
        if ((evDamage->program.has() && evDamage->program->has() && !(**evDamage->program).empty())) {
          reqs.push([&] {
            const auto pos = at(t);
            return base::make<SoundRequest>({.id = lookSound(evDamage->damageType, LookSoundWhat::hit),
                                             .x = pos->x,
                                             .y = pos->y,
                                             .gain = heavy ? 1.02 : 0.88,
                                             .boost = 4,
                                             .bus = AudioBus::protected_,
                                             .incoming = true,
                                             .rate = rate,
                                             .tier = MixTier::own,
                                             .panScale = 0.18,
                                             .duck = ImpactDuck::incomingSkillshot});
          }());
        } else if (((a && a->kind == UnitInfoKind::neutral) || (a && a->kind == UnitInfoKind::drone)) && a->subtype == "wrecker") {
          reqs.push([&] {
            const auto pos = at(t);
            return base::make<SoundRequest>(
                {.id = "wrecker_impact", .x = pos->x, .y = pos->y, .gain = 0.92, .boost = 3, .tier = MixTier::own, .panScale = 0.25});
          }());
        } else if (heavy && !shieldAbsorbed) {
          reqs.push([&] {
            const auto pos = at(t);
            return base::make<SoundRequest>(
                {.id = "heavy_hit_impact", .x = pos->x, .y = pos->y, .gain = 0.76, .boost = 3, .rate = 0.94, .tier = MixTier::own, .panScale = 0});
          }());
        }
        return reqs;
      }

      // 2) Local player landing a hit (personal): warm centered confirmation + foregrounded figure/program contact material.
      if (prio == HitPriority::personal) {
        const base::Array<base::Ref<SoundRequest>> reqs = {};
        const ImpactDuck duck = (evDamage->program.has() && evDamage->program->has() && !(**evDamage->program).empty()) ? ImpactDuck::program
                                : heavy                                                                                 ? ImpactDuck::heavy
                                                                                                                        : ImpactDuck::personal;
        reqs.push([&] {
          const auto pos = at(t);
          return base::make<SoundRequest>({.id = heavy ? "own_hit_heavy" : "own_hit_confirm",
                                           .x = pos->x,
                                           .y = pos->y,
                                           .gain = heavy ? base::min(1.16, 0.96 * sizeGain) : base::min(0.92, 0.78 * sizeGain),
                                           .boost = 4,
                                           .bus = AudioBus::protected_,
                                           .rate = rate,
                                           .tier = MixTier::own,
                                           .panScale = 0.18,
                                           .duck = duck});
        }());
        if (shieldAbsorbed) {
          reqs.push([&] {
            const auto pos = at(t);
            return base::make<SoundRequest>({.id = "shield_hit",
                                             .x = pos->x,
                                             .y = pos->y,
                                             .gain = 0.90,
                                             .boost = 3,
                                             .targetKey = targetKey,
                                             .bus = AudioBus::protected_,
                                             .tier = MixTier::own,
                                             .panScale = 0.24});
          }());
          return reqs;
        }
        if ((evDamage->program.has() && evDamage->program->has() && !(**evDamage->program).empty())) {
          reqs.push([&] {
            const auto pos = at(t);
            return base::make<SoundRequest>({.id = lookSound(evDamage->damageType, LookSoundWhat::hit),
                                             .x = pos->x,
                                             .y = pos->y,
                                             .gain = heavy ? 1.08 : 0.92,
                                             .boost = 3,
                                             .targetKey = targetKey,
                                             .bus = AudioBus::protected_,
                                             .rate = rate,
                                             .tier = MixTier::own,
                                             .panScale = 0.26,
                                             .duck = ImpactDuck::program});
          }());
          return reqs;
        }
        if (t->kind == UnitInfoKind::structure) {
          reqs.push([&] {
            const auto pos = at(t);
            return base::make<SoundRequest>({.id = "structure_hit",
                                             .x = pos->x,
                                             .y = pos->y,
                                             .gain = 0.90,
                                             .boost = 2,
                                             .targetKey = targetKey,
                                             .bus = AudioBus::protected_,
                                             .rate = rate,
                                             .tier = MixTier::own,
                                             .panScale = 0.28});
          }());
          return reqs;
        }
        const auto figHit = figureHitCue((ctx->figureOf ? (*ctx->figureOf)(evDamage->attacker) : base::Null<std::string>{}));
        if (figHit.has() && !figHit->empty()) {
          // Route figure contact impact to protected bus (10 ms behind tight confirm tick) so each Operative's material rings on contact!
          reqs.push([&] {
            const auto pos = at(t);
            return base::make<SoundRequest>({.id = *figHit,
                                             .x = pos->x,
                                             .y = pos->y,
                                             .gain = t->kind == UnitInfoKind::operative ? 1.10 : 0.86,
                                             .boost = 4,
                                             .targetKey = targetKey,
                                             .bus = AudioBus::protected_,
                                             .delay = 0.010,
                                             .rate = rate,
                                             .tier = MixTier::own,
                                             .panScale = 0.24});
          }());
          return reqs;
        }
        if (t->kind == UnitInfoKind::drone || t->kind == UnitInfoKind::neutral || t->kind == UnitInfoKind::sensor) {
          const double turn = metalTurn().get();
          metalTurn().set(turn + 1);
          const auto id = METAL()[base::mod(turn, METAL().length())];
          reqs.push([&] {
            const auto pos = at(t);
            return base::make<SoundRequest>({.id = id,
                                             .x = pos->x,
                                             .y = pos->y,
                                             .gain = 0.68,
                                             .boost = 2,
                                             .targetKey = targetKey,
                                             .rate = rate,
                                             .tier = MixTier::own,
                                             .panScale = 0.30});
          }());
          return reqs;
        }
        return reqs;
      }

      // 3) Observed Operative combat (other players): recedes cleanly behind local player via crowd filter & lower gain.
      if (prio == HitPriority::observed) {
        if (shieldAbsorbed)
          return base::Array<base::Ref<SoundRequest>>{[&] {
            const auto pos = at(t);
            return base::make<SoundRequest>(
                {.id = "shield_hit", .x = pos->x, .y = pos->y, .gain = 0.56, .targetKey = targetKey, .tier = MixTier::crowd});
          }()};
        if ((evDamage->program.has() && evDamage->program->has() && !(**evDamage->program).empty())) {
          return base::Array<base::Ref<SoundRequest>>{[&] {
            const auto pos = at(t);
            return base::make<SoundRequest>({.id = lookSound(evDamage->damageType, LookSoundWhat::hit),
                                             .x = pos->x,
                                             .y = pos->y,
                                             .gain = heavy ? 0.82 : 0.60,
                                             .boost = heavy ? 1 : 0,
                                             .targetKey = targetKey,
                                             .rate = rate,
                                             .tier = MixTier::crowd,
                                             .duck = heavy ? ImpactDuck::heavy : ImpactDuck::none});
          }()};
        }
        if ((a && a->kind == UnitInfoKind::drone) && a->subtype == "siege")
          return base::Array<base::Ref<SoundRequest>>{[&] {
            const auto pos = at(t);
            return base::make<SoundRequest>(
                {.id = "drone_siege_mortar_impact", .x = pos->x, .y = pos->y, .gain = 0.62, .targetKey = targetKey, .tier = MixTier::crowd});
          }()};
        if (((a && a->kind == UnitInfoKind::neutral) || (a && a->kind == UnitInfoKind::drone)) && a->subtype == "wrecker")
          return base::Array<base::Ref<SoundRequest>>{[&] {
            const auto pos = at(t);
            return base::make<SoundRequest>(
                {.id = "wrecker_impact", .x = pos->x, .y = pos->y, .gain = 0.82, .targetKey = targetKey, .tier = MixTier::crowd});
          }()};
        const base::Array<base::Ref<SoundRequest>> reqs = {};
        if (t->kind == UnitInfoKind::structure) {
          reqs.push([&] {
            const auto pos = at(t);
            return base::make<SoundRequest>(
                {.id = "structure_hit", .x = pos->x, .y = pos->y, .gain = 0.54, .targetKey = targetKey, .rate = rate, .tier = MixTier::crowd});
          }());
        } else if (t->kind == UnitInfoKind::operative) {
          const auto figHit = (a && a->kind == UnitInfoKind::operative)
                                  ? figureHitCue((ctx->figureOf ? (*ctx->figureOf)(evDamage->attacker) : base::Null<std::string>{}))
                                  : base::Null<std::string>{};
          reqs.push([&] {
            const auto pos = at(t);
            return base::make<SoundRequest>({.id = figHit.orElse("op_hit"),
                                             .x = pos->x,
                                             .y = pos->y,
                                             .gain = base::min(0.54, 0.40 * sizeGain),
                                             .targetKey = targetKey,
                                             .rate = rate,
                                             .tier = MixTier::crowd});
          }());
        } else {
          const double turn = metalTurn().get();
          metalTurn().set(turn + 1);
          const auto id = METAL()[base::mod(turn, METAL().length())];
          reqs.push([&] {
            const auto pos = at(t);
            return base::make<SoundRequest>({.id = id, .x = pos->x, .y = pos->y, .gain = 0.42, .targetKey = targetKey, .tier = MixTier::ambient});
          }());
        }
        if (heavy)
          reqs.push([&] {
            const auto pos = at(t);
            return base::make<SoundRequest>(
                {.id = "heavy_hit_impact", .x = pos->x, .y = pos->y, .gain = 0.62, .boost = 1, .rate = 0.94, .tier = MixTier::crowd});
          }());
        return reqs;
      }

      // 4) Ambient non-Operative wave combat: heavily recessed so minion noise never blurs team fights.
      if (shieldAbsorbed)
        return base::Array<base::Ref<SoundRequest>>{[&] {
          const auto pos = at(t);
          return base::make<SoundRequest>(
              {.id = "shield_hit", .x = pos->x, .y = pos->y, .gain = 0.42, .targetKey = targetKey, .tier = MixTier::ambient});
        }()};
      if ((evDamage->program.has() && evDamage->program->has() && !(**evDamage->program).empty()))
        return base::Array<base::Ref<SoundRequest>>{[&] {
          const auto pos = at(t);
          return base::make<SoundRequest>({.id = lookSound(evDamage->damageType, LookSoundWhat::hit),
                                           .x = pos->x,
                                           .y = pos->y,
                                           .gain = 0.48,
                                           .targetKey = targetKey,
                                           .rate = rate,
                                           .tier = MixTier::ambient});
        }()};
      if ((a && a->kind == UnitInfoKind::drone) && a->subtype == "siege")
        return base::Array<base::Ref<SoundRequest>>{[&] {
          const auto pos = at(t);
          return base::make<SoundRequest>(
              {.id = "drone_siege_mortar_impact", .x = pos->x, .y = pos->y, .gain = 0.54, .targetKey = targetKey, .tier = MixTier::ambient});
        }()};
      if (((a && a->kind == UnitInfoKind::neutral) || (a && a->kind == UnitInfoKind::drone)) && a->subtype == "wrecker")
        return base::Array<base::Ref<SoundRequest>>{[&] {
          const auto pos = at(t);
          return base::make<SoundRequest>(
              {.id = "wrecker_impact", .x = pos->x, .y = pos->y, .gain = 0.78, .targetKey = targetKey, .tier = MixTier::crowd});
        }()};
      if (t->kind == UnitInfoKind::structure)
        return base::Array<base::Ref<SoundRequest>>{[&] {
          const auto pos = at(t);
          return base::make<SoundRequest>(
              {.id = "structure_hit", .x = pos->x, .y = pos->y, .gain = 0.46, .targetKey = targetKey, .tier = MixTier::ambient});
        }()};
      if (t->kind == UnitInfoKind::drone || t->kind == UnitInfoKind::neutral || t->kind == UnitInfoKind::sensor) {
        const double turn = metalTurn().get();
        metalTurn().set(turn + 1);
        const auto id = METAL()[base::mod(turn, METAL().length())];
        return base::Array<base::Ref<SoundRequest>>{[&] {
          const auto pos = at(t);
          return base::make<SoundRequest>({.id = id, .x = pos->x, .y = pos->y, .gain = 0.40, .targetKey = targetKey, .tier = MixTier::ambient});
        }()};
      }
      return {};
    }
    case SoundEventTag::death: {
      const auto evDeath = ev.as<SoundEventDeath>();
      const auto u = ctx->unit(evDeath->entity);
      const auto id = u ? deathSound(*u, ctx->myTeam) : base::Null<std::string>{};
      const auto tier = u && u->kind == UnitInfoKind::drone && u->subtype != "wrecker" ? MixTier::ambient : MixTier::own;
      return u && id.has() && !id->empty() ? base::Array<base::Ref<SoundRequest>>{[&] {
        const auto pos = at(u);
        return base::make<SoundRequest>({.id = *id, .x = pos->x, .y = pos->y, .boost = evDeath->entity == ctx->selfId ? 3 : 0, .tier = tier});
      }()}
                                           : base::Array<base::Ref<SoundRequest>>{};
    }
    case SoundEventTag::heal: {
      const auto evHeal = ev.as<SoundEventHeal>();
      if (evHeal->amount < 45) return {};
      const auto u = ctx->unit(evHeal->target);
      if (!u) return {};
      const auto own = evHeal->target == ctx->selfId;
      return base::Array<base::Ref<SoundRequest>>{[&] {
        const auto pos = own ? base::make<OperativeAttackSoundsPos>({}) : at(u);
        return base::make<SoundRequest>({.id = "heal_pulse",
                                         .x = pos->x,
                                         .y = pos->y,
                                         .gain = own ? 0.9 : 0.52,
                                         .boost = own ? 2 : 0,
                                         .tier = own ? MixTier::own : MixTier::crowd});
      }()};
    }
    case SoundEventTag::lastHit: {
      const auto evLastHit = ev.as<SoundEventLastHit>();
      return base::Array<base::Ref<SoundRequest>>{base::make<SoundRequest>({.id = evLastHit->denied ? "confirm_deny" : "confirm_lasthit"})};
    }
    case SoundEventTag::cast: {
      const auto evCast = ev.as<SoundEventCast>();
      const auto u = ctx->unit(evCast->caster);
      if (!u) return {};
      const auto meta = ctx->castMeta ? (*ctx->castMeta)(evCast->caster, evCast->program) : base::Null<base::Ref<CastMeta>>{};
      // Uplink / recall Programs are driven by the dedicated rising channel loop, break, depart, and arrive cues.
      if (meta && meta->recall.orElse(false)) return {};
      const auto id = castSoundOf(meta, ctx->look(evCast->caster, evCast->program));
      const auto own = evCast->caster == ctx->selfId;
      const auto hostile = (meta && !meta->ally);
      const base::Array<base::Ref<SoundRequest>> reqs = base::Array<base::Ref<SoundRequest>>{[&] {
        const auto pos = at(u);
        return base::make<SoundRequest>({.id = id,
                                         .x = pos->x,
                                         .y = pos->y,
                                         .gain = own       ? 1.08
                                                 : hostile ? 0.98
                                                           : 0.64,
                                         .boost = own       ? 4
                                                  : hostile ? 3
                                                            : 0,
                                         .bus = own || (hostile && meta && meta->shape == CastMetaShape::line) ? AudioBus::protected_ : AudioBus::sfx,
                                         .ownCast = own,
                                         .tier = own || hostile ? MixTier::own : MixTier::crowd,
                                         .panScale = own ? 0.25 : 1,
                                         .duck = own       ? ImpactDuck::program
                                                 : hostile ? ImpactDuck::program
                                                           : ImpactDuck::none});
      }()};
      const auto figCue = u->kind == UnitInfoKind::operative
                              ? figureAttackCue((ctx->figureOf ? (*ctx->figureOf)(evCast->caster) : base::Null<std::string>{}))
                              : base::Null<std::string>{};
      if (figCue.has() && !figCue->empty() && own)
        reqs.push([&] {
          const auto pos = at(u);
          return base::make<SoundRequest>(
              {.id = *figCue, .x = pos->x, .y = pos->y, .gain = 0.24, .boost = 1, .ownCast = true, .tier = MixTier::own, .panScale = 0.25});
        }());
      return reqs;
    }
    case SoundEventTag::pickup: {
      const auto evPickup = ev.as<SoundEventPickup>();
      const auto u = ctx->unit(evPickup->entity);
      const auto buff = base::toLowerCase(evPickup->buff);
      const auto id = buff == "escort" || buff == "bite" || buff == "overclock" ? base::cat("buff_", buff, "_pickup") : base::Null<std::string>{};
      return id.has() && !id->empty() ? base::Array<base::Ref<SoundRequest>>{[&] {
        const auto pos = at(u);
        return base::make<SoundRequest>({.id = *id, .x = pos->x, .y = pos->y});
      }()}
                                      : base::Array<base::Ref<SoundRequest>>{};
    }
    case SoundEventTag::purchase:
      return base::Array<base::Ref<SoundRequest>>{base::make<SoundRequest>({.id = "ui_purchase"})};
    case SoundEventTag::structure: {
      const auto evStructure = ev.as<SoundEventStructure>();
      const auto s = ctx->unit(evStructure->structure);
      if (!s) return {};
      if (evStructure->change == "restored")
        return base::Array<base::Ref<SoundRequest>>{[&] {
          const auto pos = at(s);
          return base::make<SoundRequest>({.id = "gate_online", .x = pos->x, .y = pos->y});
        }()};
      if (s->subtype == "core")
        return base::Array<base::Ref<SoundRequest>>{[&] {
          const auto pos = at(s);
          return base::make<SoundRequest>({.id = "core_destroyed", .x = pos->x, .y = pos->y, .gain = 1});
        }()};
      if (s->subtype == "gate")
        return base::Array<base::Ref<SoundRequest>>{[&] {
          const auto pos = at(s);
          return base::make<SoundRequest>({.id = "gate_destroyed", .x = pos->x, .y = pos->y});
        }()};
      return base::Array<base::Ref<SoundRequest>>{[&] {
        const auto pos = at(s);
        return base::make<SoundRequest>({.id = "node_destroyed", .x = pos->x, .y = pos->y});
      }()};
    }
  }
  return {};
}

/** The sound of a zone appearing or a telegraph landing, by the Program's look. */
std::string areaSound(std::string look) {
  return lookSound(look, LookSoundWhat::area);
}

}  // namespace cl::client
