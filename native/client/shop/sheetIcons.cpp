// Pure icon lookup for the shop character sheet. Only icon bindings and universal fallbacks live here;
// everything else on the sheet is driven generically from @cyberlane/sim's catalogue and block registry.
#include "client/shop/sheetIcons.h"

#include "client/programs/focus.h"

namespace cl::client {

static base::Record<base::Ref<StatIconSpec>> STAT_ICONS();
static base::Record<std::string> STAT_TILES();
static base::Record<std::string> PASSIVE_TILES();
static base::Record<std::string> BLOCK_TILES();
static base::Record<std::string, ShopFamily> FAMILY_TILES();
static base::Record<std::string> FIELD_TILES();
static base::Record<std::string> SCALING_STAT_TILES();

static base::Record<base::Ref<StatIconSpec>> STAT_ICONS() {
  static thread_local const base::Record<base::Ref<StatIconSpec>> value = {
      {"weapon", base::make<StatIconSpec>({.atlas = StatIconSpecAtlas::base_, .col = 0, .row = 0})},
      {"fireRate", base::make<StatIconSpec>({.atlas = StatIconSpecAtlas::base_, .col = 1, .row = 0})},
      {"integrity", base::make<StatIconSpec>({.atlas = StatIconSpecAtlas::base_, .col = 2, .row = 0})},
      {"plating", base::make<StatIconSpec>({.atlas = StatIconSpecAtlas::base_, .col = 0, .row = 1})},
      {"firewall", base::make<StatIconSpec>({.atlas = StatIconSpecAtlas::base_, .col = 1, .row = 1})},
      {"mobility", base::make<StatIconSpec>({.atlas = StatIconSpecAtlas::base_, .col = 2, .row = 1})},
      {"compute", base::make<StatIconSpec>({.atlas = StatIconSpecAtlas::base_, .col = 0, .row = 2})},
      {"bandwidth", base::make<StatIconSpec>({.atlas = StatIconSpecAtlas::base_, .col = 1, .row = 2})},
      {"energy", base::make<StatIconSpec>({.atlas = StatIconSpecAtlas::base_, .col = 2, .row = 2})},
      {"attackRange", base::make<StatIconSpec>({.atlas = StatIconSpecAtlas::extra, .col = 0, .row = 0})},
      {"projectileSpeed", base::make<StatIconSpec>({.atlas = StatIconSpecAtlas::extra, .col = 1, .row = 0})},
      {"integrityRegen", base::make<StatIconSpec>({.atlas = StatIconSpecAtlas::extra, .col = 2, .row = 0})},
      {"vision", base::make<StatIconSpec>({.atlas = StatIconSpecAtlas::extra, .col = 0, .row = 1})},
      {"bandwidthRegen", base::make<StatIconSpec>({.atlas = StatIconSpecAtlas::extra, .col = 1, .row = 1})},
      {"energyRegen", base::make<StatIconSpec>({.atlas = StatIconSpecAtlas::extra, .col = 2, .row = 1})},
      {"chassis", base::make<StatIconSpec>({.atlas = StatIconSpecAtlas::extra, .col = 0, .row = 2})},
      {"resilience", base::make<StatIconSpec>({.atlas = StatIconSpecAtlas::extra, .col = 1, .row = 2})},
  };
  return value;
}

/** Dedicated standalone shop icon tiles for Body stats added beyond the two 3x3 atlases. */
static base::Record<std::string> STAT_TILES() {
  static thread_local const base::Record<std::string> value = {
      {"lifesteal", "shop/lifesteal"}, {"critchance", "attack/14"}, {"kineticpen", "attack/02"},
      {"techpen", "attack/15"},        {"healpower", "control/10"}, {"rechargehaste", "shop/rch_time"},
  };
  return value;
}

base::Ref<StatIconSpec> FALLBACK_STAT_ICON() {
  static thread_local const base::Ref<StatIconSpec> value = base::make<StatIconSpec>({.atlas = StatIconSpecAtlas::extra, .col = 2, .row = 2});
  return value;
}

base::Null<std::string> statIconTile(std::string statId) {
  const std::string norm = base::RegExp("[^a-z0-9]", "g").replace(base::toLowerCase(statId), "");
  return STAT_TILES().get(norm);
}

base::Ref<StatIconSpec> statIconSpec(std::string statId) {
  return STAT_ICONS().get(statId).orElse(FALLBACK_STAT_ICON());
}

base::Ref<StatIconSpec> sectionIconSpec(SectionIconSpecSection section) {
  if (section == SectionIconSpecSection::body) return base::make<StatIconSpec>({.atlas = StatIconSpecAtlas::extra, .col = 0, .row = 2});
  if (section == SectionIconSpecSection::programs) return base::make<StatIconSpec>({.atlas = StatIconSpecAtlas::base_, .col = 0, .row = 2});
  return base::make<StatIconSpec>({.atlas = StatIconSpecAtlas::extra, .col = 2, .row = 2});
}

/** Distinct icon tiles for all 18 catalogue passive Daemons so none share an icon in the sheet. */
static base::Record<std::string> PASSIVE_TILES() {
  static thread_local const base::Record<std::string> value = {
      {"splitfire", "attack/11"},      {"chargedarc", "attack/08"},       {"blastcore", "attack/14"},
      {"siphon", "control/16"},        {"sharpshot", "control/08"},       {"cryo", "control/01"},
      {"overdrive", "attack/12"},      {"breach", "attack/15"},           {"reaper", "attack/16"},
      {"barbedplate", "control/15"},   {"orbit", "utility/05"},           {"overclock", "shop/overclock"},
      {"beacon", "attack/05"},         {"blight", "shop/heal_reduction"}, {"safetynet", "shop/lifeline"},
      {"arcsurge", "shop/spellblade"}, {"signalburn", "shop/spellburn"},  {"trophy", "shop/pickup"},
  };
  return value;
}

/** Dedicated shop tiles for Wave 1-8 blocks, recharge sources, triggers, and conditions. */
static base::Record<std::string> BLOCK_TILES() {
  static thread_local const base::Record<std::string> value = {
      {"def.revive", "shop/revive"},
      {"def.rewind", "shop/rewind"},
      {"cc.time_stop", "shop/timestop"},
      {"cc.banish", "shop/banish"},
      {"frm.stance", "shop/stance"},
      {"st.steal", "shop/steal"},
      {"cd.reset", "shop/reset"},
      {"cc.taunt", "shop/taunt"},
      {"cc.fear", "shop/fear"},
      {"cc.charm", "shop/charm"},
      {"cc.blind", "shop/blind"},
      {"cc.disarm", "shop/disarm"},
      {"cc.sleep", "shop/sleep"},
      {"cc.suppress", "shop/suppress"},
      {"cc.ground", "shop/ground"},
      {"cc.tether", "shop/tether"},
      {"cc.polymorph", "shop/polymorph"},
      {"cc.break", "shop/break_passive"},
      {"def.invulnerable", "shop/invulnerable"},
      {"def.health_floor", "shop/health_floor"},
      {"def.damage_reduction", "shop/damage_reduction"},
      {"def.evasion", "shop/evasion"},
      {"st.heal_reduction", "shop/heal_reduction"},
      {"dmg.echo", "shop/echo"},
      {"hit.stick", "shop/sticky"},
      {"vis.camouflage", "shop/camouflage"},
      {"vis.disguise", "shop/disguise"},
      {"wld.decoy", "shop/decoy"},
      {"wld.smoke", "shop/smoke"},
      {"ter.brush", "shop/brush"},
      {"wld.enclosure", "shop/enclosure"},
      {"wld.clone", "shop/clone"},
      {"wld.pickup", "shop/pickup"},
      {"mob.return", "shop/snapback"},
      {"mob.swap", "shop/swap"},
      {"mob.carry_ally", "shop/carry_ally"},
      {"mob.terrain_pass", "shop/terrain_pass"},
      {"st.boost", "shop/overclock"},
      {"rch.time", "shop/rch_time"},
      {"rch.hit", "utility/14"},
      {"rch.last_hit", "attack/16"},
      {"rch.takedown", "shop/pickup"},
      {"rch.damage_taken", "control/15"},
      {"rch.distance", "utility/01"},
      {"rch.still", "shop/ground"},
      {"rch.cover", "shop/brush"},
      {"rch.catch", "attack/10"},
      {"trg.on_attack_hit", "utility/14"},
      {"trg.on_damage_taken", "control/15"},
      {"trg.periodic", "shop/rch_time"},
      {"trg.on_kill", "shop/pickup"},
      {"trg.on_death", "attack/14"},
      {"trg.on_cast", "shop/spellblade"},
      {"trg.on_program_hit", "shop/spellburn"},
      {"trg.low_health", "shop/lifeline"},
      {"trg.chance", "attack/12"},
      {"act.recast", "shop/reset"},
      {"act.stage", "shop/reset"},
      {"act.charges", "control/09"},
      {"res.cost", "utility/15"},
      {"del.delay", "shop/rch_time"},
      {"cnd.hp", "shop/health_floor"},
      {"cnd.time_in_state", "shop/rch_time"},
      {"cnd.target_status", "control/08"},
      {"cnd.facing", "attack/06"},
      {"cnd.isolation", "utility/07"},
      {"cnd.line_of_sight", "utility/07"},
      {"cnd.distance", "attack/02"},
      {"cnd.terrain", "shop/brush"},
  };
  return value;
}

static base::Record<std::string, ShopFamily> FAMILY_TILES() {
  static thread_local const base::Record<std::string, ShopFamily> value = {
      {ShopFamily::damage, "attack/01"},      {ShopFamily::control, "control/02"},       {ShopFamily::protection, "control/11"},
      {ShopFamily::mobility, "utility/04"},   {ShopFamily::vision, "utility/07"},        {ShopFamily::summons, "utility/08"},
      {ShopFamily::signature, "shop/revive"}, {ShopFamily::conditions, "shop/rch_time"}, {ShopFamily::other, PROGRAM_ICONS()->fallback},
  };
  return value;
}

static base::Record<std::string> FIELD_TILES() {
  static thread_local const base::Record<std::string> value = {
      {"range", "attack/06"},
      {"width", "attack/03"},
      {"radius", "attack/04"},
      {"angle", "attack/03"},
      {"speed", "attack/02"},
      {"max", "control/09"},
      {"seconds", "shop/rch_time"},
      {"distance", "utility/04"},
      {"count", "attack/11"},
      {"spread", "attack/05"},
      {"share", "attack/01"},
      {"jumps", "attack/08"},
      {"jumpRange", "attack/06"},
      {"proc", "utility/14"},
      {"amount.flat", "attack/01"},
      {"amount.weaponPower", "utility/14"},
      {"amount.compute", "utility/15"},
      {"amount.maxIntegrity", "control/10"},
      {"amount.plating", "control/11"},
      {"amount.firewall", "control/14"},
      {"amount.perStack", "control/09"},
      {"amount.perMetre", "attack/06"},
  };
  return value;
}

/** Strip numeric instance suffixes ("sharpshot-2" -> "sharpshot") before matching passive icon overrides. */
base::Null<std::string> passiveIconTile(std::string programId) {
  const std::string base_ = base::RegExp(R"(-\d+$)").replace(programId, "");
  const auto exact = PASSIVE_TILES().get(programId);
  return exact.has() ? exact : PASSIVE_TILES().get(base_);
}

/** Optional dedicated shop tile for any block (falls back to PROGRAM_ICONS for round16 tiles). */
std::string blockIconTile(std::string block) {
  const auto blockTile = BLOCK_TILES().get(block);
  const auto entry = PROGRAM_ICONS()->blocks.get(block);
  return blockTile.has() ? *blockTile : entry.has() ? (*entry)->tile : PROGRAM_ICONS()->fallback;
}

/** Shop-tile override for a Program (used when its primary mechanic has a dedicated shop tile). */
base::Null<std::string> programShopTile(std::string programId, base::Null<std::string> mainBlock, bool isPassive) {
  if (isPassive) {
    const auto p = passiveIconTile(programId);
    if (p.has() && !p->empty()) return p;
  }
  if (mainBlock.has() && !mainBlock->empty() && !BLOCK_TILES().get(*mainBlock).orElse("").empty()) return BLOCK_TILES()[*mainBlock];
  return base::none;
}

std::string familyIconTile(ShopFamily family) {
  const auto tile = FAMILY_TILES().get(family);
  return tile.has() ? *tile : PROGRAM_ICONS()->fallback;
}

/** Icon tiles per scaling stat suffix so any future `<param>.<stat>` scaling step gets a matching icon. */
static base::Record<std::string> SCALING_STAT_TILES() {
  static thread_local const base::Record<std::string> value = {
      {"weapon", "utility/14"},
      {"weaponpower", "utility/14"},
      {"firerate", "attack/12"},
      {"attackrange", "attack/06"},
      {"projectilespeed", "attack/02"},
      {"integrity", "control/10"},
      {"maxintegrity", "control/10"},
      {"integrityregen", "shop/lifeline"},
      {"plating", "control/11"},
      {"firewall", "control/14"},
      {"chassis", "shop/enclosure"},
      {"resilience", "shop/invulnerable"},
      {"mobility", "utility/01"},
      {"vision", "utility/07"},
      {"compute", "utility/15"},
      {"bandwidth", "shop/overclock"},
      {"bandwidthregen", "shop/rch_time"},
      {"energy", "attack/08"},
      {"energyregen", "shop/reset"},
      {"lifesteal", "shop/lifesteal"},
      {"perstack", "control/09"},
      {"permetre", "attack/06"},
  };
  return value;
}

std::string stepIconTile(std::string block, std::string field, sim::StepKind kind) {
  if (kind == sim::StepKind::blockAdd || kind == sim::StepKind::blockRemove || kind == sim::StepKind::shape || kind == sim::StepKind::activation ||
      kind == sim::StepKind::hitRule || kind == sim::StepKind::sourceAdd || kind == sim::StepKind::conditionWrap) {
    return blockIconTile(block);
  }
  if (kind == sim::StepKind::scaling) {
    const std::string suffix =
        base::RegExp("[^a-z0-9]", "g")
            .replace(base::toLowerCase(base::includes(field, ".") ? base::slice(field, base::indexOf(field, ".") + 1) : field), "");
    const auto stat = STAT_TILES().get(suffix);
    const auto scaling = SCALING_STAT_TILES().get(suffix);
    const auto fieldTile = FIELD_TILES().get(field);
    return stat.has() ? *stat : scaling.has() ? *scaling : fieldTile.has() ? *fieldTile : PROGRAM_ICONS()->fallback;
  }
  if (field == "amount.flat") {
    const auto dedicated = BLOCK_TILES().get(block);
    const auto entry = PROGRAM_ICONS()->blocks.get(block);
    return dedicated.has() ? *dedicated : entry.has() ? (*entry)->tile : "attack/01";
  }
  const auto fieldTile = FIELD_TILES().get(field);
  const auto blockTile = BLOCK_TILES().get(block);
  const auto entry = PROGRAM_ICONS()->blocks.get(block);
  return fieldTile.has() ? *fieldTile : blockTile.has() ? *blockTile : entry.has() ? (*entry)->tile : PROGRAM_ICONS()->fallback;
}

}  // namespace cl::client
