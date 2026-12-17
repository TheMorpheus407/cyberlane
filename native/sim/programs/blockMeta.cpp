// Core-owned plain-word display labels and structured counterplay for every registered block, parameter, and slot.
// Attached to every BlockSpec at registration in registry.ts so shops, editors, and Lua tools read one source of truth.
#include "sim/programs/blockMeta.h"

namespace cl::sim {

static base::Record<std::string> SHARED_PARAM_LABELS();
static std::string fallbackLabel(std::string key);

base::Record<base::Ref<BlockMetaEntry>> BLOCK_META() {
  static thread_local const base::Record<base::Ref<BlockMetaEntry>> value = {
      {"act.active", base::make<BlockMetaEntry>(
                         {.label = "Active cast",
                          .counterplay = "Stun, knock-up, or push interrupts wind-ups (charge and cost stay spent); silence prevents casting."})},
      {"act.channel",
       base::make<BlockMetaEntry>(
           {.label = "Channelled cast",
            .counterplay = "Hard CC, knockback, pull, or any damage (when breaksOnDamage is on) cancels the channel and denies onComplete."})},
      {"act.charges",
       base::make<BlockMetaEntry>({.label = "Charge bank", .counterplay = "Punish the caster immediately after stored charges are spent."})},
      {"act.passive",
       base::make<BlockMetaEntry>(
           {.label = "Passive Daemon",
            .counterplay =
                "cc.break suspends all passive Daemons for its duration; triggering Daemons can be denied by avoiding their trigger condition."})},
      {"act.recast",
       base::make<BlockMetaEntry>(
           {.label = "Recast window", .counterplay = "Kite, stun, or silence the caster until window expires so follow-up stages are lost."})},
      {"act.stage",
       base::make<BlockMetaEntry>(
           {.label = "Recast stage", .counterplay = "Track the recast window and hold defensive blocks for the stronger follow-up stage."})},
      {"act.toggle",
       base::make<BlockMetaEntry>(
           {.label = "Toggle state",
            .counterplay =
                "Force the owner out of Bandwidth/Energy or burst them; act.toggle shuts off automatically when upkeep runs dry or on death."})},
      {"cc.airborne", base::make<BlockMetaEntry>(
                          {.label = "Knock-up", .counterplay = "Spell shield, untargetability, stasis, or dodging the delivery before impact."})},
      {"cc.banish", base::make<BlockMetaEntry>({.label = "Phase Exile / Banish",
                                                .counterplay = "Banished enemy is invulnerable while gone (blocks ally follow-up during the banish); "
                                                               "spell shield and CC immunity block it; resilience shortens it."})},
      {"cc.blind",
       base::make<BlockMetaEntry>({.label = "Blind", .counterplay = "Active Programs still land normally; cleanse and resilience counter it."})},
      {"cc.break",
       base::make<BlockMetaEntry>(
           {.label = "Break",
            .counterplay = "Body Augments, basic attacks, and active Programs keep working normally; cleanse and resilience counter it."})},
      {"cc.charm",
       base::make<BlockMetaEntry>({.label = "Charm", .counterplay = "Cleanse, spell shield, resilience, and dodging/body-blocking the delivery."})},
      {"cc.disarm",
       base::make<BlockMetaEntry>({.label = "Disarm", .counterplay = "Cast active Programs, walk to safety, cleanse, or cut with resilience."})},
      {"cc.fear",
       base::make<BlockMetaEntry>(
           {.label = "Fear", .counterplay = "Cleanse, spell shield, and resilience counter it; poor positioning pushes the target to safety."})},
      {"cc.forced_attack",
       base::make<BlockMetaEntry>(
           {.label = "Target Redirect",
            .counterplay = "Spread out from allies, blind or evade the basic attacks, or use spell shield, resilience, or cleanse."})},
      {"cc.ground",
       base::make<BlockMetaEntry>(
           {.label = "Ground", .counterplay = "Walk out of the area, fight back with non-mobility Programs, cleanse, or cut with resilience."})},
      {"cc.knockback",
       base::make<BlockMetaEntry>(
           {.label = "Knockback", .counterplay = "Chassis size reduces push distance (0.5 / radius); spell shield, stasis, or leaps bypass it."})},
      {"cc.polymorph",
       base::make<BlockMetaEntry>(
           {.label = "Polymorph",
            .counterplay = "Walk behind cover or teammates to dodge follow-up skillshots; cleanse, spell shield, and resilience counter it."})},
      {"cc.pull",
       base::make<BlockMetaEntry>(
           {.label = "Pull", .counterplay = "Dodge or body-block the hook, resist distance with Chassis size, or block with spell shield/stasis."})},
      {"cc.root", base::make<BlockMetaEntry>(
                      {.label = "Root", .counterplay = "Still attack, cast defensive spells, blink out, cleanse, or cut with resilience."})},
      {"cc.silence",
       base::make<BlockMetaEntry>(
           {.label = "Silence", .counterplay = "Basic attacks, walking, and passive Daemons keep working; self-cleanse and resilience counter it."})},
      {"cc.sleep",
       base::make<BlockMetaEntry>(
           {.label = "Sleep",
            .counterplay =
                "Any Integrity damage (even stray Drone fire or DoT ticks) wakes the unit immediately; cleanse and resilience also apply."})},
      {"cc.slow", base::make<BlockMetaEntry>({.label = "Slow", .counterplay = "Haste, dashes/blinks, Control resilience, or cleanse."})},
      {"cc.stun",
       base::make<BlockMetaEntry>(
           {.label = "Stun", .counterplay = "Self-cleanse (def.cleanse), spell shield, Control resilience, or dodging long-range shots."})},
      {"cc.suppress",
       base::make<BlockMetaEntry>(
           {.label = "Suppress", .counterplay = "Spell shield or untargetability before impact; teammates can interrupt or kill the caster."})},
      {"cc.taunt",
       base::make<BlockMetaEntry>(
           {.label = "Taunt",
            .counterplay =
                "The caster absorbs the target's basic attacks (risky against weapon carries); cleanse, spell shield, and resilience counter it."})},
      {"cc.tether", base::make<BlockMetaEntry>({.label = "Tether",
                                                .counterplay = "Sprint, dash, or blink outside breakRange (or kill the caster when anchored to "
                                                               "caster) to snap it harmlessly; cleanse removes it."})},
      {"cc.time_stop",
       base::make<BlockMetaEntry>({.label = "Time Lock / Time stop",
                                   .counterplay = "Spread outside radius, dash/blink out during cast wind-up, block with spell shield or CC "
                                                  "immunity, cleanse it, or fire ranged attacks from outside the dome onto the caster."})},
      {"cd.reduce", base::make<BlockMetaEntry>(
                        {.label = "Cooldown reduce", .counterplay = "Track refreshed windows and silence/CC before the reset loop snowballs."})},
      {"cd.reset",
       base::make<BlockMetaEntry>(
           {.label = "System reboot",
            .counterplay =
                "Very steep Credit cost and long recharge; cannot reset itself or another cd.reset (no infinite loop); runtime costs still apply."})},
      {"cnd.distance", base::make<BlockMetaEntry>({.label = "Distance condition",
                                                   .counterplay = "Dive inside long-range sweet spots or kite outside point-blank thresholds."})},
      {"cnd.facing",
       base::make<BlockMetaEntry>({.label = "Facing condition", .counterplay = "Turn to face backstabbers or turn away from gaze effects."})},
      {"cnd.hp",
       base::make<BlockMetaEntry>({.label = "Integrity threshold condition",
                                   .counterplay = "Heal or shield above execute thresholds, or poke a full-HP bonus holder before committing."})},
      {"cnd.isolation",
       base::make<BlockMetaEntry>({.label = "Isolation condition", .counterplay = "Stand beside allied Drones or teammates to break isolation."})},
      {"cnd.line_of_sight",
       base::make<BlockMetaEntry>({.label = "Line-of-sight condition", .counterplay = "Duck behind a map wall to break line of sight."})},
      {"cnd.target_status",
       base::make<BlockMetaEntry>({.label = "Target status condition", .counterplay = "Cleanse or wait out the priming debuff before re-engaging."})},
      {"cnd.terrain",
       base::make<BlockMetaEntry>({.label = "Terrain condition", .counterplay = "Fight in open lane space away from walls and cover patches."})},
      {"cnd.time_in_state",
       base::make<BlockMetaEntry>(
           {.label = "Time-in-state condition",
            .counterplay = "Poke to reset undamaged, force movement to reset still, or ward/contest cover. *(Only owner states exist today.)*"})},
      {"def.cleanse",
       base::make<BlockMetaEntry>(
           {.label = "Cleanse",
            .counterplay = "Never removes knock-ups, suppresses, or stasis; bait it out then chain follow-up control during its cooldown."})},
      {"def.damage_reduction",
       base::make<BlockMetaEntry>(
           {.label = "Damage reduction", .counterplay = "Override (true) damage ignores it completely; wait out the duration or switch targets."})},
      {"def.evasion",
       base::make<BlockMetaEntry>(
           {.label = "Evasion",
            .counterplay = "Active Programs and areas bypass evasion completely; finite hit blocks are stripped quickly by Drones or rapid fire."})},
      {"def.heal", base::make<BlockMetaEntry>({.label = "Heal", .counterplay = "Heal reduction (st.heal_reduction) and burst damage."})},
      {"def.health_floor",
       base::make<BlockMetaEntry>(
           {.label = "Health floor",
            .counterplay =
                "Target still drops to the floor and takes full CC; stun, kite, or leave a DoT ticking to finish it when the floor expires."})},
      {"def.invulnerable",
       base::make<BlockMetaEntry>(
           {.label = "Invulnerable",
            .counterplay =
                "All crowd control (stuns, roots, slows, silences, knockbacks) still lands normally to lock down or disengage until expiry."})},
      {"def.lifesteal",
       base::make<BlockMetaEntry>(
           {.label = "Life drain",
            .counterplay =
                "Heal reduction, blind/disarm/evasion, high Plating/Firewall (cuts post-mitigation drain), and CC stopping damage output."})},
      {"def.projectile_block", base::make<BlockMetaEntry>({.label = "Projectile barrier",
                                                           .counterplay = "Basic attacks, instant ground areas (circle, nova, cone, line area), and "
                                                                          "flanking bypass it; focus fire shatters finite barriers."})},
      {"def.revive",
       base::make<BlockMetaEntry>(
           {.label = "Reboot Core / Revive",
            .counterplay = "Wait out the revive window before dealing lethal damage, or surround the reviving Operative during the stasis delay."})},
      {"def.rewind", base::make<BlockMetaEntry>({.label = "Trace Rewind",
                                                 .counterplay = "Silence, stun, suppress, or ground the Operative before casting; camp their "
                                                                "previous trail; unusable while disabled or in stasis."})},
      {"def.shield", base::make<BlockMetaEntry>(
                         {.label = "Shield",
                          .counterplay = "Wait out the shield window, switch targets, or execute through it once Integrity is below threshold."})},
      {"def.spell_shield",
       base::make<BlockMetaEntry>(
           {.label = "Spell shield",
            .counterplay = "Basic attacks do not pop it; strip it with a cheap poke Program before committing hard CC or burst."})},
      {"def.stasis",
       base::make<BlockMetaEntry>(
           {.label = "Stasis",
            .counterplay =
                "Immobilises the user in a known spot so enemies can surround it and time traps, zones, or skillshots for the exact end tick."})},
      {"def.untargetable",
       base::make<BlockMetaEntry>({.label = "Untargetable",
                                   .counterplay = "DoTs and tethers already attached keep ticking; track movement and punish the instant it ends."})},
      {"del.attack",
       base::make<BlockMetaEntry>({.label = "Empower next attack",
                                   .counterplay = "Kite out of basic-attack range until window expires, or answer with blind, disarm, or evasion."})},
      {"del.chain", base::make<BlockMetaEntry>(
                        {.label = "Chaining arc",
                         .counterplay = "Spread further than jumpRange from teammates and Drones; spell shield or untargetability breaks chains."})},
      {"del.circle", base::make<BlockMetaEntry>(
                         {.label = "Ground circle", .counterplay = "Walk, dash, or blink out of the ground telegraph before delay expires."})},
      {"del.cone",
       base::make<BlockMetaEntry>(
           {.label = "Cone sweep", .counterplay = "Kite past range, sidestep behind the caster during wind-up, or punish close commitment."})},
      {"del.delay", base::make<BlockMetaEntry>({.label = "Delayed timer",
                                                .counterplay = "Step clear of the anchored area or time defensive blocks for the delayed pulse."})},
      {"del.global",
       base::make<BlockMetaEntry>(
           {.label = "Global reach",
            .counterplay = "Break vision (when requiresVision is on), shield/stasis on the warning, or punish its steep Credit cost."})},
      {"del.line",
       base::make<BlockMetaEntry>({.label = "Line skillshot",
                                   .counterplay = "Sidestep the trajectory, hide behind walls or Drones, or intercept with a projectile barrier."})},
      {"del.line_area",
       base::make<BlockMetaEntry>({.label = "Line area", .counterplay = "Watch the cast wind-up and step sideways out of the beam corridor."})},
      {"del.nova",
       base::make<BlockMetaEntry>({.label = "Body nova", .counterplay = "Keep distance outside radius or disengage when the caster closes in."})},
      {"del.self", base::make<BlockMetaEntry>(
                       {.label = "Self drawback", .counterplay = "Capitalise on the self-inflicted penalty window after the caster fires."})},
      {"del.split", base::make<BlockMetaEntry>(
                        {.label = "Split volley",
                         .counterplay = "Spread beyond spread, fight away from Drone waves, or intercept bolts with a projectile barrier."})},
      {"del.target_ally",
       base::make<BlockMetaEntry>(
           {.label = "Targeted ally", .counterplay = "Isolate or burst the target before the ally reaches range, or silence the support."})},
      {"del.target_enemy",
       base::make<BlockMetaEntry>(
           {.label = "Targeted enemy",
            .counterplay = "Stay outside range, use spell shield, stasis, untargetability (drops homing shots), or projectile barrier."})},
      {"dmg.direct",
       base::make<BlockMetaEntry>(
           {.label = "Direct damage",
            .counterplay = "Plating (Kinetic), Firewall (Tech), Integrity/shields/invulnerability/stasis (Override), and dodging deliveries."})},
      {"dmg.dot",
       base::make<BlockMetaEntry>({.label = "Damage over time", .counterplay = "Healing, shields, regeneration, or def.cleanse (scope: all)."})},
      {"dmg.echo", base::make<BlockMetaEntry>({.label = "Damage echo",
                                               .counterplay = "Shields/stasis/invulnerability during the mark deny buildup; def.cleanse (scope: all) "
                                                              "removes the mark early; reactive defences block detonation."})},
      {"dmg.execute", base::make<BlockMetaEntry>(
                          {.label = "Execute",
                           .counterplay = "Heal above threshold, or survive with def.health_floor, def.invulnerable, def.stasis, or def.revive."})},
      {"frm.copy", base::make<BlockMetaEntry>({.label = "Signal Copy",
                                               .counterplay = "Bait with a low-impact spell before exposing an ultimate, stay out of sight when "
                                                              "casting, block with spell shield, or disengage until the hold window expires."})},
      {"frm.stance",
       base::make<BlockMetaEntry>(
           {.label = "Combat stance", .counterplay = "Exploit the sacrificed stat (burst a glass-cannon stance or out-trade a defensive stance)."})},
      {"hit.bounce",
       base::make<BlockMetaEntry>(
           {.label = "Bouncing shot",
            .counterplay =
                "Keep further than bounceRange from teammates/Drones, block with walls or projectile barriers, or dodge the first shot."})},
      {"hit.first",
       base::make<BlockMetaEntry>({.label = "First-hit stop", .counterplay = "Stand behind allied Drones or high-Chassis frontline tanks."})},
      {"hit.pierce",
       base::make<BlockMetaEntry>(
           {.label = "Piercing shot",
            .counterplay =
                "Sidestep the line or intercept with a projectile barrier; standing behind targets still reduces damage when falloff < 1."})},
      {"hit.return",
       base::make<BlockMetaEntry>(
           {.label = "Returning shot", .counterplay = "Sidestep the return line as the caster moves, or zone the caster away from catching it."})},
      {"hit.stick",
       base::make<BlockMetaEntry>(
           {.label = "Sticky latch",
            .counterplay = "Cleanse (scope: all) removes the bomb early; stasis/shields absorb the blast; allies separate from the carrier."})},
      {"mob.blink", base::make<BlockMetaEntry>(
                        {.label = "Blink", .counterplay = "Ground, stun, or silence prevents casting; homing projectiles and DoTs stay attached."})},
      {"mob.carry_ally",
       base::make<BlockMetaEntry>(
           {.label = "Carry ally", .counterplay = "Silence, stun, or ground the rescuer before cast, or punish both units at the destination."})},
      {"mob.dash", base::make<BlockMetaEntry>(
                       {.label = "Dash", .counterplay = "Root, ground, knockback, temporary walls, or predictive skillshots along the dash line."})},
      {"mob.grapple", base::make<BlockMetaEntry>(
                          {.label = "Grapple hook",
                           .counterplay = "Dodge the hook, block with a projectile barrier, body-block with Drones, or ground/stun before latch."})},
      {"mob.haste", base::make<BlockMetaEntry>({.label = "Haste", .counterplay = "Slows, roots, stuns, and targeted deliveries."})},
      {"mob.leap", base::make<BlockMetaEntry>(
                       {.label = "Leap", .counterplay = "Root or ground prevents takeoff; aim skillshots or traps at the visible landing point."})},
      {"mob.portal", base::make<BlockMetaEntry>({.label = "Warp portal",
                                                 .counterplay = "Visible ground rings let enemies camp the exit or use a bothTeams portal; the pads "
                                                                "arm only after 0.5 s; grounded units cannot enter."})},
      {"mob.return",
       base::make<BlockMetaEntry>(
           {.label = "Return anchor",
            .counterplay = "Visible anchor status lets enemies camp the return spot, ground/stun the caster, or kill them before return."})},
      {"mob.swap", base::make<BlockMetaEntry>(
                       {.label = "Phase swap",
                        .counterplay = "Spell shield, CC immunity, stasis, untargetability, or grounding the caster blocks hostile swaps."})},
      {"mob.teleport", base::make<BlockMetaEntry>({.label = "Base teleport",
                                                   .counterplay = "Interrupt the channel or wind-up with damage or hard CC. *(Allied structures, "
                                                                  "Operatives, and wards as destinations are not built yet.)*"})},
      {"mob.terrain_pass",
       base::make<BlockMetaEntry>(
           {.label = "Terrain pass",
            .counterplay =
                "Unit remains fully visible, targetable, slowable, and killable; snaps to nearest open ground if inside a wall at expiry."})},
      {"msc.neutral_interaction",
       base::make<BlockMetaEntry>(
           {.label = "Camp Command",
            .counterplay = "Step outside the camp leash, kill the monster for its normal camp bounty, or take down the commander."})},
      {"rch.catch",
       base::make<BlockMetaEntry>({.label = "Catch recharge", .counterplay = "Zone or CC the caster off the return line so the shot misses them."})},
      {"rch.cover",
       base::make<BlockMetaEntry>({.label = "Cover recharge", .counterplay = "Ward cover, fight in open lanes, or flush the enemy out with AoEs."})},
      {"rch.damage_taken",
       base::make<BlockMetaEntry>({.label = "Damage-taken recharge", .counterplay = "Ignore or CC the tank instead of poking it needlessly."})},
      {"rch.distance",
       base::make<BlockMetaEntry>({.label = "Distance recharge", .counterplay = "Root, slow, or force stationary fights to stall charging."})},
      {"rch.hit",
       base::make<BlockMetaEntry>({.label = "Hit recharge", .counterplay = "Kite, dodge, blind, or deny wave access to starve recharge."})},
      {"rch.last_hit", base::make<BlockMetaEntry>({.label = "Last-hit recharge", .counterplay = "Deny enemy Drones and contest wave clear."})},
      {"rch.still", base::make<BlockMetaEntry>(
                        {.label = "Standing-still recharge", .counterplay = "Force movement with ground telegraphs, zones, or knockbacks."})},
      {"rch.takedown",
       base::make<BlockMetaEntry>({.label = "Takedown recharge", .counterplay = "Avoid feeding early kills and peel low-Integrity teammates."})},
      {"rch.time", base::make<BlockMetaEntry>({.label = "Time recharge",
                                               .counterplay = "Punish the cooldown window immediately after a cast; highest Credit cost per cast."})},
      {"res.cost", base::make<BlockMetaEntry>(
                       {.label = "Runtime cost",
                        .counterplay = "Force extended fights to drain pools or punish Integrity self-spend (Integrity cost cannot kill)."})},
      {"st.boost", base::make<BlockMetaEntry>(
                       {.label = "Recharge & regen boost",
                        .counterplay = "Wait out timed boosts or punish the high Credit cost; cannot bypass charge caps or runtime costs."})},
      {"st.buff", base::make<BlockMetaEntry>({.label = "Stat buff", .counterplay = "Wait out timed buff windows or apply opposing stat debuffs."})},
      {"st.debuff",
       base::make<BlockMetaEntry>({.label = "Stat debuff", .counterplay = "Cleanse (scope: all), spell shield, or disengage until expiry."})},
      {"st.heal_reduction",
       base::make<BlockMetaEntry>(
           {.label = "Heal reduction", .counterplay = "Rely on shields instead of heals, disengage until expiry, or cleanse (scope: all)."})},
      {"st.steal",
       base::make<BlockMetaEntry>(
           {.label = "Stat leech",
            .counterplay = "Spell shield blocks the drain, cleanse (scope: all) strips the debuff on the target, or disengage until expiry."})},
      {"st.vulnerable",
       base::make<BlockMetaEntry>(
           {.label = "Vulnerability", .counterplay = "Disengage during the debuff, absorb with shields/stasis, or cleanse (scope: all)."})},
      {"stk.stack", base::make<BlockMetaEntry>(
                        {.label = "Stacks & marks",
                         .counterplay = "Disengage so stacks expire before threshold or detonation; def.cleanse (scope: all) strips enemy marks."})},
      {"ter.brush",
       base::make<BlockMetaEntry>(
           {.label = "Holo brush", .counterplay = "Stepping inside reveals everyone in the patch; true sight, sensors, and reveal pierce it."})},
      {"trg.chance",
       base::make<BlockMetaEntry>(
           {.label = "Deterministic rate trigger",
            .counterplay =
                "Predictable cadence (e.g. 25 % = every 4th event) shown via weapon charge; counter the underlying event or apply cc.break."})},
      {"trg.low_health", base::make<BlockMetaEntry>(
                             {.label = "Low-Integrity trigger",
                              .counterplay = "Execute past the threshold, burst through the shield, track its long cooldown, or apply cc.break."})},
      {"trg.on_attack_hit", base::make<BlockMetaEntry>({.label = "On-attack-hit trigger",
                                                        .counterplay = "Blind, disarm, evasion, kiting out of attack range, or cc.break."})},
      {"trg.on_cast", base::make<BlockMetaEntry>(
                          {.label = "On-cast trigger",
                           .counterplay = "Silence or hard CC stops active casts; kite empowered follow-ups; cc.break suspends the trigger."})},
      {"trg.on_damage_taken",
       base::make<BlockMetaEntry>(
           {.label = "On-damage-taken trigger",
            .counterplay = "Switch to non-matching damage sources (e.g. Programs against basic-attack thorns), use DoTs, or apply cc.break."})},
      {"trg.on_death",
       base::make<BlockMetaEntry>(
           {.label = "On-death trigger", .counterplay = "Step clear of the dying Operative or absorb the death burst with shields/stasis."})},
      {"trg.on_kill", base::make<BlockMetaEntry>({.label = "On-kill / takedown trigger",
                                                  .counterplay = "Deny takedowns, step clear of dying units when at: victim, or apply cc.break."})},
      {"trg.on_program_hit", base::make<BlockMetaEntry>(
                                 {.label = "On-Program-hit trigger", .counterplay = "Dodge or spell-shield the active Program, or apply cc.break."})},
      {"trg.periodic",
       base::make<BlockMetaEntry>(
           {.label = "Periodic timer trigger", .counterplay = "Track the rhythm and step outside its area before each pulse, or apply cc.break."})},
      {"vis.camouflage",
       base::make<BlockMetaEntry>(
           {.label = "Camouflage",
            .counterplay = "Spotted inside detectRadius or by structures, true sight, sensors, or reveal; breaks on attacking or casting."})},
      {"vis.disguise",
       base::make<BlockMetaEntry>(
           {.label = "Drone disguise",
            .counterplay =
                "Breaks immediately on taking any Integrity damage, attacking, or casting; pierced by vis.reveal; allies see the true Operative."})},
      {"vis.remote_view", base::make<BlockMetaEntry>({.label = "Remote vision eye",
                                                      .counterplay = "Visible whenever inside enemy sight (never hidden by cover), shootable with "
                                                                     "basic attacks, finite duration, and capped at maxActive."})},
      {"vis.reveal", base::make<BlockMetaEntry>(
                         {.label = "Reveal", .counterplay = "Disengage until seconds ends, cleanse (scope: all), or spell-shield the delivery."})},
      {"vis.stealth", base::make<BlockMetaEntry>({.label = "Stealth",
                                                  .counterplay = "Breaks instantly on attacking or casting; pierced by vis.true_sight, vis.reveal, "
                                                                 "wld.sensor, and enemy structures; untargeted skillshots and areas still hit."})},
      {"vis.true_sight", base::make<BlockMetaEntry>({.label = "True sight", .counterplay = "Stay outside radius or wait out the timed buff."})},
      {"wld.clone",
       base::make<BlockMetaEntry>(
           {.label = "Mirror clone",
            .counterplay =
                "Takes heavily amplified damage (making it easy to identify and burst down), deals reduced damage, and expires after seconds."})},
      {"wld.decoy",
       base::make<BlockMetaEntry>(
           {.label = "Holo decoy",
            .counterplay = "Deals no basic-attack damage, takes full damage, expires after seconds, and can be cleared with attacks or AoE."})},
      {"wld.enclosure", base::make<BlockMetaEntry>({.label = "Arena enclosure",
                                                    .counterplay = "Leaps, blinks, portals, and mob.terrain_pass escape the ring; areas reach over "
                                                                   "it; basic attacks and stopped projectiles shatter finite-integrity pillars."})},
      {"wld.pet",
       base::make<BlockMetaEntry>({.label = "Combat pet", .counterplay = "Focus-fire or AoE the pet, kite past moveSpeed, or outlast seconds."})},
      {"wld.pickup",
       base::make<BlockMetaEntry>({.label = "Ground pickup", .counterplay = "Visible orb lets enemies zone the spot or steal who: any pickups."})},
      {"wld.sensor",
       base::make<BlockMetaEntry>({.label = "Orbiting sensors",
                                   .counterplay = "Visible and shootable in enemy sight whenever the owner is visible and undisguised (hidden while "
                                                  "the owner is unseen or disguised), and not replaced until re-toggled/re-equipped."})},
      {"wld.smoke", base::make<BlockMetaEntry>({.label = "Smoke screen",
                                                .counterplay = "Units inside the same cloud see each other; true sight, sensors, and reveal pierce "
                                                               "it; untargeted skillshots and areas still hit inside."})},
      {"wld.trap",
       base::make<BlockMetaEntry>(
           {.label = "Ground trap",
            .counterplay =
                "Spot with wld.sensor, vis.true_sight, or walking within revealRange, then destroy with basic attacks or skirt around it."})},
      {"wld.turret",
       base::make<BlockMetaEntry>({.label = "Auto turret", .counterplay = "Walk outside attackRange, focus-fire it down, or wait out seconds."})},
      {"wld.wall", base::make<BlockMetaEntry>({.label = "Temporary wall",
                                               .counterplay = "Leaps, blinks, portals, and mob.terrain_pass cross it; areas reach over it; basic "
                                                              "attacks and stopped projectiles break finite-integrity segments."})},
      {"wld.zone", base::make<BlockMetaEntry>(
                       {.label = "Hazard / aura zone",
                        .counterplay = "Walk out of the visible ground ring or disengage from the aura carrier; auras end on owner death."})},
  };
  return value;
}

base::Record<std::string> PARAM_LABELS() {
  static thread_local const base::Record<std::string> value = {
      {"act.channel.breaksOnDamage", "Breaks on damage"},
      {"act.toggle.group", "Toggle group"},
      {"cc.pull.to", "Pull destination"},
      {"cc.tether.to", "Tether anchor"},
      {"cc.time_stop.alliesFrozen", "Freezes allies"},
      {"cd.reduce.scope", "Cooldown scope"},
      {"cnd.distance.from", "Measure from"},
      {"cnd.facing.relation", "Facing direction"},
      {"cnd.hp.who", "Checked unit"},
      {"cnd.line_of_sight.from", "Sight origin"},
      {"cnd.target_status.status", "Required status"},
      {"cnd.terrain.near", "Terrain type"},
      {"cnd.terrain.who", "Checked unit"},
      {"cnd.time_in_state.state", "Required state"},
      {"def.cleanse.scope", "Cleanse scope"},
      {"def.lifesteal.sources", "Damage sources"},
      {"def.projectile_block.follow", "Follows caster"},
      {"def.rewind.keepHigherHp", "Keep higher Integrity"},
      {"del.global.requiresVision", "Requires vision"},
      {"del.target_ally.includeSelf", "Can target self"},
      {"dmg.direct.pctOf", "Target % Integrity"},
      {"dmg.direct.type", "Damage type"},
      {"dmg.dot.pctOf", "Target % Integrity"},
      {"dmg.dot.type", "Damage type"},
      {"dmg.echo.from", "Recorded damage"},
      {"dmg.echo.type", "Damage type"},
      {"frm.stance.gainStat", "Gained stat"},
      {"frm.stance.tradeStat", "Traded stat"},
      {"mob.dash.toward", "Dash direction"},
      {"mob.grapple.terrain", "Latch onto walls"},
      {"mob.portal.bothTeams", "Usable by both teams"},
      {"mob.portal.twoWay", "Two-way portal"},
      {"mob.return.auto", "Auto-snap back"},
      {"mob.teleport.to", "Destination"},
      {"rch.damage_taken.classes", "Attacker classes"},
      {"rch.hit.classes", "Target classes"},
      {"rch.hit.with", "Hit source"},
      {"rch.last_hit.classes", "Killed unit classes"},
      {"st.boost.stat", "Boosted rate"},
      {"st.buff.stat", "Buffed stat"},
      {"st.debuff.stat", "Reduced stat"},
      {"st.steal.stat", "Drained stat"},
      {"stk.stack.key", "Stack name"},
      {"stk.stack.on", "Stack bearer"},
      {"stk.stack.op", "Stack action"},
      {"trg.chance.on", "Trigger event"},
      {"trg.on_damage_taken.sources", "Incoming sources"},
      {"trg.on_kill.at", "Effect origin"},
      {"trg.on_kill.on", "Kill event"},
      {"vis.disguise.as", "Disguise appearance"},
      {"wld.enclosure.stopsMove", "Stops movement of"},
      {"wld.enclosure.stopsShots", "Stops projectiles of"},
      {"wld.pickup.who", "Who can collect"},
      {"wld.wall.stopsMove", "Stops movement of"},
      {"wld.wall.stopsShots", "Stops projectiles of"},
      {"wld.zone.follow", "Follows caster"},
  };
  return value;
}

static base::Record<std::string> SHARED_PARAM_LABELS() {
  static thread_local const base::Record<std::string> value = {
      {"above", "Above Integrity"},
      {"add", "Stacks added"},
      {"affects", "Affected unit classes"},
      {"amount", "Amount"},
      {"angle", "Cone angle"},
      {"aps", "Attacks per second"},
      {"arm", "Arm time"},
      {"attackRange", "Attack range"},
      {"backHits", "Return max hits"},
      {"backMul", "Return damage share"},
      {"bandwidth", "Bandwidth cost"},
      {"below", "Below Integrity"},
      {"bounceRange", "Bounce range"},
      {"bounces", "Bounces"},
      {"breakRange", "Break range"},
      {"budget", "Prepaid copy budget"},
      {"castTime", "Cast time"},
      {"chain", "Chain repeats"},
      {"charges", "Charges"},
      {"count", "Count"},
      {"credits", "Credit cost"},
      {"damageShare", "Damage share"},
      {"damageTakenMul", "Damage taken multiplier"},
      {"delay", "Delay"},
      {"detectRadius", "Detection radius"},
      {"distance", "Distance"},
      {"energy", "Energy cost"},
      {"every", "Every N-th"},
      {"falloff", "Hit falloff"},
      {"flat", "Flat amount"},
      {"gainAmount", "Stat gained"},
      {"gap", "Stop gap"},
      {"hits", "Blocked hits"},
      {"hpPct", "Restored Integrity"},
      {"integrity", "Integrity"},
      {"interval", "Interval"},
      {"jumpRange", "Jump range"},
      {"jumps", "Jumps"},
      {"max", "Maximum"},
      {"maxActive", "Max active"},
      {"maxSeconds", "Max duration"},
      {"min", "Minimum distance"},
      {"moveSpeed", "Move speed"},
      {"orbitSeconds", "Orbit period"},
      {"pct", "Share"},
      {"pctCap", "% Integrity cap"},
      {"perMetre", "Bonus per metre"},
      {"perStack", "Bonus per stack"},
      {"radius", "Radius"},
      {"range", "Range"},
      {"repeat", "Repeats"},
      {"revealRange", "Reveal range"},
      {"seconds", "Duration"},
      {"share", "Damage share"},
      {"side", "Target side"},
      {"slowPct", "Slow"},
      {"speed", "Speed"},
      {"spread", "Spread"},
      {"threshold", "Stack threshold"},
      {"tradeAmount", "Stat traded"},
      {"vision", "Vision range"},
      {"width", "Width"},
      {"window", "Recast window"},
      {"within", "Within distance"},
  };
  return value;
}

base::Record<std::string> SLOT_LABELS() {
  static thread_local const base::Record<std::string> value = {
      {"atPoint", "At target point"},
      {"charges", "Charges"},
      {"cost", "Cast cost"},
      {"do", "Effects"},
      {"effects", "Effects"},
      {"else", "Otherwise"},
      {"hit", "Hit rule"},
      {"onAdd", "On stack added"},
      {"onComplete", "On completion"},
      {"onConsume", "On stack consumed"},
      {"onDeath", "On destruction"},
      {"onEnd", "On end"},
      {"onHit", "On hit"},
      {"onHold", "When tether holds"},
      {"onPickup", "On pickup"},
      {"onStart", "On start"},
      {"onThreshold", "At stack threshold"},
      {"onTick", "Per tick"},
      {"onTrigger", "On trigger"},
      {"recast", "Follow-up stages"},
      {"sources", "Recharge sources"},
      {"stages", "Stages"},
      {"standing", "Always-on effects"},
      {"then", "If true"},
      {"trigger", "Trigger"},
      {"upkeep", "Upkeep cost"},
      {"while", "While active"},
  };
  return value;
}

static std::string fallbackLabel(std::string key) {
  const std::string spaced = base::RegExp("([a-z])([A-Z])", "g").replace(base::RegExp("_", "g").replace(key, " "), "$1 $2");
  return base::toUpperCase(base::charAt(spaced, 0)) + base::slice(spaced, 1);
}

/** Attaches core-owned label, counterplay, parameter labels, and slot labels onto a BlockSpec. */
base::Ref<BlockSpec> attachBlockMeta(base::Ref<BlockSpec> spec) {
  const auto meta = BLOCK_META().get(spec->id);
  const base::Record<ParamSpec> params;
  for (const auto& key : spec->params.keys()) {
    const ParamSpec ps = spec->params[key];
    const auto own = CL_GET(ps, label);
    const auto specific = PARAM_LABELS().get(base::cat(spec->id, ".", key));
    const auto shared = SHARED_PARAM_LABELS().get(key);
    const std::string label = own.has() ? *own : specific.has() ? *specific : shared.has() ? *shared : fallbackLabel(key);
    params.set(key, ps.visit([&]<class T>(base::Ref<T> alternative) -> ParamSpec {
      const auto copy = base::make<T>(*alternative);
      copy->label = label;
      return copy;
    }));
  }
  const base::Record<base::Ref<SlotSpec>> slots;
  for (const auto& key : spec->slots.keys()) {
    const auto sl = spec->slots[key];
    const auto slotLabel = SLOT_LABELS().get(key);
    const std::string label = sl->label.has() ? *sl->label : slotLabel.has() ? *slotLabel : fallbackLabel(key);
    const auto copy = base::make<SlotSpec>(*sl);
    copy->label = label;
    slots.set(key, copy);
  }
  const auto copy = base::make<BlockSpec>(*spec);
  copy->label = spec->label.has() ? *spec->label : meta.has() ? meta->label : fallbackLabel(base::slice(spec->id, base::indexOf(spec->id, ".") + 1));
  copy->counterplay = spec->counterplay.has() ? *spec->counterplay : meta.has() ? meta->counterplay : "";
  copy->params = params;
  copy->slots = slots;
  return copy;
}

}  // namespace cl::sim
