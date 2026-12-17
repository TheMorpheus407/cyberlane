// TIER1_SFX, TIER1_ANN of packages/client/src/audio/matchBridge.ts: the part of that file that is plain logic,
// lifted out for the port by port/client/lift.ts (port/client/decisions.tsv). Generated; the browser client does not import it.

#include "client/audio/matchBridge.h"
#include "client/audio/announcerModel.h"

namespace cl::client {

[[maybe_unused]] static base::Array<std::string> TIER1_SFX();
[[maybe_unused]] static base::Array<AnnouncerEvent> TIER1_ANN();

static base::Array<std::string> TIER1_SFX() {
  static thread_local const base::Array<std::string> value = {
      "match_start_horn",
      "ui_purchase",
      "ui_quote",
      "ui_insufficient",
      "ui_ping",
      "confirm_lasthit",
      "confirm_deny",
      "confirm_kill",
      "confirm_assist",
      "op_attack_ranged",
      "op_attack_melee",
      "own_hit_confirm",
      "own_hit_heavy",
      "heavy_hit_impact",
      "incoming_damage_light_1",
      "incoming_damage_light_2",
      "incoming_damage_light_3",
      "incoming_damage_light_4",
      "incoming_damage",
      "incoming_damage_2",
      "incoming_damage_3",
      "incoming_damage_4",
      "incoming_damage_low",
      "incoming_damage_low_2",
      "incoming_damage_low_3",
      "incoming_distress",
      "op_hit",
      "structure_hit",
      "shield_hit",
      "shield_up",
      "heal_pulse",
      "op_death_enemy",
      "op_death_ally",
      "op_respawn",
      "low_health_pulse",
      "structure_target_warning",
      "core_alarm",
      "wrecker_collapse",
      "wrecker_ground_impact",
      "wrecker_despawn",
      "prog_cc_hit",
      "prog_circle_warn",
      "prog_line_ally",
      "prog_line_enemy",
      "prog_cone_ally",
      "prog_cone_enemy",
      "prog_nova_ally",
      "prog_nova_enemy",
      "prog_target_ally",
      "prog_target_enemy",
      "prog_move_dash",
      "prog_move_blink",
      "uplink_channel_loop",
      "uplink_break",
      "uplink_depart",
      "uplink_arrive",
      "tech_cast",
      "tech_hit",
      "kinetic_cast",
      "kinetic_hit",
      "override_cast",
      "override_hit",
  };
  return value;
}

static base::Array<AnnouncerEvent> TIER1_ANN() {
  static thread_local const base::Array<AnnouncerEvent> value = {
      AnnouncerEvent::match_start,
      AnnouncerEvent::first_wave,
      AnnouncerEvent::kill_you,
      AnnouncerEvent::kill_ally,
      AnnouncerEvent::death_you,
      AnnouncerEvent::death_ally,
      AnnouncerEvent::multi2_own,
      AnnouncerEvent::multi2_enemy,
      AnnouncerEvent::node_lost_own,
      AnnouncerEvent::node_destroyed_enemy,
      AnnouncerEvent::gate_down_own,
      AnnouncerEvent::gate_down_enemy,
      AnnouncerEvent::gate_restored_own,
      AnnouncerEvent::gate_restored_enemy,
      AnnouncerEvent::core_exposed_own,
      AnnouncerEvent::core_exposed_enemy,
      AnnouncerEvent::core_sealed_own,
      AnnouncerEvent::core_sealed_enemy,
      AnnouncerEvent::core_under_fire_own,
      AnnouncerEvent::core_destroyed_own,
      AnnouncerEvent::core_destroyed_enemy,
      AnnouncerEvent::lane_top,
      AnnouncerEvent::lane_bottom,
      AnnouncerEvent::relay_captured_own,
      AnnouncerEvent::relay_captured_enemy,
      AnnouncerEvent::wrecker_spawned,
      AnnouncerEvent::wrecker_taken_own,
      AnnouncerEvent::wrecker_taken_enemy,
      AnnouncerEvent::victory,
      AnnouncerEvent::defeat,
  };
  return value;
}

}  // namespace cl::client
