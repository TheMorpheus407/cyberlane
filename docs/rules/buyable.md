# What a Player Can Buy in Cyberlane

Plain checklist of everything a player can buy, level up, level down, and sell in the rules core today (`23` body stats, `132 / 132` building blocks, `66` ready-made starters and passives). Every entry is reachable with plus and minus steps from an empty build, every valued parameter of every starter or added effect can scale from any of the `23` body stats, every upgrade step costs at least `1` Credit (no free steps), and every downgrade or removal refunds Credits (`sellRefund = 1.0`, subject to the `45 s` post-use Program sell lock and active sustained-effect reservations).

---

## 1. Body (23 Augments)

| Our name | What it does | Levels | Counterplay |
|---|---|---|---|
| **Weapon power** (`weapon`) | Increases basic-attack Kinetic damage and fuels Weapon-scaling Programs. | `0..30` (`50` base, `+15`/lv, `500` at the reference level; no level cap) | Buy Plating, damage reduction, blind, disarm, evasion, or thorns. |
| **Fire rate** (`fireRate`) | Increases basic attacks per second and raises on-hit Daemon cadence. | `0..20` (`1.0 /s` base, `+0.1 /s`/lv, `3.0 /s` at the reference level; no level cap) | Fire-rate debuffs, blind, disarm, evasion, or kiting out of range. |
| **Attack range** (`attackRange`) | Extends basic-attack reach from edge of hull to target edge. | `0..12` (`6.0 m` base, `+0.5 m`/lv, `12.0 m` at the reference level; no level cap) | Gap closers (dash, blink, grapple), projectile barriers, or ambush from cover. |
| **Projectile speed** (`projectileSpeed`) | Speeds up ranged basic-attack shots so hits and last hits land sooner. | `0..10` (`25 m/s` base, `+5 m/s`/lv, `75 m/s` at the reference level; no level cap) | Evasion, untargetability, or blind. |
| **Critical strike** (`critChance`) | Deterministic carry accumulator (`1.75x` basic-attack damage on Operatives, Drones, and neutrals; never crits structures). | `0..20` (`0 %` base, `+5 %`/lv, `100 %` at the reference level; no level cap) | Plating, damage reduction, blind, disarm, evasion, or kiting out of attack range. |
| **Lifesteal** (`lifesteal`) | Restores Integrity from post-mitigation Integrity damage (`100 %` basic attacks, `50 %` direct Programs/Daemons, `33 %` DoTs; halved vs Drones, `0 %` vs structures; stacks with `def.lifesteal` up to `80 %`). | `0..15` (`0 %` base, `+2 %`/lv, `30 %` at the reference level; no level cap) | Heal reduction (`st.heal_reduction`), burst damage, shields, or hard crowd control. |
| **Plating penetration** (`kineticPen`) | Ignores a percentage of target Plating when dealing Kinetic basic-attack or Program damage. | `0..15` (`0 %` base, `+3 %`/lv, `45 %` at the reference level; no level cap) | Raw Integrity, shields, damage reduction, evasion, or burst before sustained DPS lands. |
| **Firewall penetration** (`techPen`) | Ignores a percentage of target Firewall when dealing Tech Program or Daemon damage. | `0..15` (`0 %` base, `+3 %`/lv, `45 %` at the reference level; no level cap) | Raw Integrity, shields, spell shields, dodging skillshots, or silence. |
| **Integrity** (`integrity`) | Raises maximum Integrity (health pool) and fuels Integrity-scaling Programs. | `0..30` (`600` base, `+150`/lv, `5100` at the reference level; no level cap) | `% max` / `% current` / `% missing` Integrity damage, executes, and sustained DPS. |
| **Integrity regen** (`integrityRegen`) | Passively restores Integrity every second outside of base fountain regen. | `0..30` (`2 /s` base, `+1 /s`/lv, `32 /s` at the reference level; no level cap) | Heal reduction (`st.heal_reduction`) and burst damage. |
| **Plating** (`plating`) | Reduces incoming Kinetic damage via `100 / (100 + Plating)` and fuels Plating-scaling Programs. | `0..20` (`20` base, `+10`/lv, `220` at the reference level; no level cap) | Tech damage, Override (true) damage, Plating penetration, and Plating shred (`st.debuff`). |
| **Firewall** (`firewall`) | Reduces incoming Tech damage via `100 / (100 + Firewall)` and fuels Firewall-scaling Programs. | `0..20` (`20` base, `+10`/lv, `220` at the reference level; no level cap) | Kinetic damage, Override (true) damage, Firewall penetration, and Firewall shred (`st.debuff`). |
| **Chassis size** (`chassis`) | Grows Operative hit radius (growing only), granting `+40` Integrity/lv, hull reach on attacks and body-centred Programs, mass-weighted body-blocking, and displacement resistance. | `0..15` (`0.50 m` base, `+0.05 m`/lv, cap `1.25 m`, `+600` max Integrity) | Wider hitbox is easier to hit with skillshots and AoEs; `% max` Integrity damage punishes the extra health. |
| **Control resilience** (`resilience`) | Shortens durations of reducible crowd control (slow, root, stun, silence, blind, disarm, sleep, taunt, fear, charm, polymorph, ground, break). | `0..10` (`0 %` base, `+5 %`/lv, `50 %` at the reference level; no level cap) | Knock-ups (`cc.airborne`), suppress (`cc.suppress`), knockbacks, pulls, and pure damage ignore resilience. |
| **Heal & shield power** (`healPower`) | Multiplicatively amplifies outgoing `def.heal` and `def.shield` effects cast by this Operative (does not amplify passive regen or lifesteal). | `0..12` (`0 %` base, `+5 %`/lv, `60 %` at the reference level; no level cap) | Heal reduction (`st.heal_reduction`), burst through shields, silence, or executes. |
| **Move speed** (`mobility`) | Raises walking speed across the map for dodging, spacing, and rotations. | `0..6` (`5.0 m/s` base, `+0.25 m/s`/lv, `6.5 m/s` at the reference level; no level cap) | Slows, roots, stuns, walls/cages, and targeted deliveries. |
| **Vision range** (`vision`) | Expands the Operative's own sight radius across open lanes and jungle alleys. | `0..10` (`14 m` base, `+1 m`/lv, `24 m` at the reference level; no level cap) | Cover patches, walls, smoke clouds, stealth, and camouflage still block normal vision. |
| **Compute** (`compute`) | Scaling stat for Tech and utility Programs (`Amount.compute` and parameter scaling). | `0..30` (`0` base, `+20`/lv, `600` at the reference level; no level cap) | Firewall, spell shields, silence, and dodging skillshots. |
| **Bandwidth** (`bandwidth`) | Raises maximum Bandwidth pool for casting Bandwidth-costing Programs. | `0..10` (`300` base, `+100`/lv, `1300` at the reference level; no level cap) | Sustained pressure drains the pool if paired with low regen. |
| **Bandwidth regen** (`bandwidthRegen`) | Raises passive Bandwidth regeneration per second. | `0..15` (`3 /s` base, `+2 /s`/lv, `33 /s` at the reference level; no level cap) | Burst kills end fights before prolonged regeneration pays off. |
| **Energy** (`energy`) | Raises maximum Energy pool for fast-cycle Energy-costing Programs. | `0..10` (`100` base, `+25`/lv, `350` at the reference level; no level cap) | Punish windows immediately after heavy Energy spend. |
| **Energy regen** (`energyRegen`) | Raises passive Energy regeneration per second. | `0..15` (`10 /s` base, `+2.5 /s`/lv, `47.5 /s` at the reference level; no level cap) | Hard control or burst before multiple Energy cycles resolve. |
| **Recharge haste** (`rechargeHaste`) | Permanently accelerates Program charge recharge rate (`1 + haste / 100`) across all charged Programs. | `0..12` (`0 %` base, `+5 %`/lv, `60 %` at the reference level; no level cap) | Silence, hard crowd control, Bandwidth/Energy exhaustion, or burst between rotations. |

> **Levels have no cap.** The range in the "Levels" column is a stat's reference range: the levels the balance was measured on, each worth its full step. Levels go on beyond it at the same step and the build's price keeps following the stat. Stats with a limit set by the simulation or a rule saturate smoothly towards it instead of refusing a level (`packages/sim/src/content/statLimits.ts`): Fire rate towards `15 /s`, Move speed towards `15 m/s`, Attack range and Vision range towards `30 m`, Lifesteal and Control resilience towards `80 %`, both penetrations towards `60 %`, Heal & shield power and Recharge haste towards `200 %`; each keeps full steps up to its reference level and at least up to half of the room below its limit. Critical strike (`100 %`) and Chassis size (`1.25 m`) sit on their limit at the reference level, so the shop offers no further level of them. A level is refused only above `999`, the engineering limit of the wire. The same holds for bought amounts (damage, heal, shield, turret and pet damage): their base and their scaling coefficients have no maximum; the stat-scaled part of an amount stays tied to its base (at most five times the base plus `350`).
>
> **Universal stat scaling:** Every `Amount` parameter (`dmg.direct`, `dmg.dot`, `def.heal`, `def.shield`, `wld.turret`, `wld.pet`) and every valued numeric parameter (DoT duration, slow strength and duration, hard-CC duration, buff/debuff magnitudes, reveal durations, summon Integrity, zone/circle/nova radii, cast ranges, etc.) can carry scaling from any of the `23` body stats above, bought and levelled as catalogue steps after adding or equipping any block, subject to natural parameter caps and safety limits.

---

## 2. Delivery Shapes & Hit Rules

Any Program's shape can be switched via the catalogue while carrying over its payload effects, or started directly from a shape starter.

| Our name | What it does | Levels | Counterplay |
|---|---|---|---|
| **Line skillshot** (`del.line`) | Fires a travelling projectile along the aim direction that stops on walls. | `range` `1..300 m`, `width` `0.2..6 m`, `speed` `5..80 m/s`, `side`, `affects` | Sidestep the trajectory, hide behind walls or Drones, or intercept with a projectile barrier. |
| **Line area** (`del.line_area`) | Strikes an instant rectangle extending forward from the caster, piercing walls. | `range` `1..30 m`, `width` `0.5..8 m`, `side`, `affects` | Watch the cast wind-up and step sideways out of the beam corridor. |
| **Cone sweep** (`del.cone`) | Strikes an instant wedge-shaped sector in front of the caster. | `range` `1..20 m`, `angle` `10..180 deg`, `side`, `affects` | Kite past `range`, sidestep behind the caster during wind-up, or punish close commitment. |
| **Ground circle** (`del.circle`) | Strikes a circular ground area at an aimed point, instantly or after a visible telegraph. | `range` `0..40 m`, `radius` `0.5..8 m`, `delay` `0..5 s`, `side`, `affects` | Walk, dash, or blink out of the ground telegraph before `delay` expires. |
| **Body nova** (`del.nova`) | Strikes a circular area around the caster (or around a parent hit's impact point). | `radius` `0.5..12 m`, `side`, `affects` | Keep distance outside `radius` or disengage when the caster closes in. |
| **Targeted enemy** (`del.target_enemy`) | Locks onto a visible enemy unit, landing instantly or as a homing shot (15 s max flight). | `range` `1..30 m`, `speed` `0` (instant) or `5..80 m/s`, `affects` | Stay outside `range`, use spell shield, stasis, untargetability (drops homing shots), or projectile barrier. |
| **Targeted ally** (`del.target_ally`) | Locks onto a visible allied unit (or self when `includeSelf` is enabled). | `range` `1..30 m`, `includeSelf` (`on`/`off`), `affects` | Isolate or burst the target before the ally reaches range, or silence the support. |
| **Self drawback** (`del.self`) | Applies a chosen hostile effect (such as a self-slow, self-silence, or vulnerability) to the caster to lower the Program's Credit price. Helpful effects need no `del.self`: alone in a cast or run by a trigger, they land on the owner. | No numeric levels (child effects levelled directly) | Capitalise on the self-inflicted penalty window after the caster fires. |
| **Global reach** (`del.global`) | Reaches every matching unit across the whole map (optionally requiring team vision). | `requiresVision` (`on`/`off`), `side`, `affects` | Break vision (when `requiresVision` is on), shield/stasis on the warning, or punish its steep Credit cost. |
| **Empower next attack** (`del.attack`) | Loads effects onto the caster's next `count` basic attacks within a time window. | `count` `1..5`, `window` `1..15 s`, `affects` | Kite out of basic-attack range until `window` expires, or answer with blind, disarm, or evasion. |
| **Split volley** (`del.split`) | Launches extra homing bolts from the owner toward nearby enemies around a primary hit at scaled effect share. | `count` `1..6`, `spread` `1..12 m`, `share` `0.1..1`, `speed` `0..80 m/s`, `affects` | Spread beyond `spread`, fight away from Drone waves, or intercept bolts with a projectile barrier. |
| **Chaining arc** (`del.chain`) | Hits the primary target and jumps to nearest unhit units within `jumpRange`, scaling each hop by `falloff`. | `jumps` `1..10`, `jumpRange` `1..14 m`, `falloff` `0.1..1`, `delay` `0..0.5 s`, `side`, `affects` | Spread further than `jumpRange` from teammates and Drones; spell shield or untargetability breaks chains. |
| **Delayed timer** (`del.delay`) | Runs child effects after a delay, optionally repeating at a fixed interval. | `seconds` `0.1..10 s`, `repeat` `0..20`, `interval` `0.1..10 s` | Step clear of the anchored area or time defensive blocks for the delayed pulse. |
| **First-hit stop** (`hit.first`) | Stops a line shot at the first matching unit it touches (default rule). | No numeric levels (`del.line.affects` chooses which classes block) | Stand behind allied Drones or high-Chassis frontline tanks. |
| **Piercing shot** (`hit.pierce`) | Lets a line shot pass through up to `max` units with per-unit `falloff`. | `max` `2..24`, `falloff` `0.1..1` | Sidestep the line or intercept with a projectile barrier; standing behind targets still reduces damage when `falloff < 1`. |
| **Returning shot** (`hit.return`) | Pierces to max range, reverses back toward the owner, and triggers `rch.catch` if caught. | `max` `1..24`, `factor` `0.1..2` | Sidestep the return line as the caster moves, or zone the caster away from catching it. |
| **Bouncing shot** (`hit.bounce`) | Ricochets as a real projectile from each hit unit toward the nearest unhit unit within `bounceRange`. | `bounces` `1..6`, `bounceRange` `2..12 m`, `falloff` `0.3..1` | Keep further than `bounceRange` from teammates/Drones, block with walls or projectile barriers, or dodge the first shot. |
| **Sticky latch** (`hit.stick`) | Attaches the line's `onEnd` payload to the first unit hit and detonates at its live position after a fuse delay. | `delay` `0.5..5 s` | Cleanse (`scope: all`) removes the bomb early; stasis/shields absorb the blast; allies separate from the carrier. |

---

## 3. Activation Modes, Triggers, Conditions & Stacks

| Our name | What it does | Levels | Counterplay |
|---|---|---|---|
| **Active cast** (`act.active`) | Manual cast spending a charge and runtime cost, releasing after an optional wind-up. | `castTime` `0..3 s` | Stun, knock-up, or push interrupts wind-ups (charge and cost stay spent); silence prevents casting. |
| **Channelled cast** (`act.channel`) | Sustained cast holding the Operative still while running start, periodic tick, and completion payloads. | `seconds` `0.5..10 s`, `interval` `0.25..5 s`, `breaksOnDamage` (`on`/`off`) | Hard CC, knockback, pull, or any damage (when `breaksOnDamage` is on) cancels the channel and denies `onComplete`. |
| **Toggle state** (`act.toggle`) | Switches an ongoing effect on or off while draining per-second upkeep; toggles in the same `group` are mutually exclusive. | `group` (key), plus upkeep `res.cost` | Force the owner out of Bandwidth/Energy or burst them; `act.toggle` shuts off automatically when upkeep runs dry or on death. |
| **Passive Daemon** (`act.passive`) | Runs with no manual input via an always-on `standing` slot, a `trigger`, or both. | Uses optional `act.charges` and `res.cost` | `cc.break` suspends all passive Daemons for its duration; triggering Daemons can be denied by avoiding their trigger condition. |
| **Charge bank** (`act.charges`) | Stores up to `max` uses refilled by one or more recharge sources (new Programs start empty). | `max` `1..10` | Punish the caster immediately after stored charges are spent. |
| **Recast window** (`act.recast`) | Unlocks follow-up cast stages within a time window without spending another charge or cost. | `window` `0.5..15 s` | Kite, stun, or silence the caster until `window` expires so follow-up stages are lost. |
| **Recast stage** (`act.stage`) | Adds one follow-up cast payload inside `act.recast`. | Payload blocks inside the stage | Track the recast window and hold defensive blocks for the stronger follow-up stage. |
| **On-attack-hit trigger** (`trg.on_attack_hit`) | Fires on basic attacks (and on Program hits weighted by `proc`), every `every` hits, with bounded `chain` re-entry. Hostile effects land on the unit hit; helpful effects (shield, heal) on the owner. | `every` `1..20`, `chain` `0..20`, `affects` | Blind, disarm, evasion, kiting out of attack range, or `cc.break`. |
| **On-damage-taken trigger** (`trg.on_damage_taken`) | Retaliates against enemy attackers when the owner takes damage from matching sources (never loops on reflect/DoT/structures). Helpful effects in it (shield, heal) land on the owner. | `sources`, `affects` | Switch to non-matching damage sources (e.g. Programs against basic-attack thorns), use DoTs, or apply `cc.break`. |
| **Periodic timer trigger** (`trg.periodic`) | Fires aimless effects around or on the owner on a fixed interval while alive. | `seconds` `0.25..120 s` | Track the rhythm and step outside its area before each pulse, or apply `cc.break`. |
| **On-kill / takedown trigger** (`trg.on_kill`) | Fires on a kill, takedown (kill or assist), or last hit, running at the owner or the victim's death spot. | `on` (`kill`/`takedown`/`last_hit`), `at` (`self`/`victim`), `affects` | Deny takedowns, step clear of dying units when `at: victim`, or apply `cc.break`. |
| **On-death trigger** (`trg.on_death`) | Fires aimless effects at the owner's corpse when slain (skipped if death is prevented by `def.revive`). | Payload blocks inside `effects` | Step clear of the dying Operative or absorb the death burst with shields/stasis. |
| **On-cast trigger** (`trg.on_cast`) | Fires on every `every`-th active, channel, or toggle cast (natural partner for empowered `del.attack` follow-ups). | `every` `1..6` | Silence or hard CC stops active casts; kite empowered follow-ups; `cc.break` suspends the trigger. |
| **On-Program-hit trigger** (`trg.on_program_hit`) | Fires on the target whenever a direct active Program lands (never loops on DoTs or Daemons). Helpful effects in it (shield, heal) land on the owner. | `every` `1..10`, `affects` | Dodge or spell-shield the active Program, or apply `cc.break`. |
| **Low-Integrity trigger** (`trg.low_health`) | Fires on the owner when damage drops Integrity to or below `below` share (requires `act.charges`). | `below` `0.1..0.6` | Execute past the threshold, burst through the shield, track its long cooldown, or apply `cc.break`. |
| **Deterministic rate trigger** (`trg.chance`) | Adds `pct` per matching event (`attack`, `program_hit`, or `damage_taken`) and fires whenever the accumulator reaches `1` (zero randomness). Helpful effects in it (shield, heal) land on the owner. | `on`, `pct` `0.05..0.95`, `affects` | Predictable cadence (e.g. `25 %` = every 4th event) shown via weapon charge; counter the underlying event or apply `cc.break`. |
| **Integrity threshold condition** (`cnd.hp`) | Runs `then` when target or owner Integrity share is below or above a threshold, else `else`. | `who` (`target`/`self`), `below` `0.01..1`, `above` `0..0.99` | Heal or shield above execute thresholds, or poke a full-HP bonus holder before committing. |
| **Time-in-state condition** *(partial)* (`cnd.time_in_state`) | Runs `then` when the owner has been `undamaged`, `still`, or `inCover` for `seconds`, else `else`. | `state`, `seconds` `0.5..60 s` | Poke to reset `undamaged`, force movement to reset `still`, or ward/contest cover. *(Only owner states exist today.)* |
| **Distance condition** (`cnd.distance`) | Runs `then` when the target stands closer than `below` or farther than `above` from caster/origin. | `from`, `below` `1..30 m`, `above` `1..30 m` | Dive inside long-range sweet spots or kite outside point-blank thresholds. |
| **Isolation condition** (`cnd.isolation`) | Runs `then` when the target has no living allied Operative or Drone within `radius`. | `radius` `2..12 m` | Stand beside allied Drones or teammates to break isolation. |
| **Facing condition** (`cnd.facing`) | Runs `then` when the target faces away (`behind`), toward (`front`), or directly at the caster (`facing_caster`). | `relation` | Turn to face backstabbers or turn away from gaze effects. |
| **Line-of-sight condition** (`cnd.line_of_sight`) | Runs `then` when a straight line from caster/origin to target is clear of map walls. | `from` (`caster`/`origin`) | Duck behind a map wall to break line of sight. |
| **Terrain condition** (`cnd.terrain`) | Runs `then` when target or owner is inside cover or within `radius` of a wall. | `who`, `near` (`wall`/`cover`), `radius` `0.5..4 m` | Fight in open lane space away from walls and cover patches. |
| **Target status condition** (`cnd.target_status`) | Runs `then` when the target carries a matching status category (`cc`, `slow`, `stun`, `root`, `dot`, `shield`, `vulnerable`, `heal_reduction`, `any_debuff`). | `status` | Cleanse or wait out the priming debuff before re-engaging. |
| **Stacks & marks** (`stk.stack`) | Adds decaying stacks on target or self up to `max`, firing `onAdd`, consuming at `threshold` (`onThreshold`), or detonating all stacks (`op: consume` with `onConsume`). | `key`, `on`, `op`, `add` `1..10`, `max` `1..99`, `seconds` `0.5..120 s`, `threshold` `1..99` | Disengage so stacks expire before `threshold` or detonation; `def.cleanse` (`scope: all`) strips enemy marks. |

---

## 4. Recharge Sources, Runtime Costs & Cooldown Tools

Multiple recharge sources can be combined on a single Program's `act.charges`.

| Our name | What it does | Levels | Counterplay |
|---|---|---|---|
| **Time recharge** (`rch.time`) | Restores one charge every `seconds` automatically (including while dead). | `seconds` `0.5..600 s` | Punish the cooldown window immediately after a cast; highest Credit cost per cast. |
| **Hit recharge** (`rch.hit`) | Restores one charge per `count` direct hits landed on matching classes with attacks, Programs, or both. | `count` `1..100`, `classes`, `with` (`attack`/`program`/`any`) | Kite, dodge, blind, or deny wave access to starve recharge. |
| **Last-hit recharge** (`rch.last_hit`) | Restores one charge per `count` killing blows on matching classes (own Drones count as denies). | `count` `1..100`, `classes` | Deny enemy Drones and contest wave clear. |
| **Takedown recharge** (`rch.takedown`) | Restores one charge per `count` kills or assists on enemy Operatives. | `count` `1..100` | Avoid feeding early kills and peel low-Integrity teammates. |
| **Damage-taken recharge** (`rch.damage_taken`) | Restores one charge per `amount` of Integrity damage taken from matching classes (including shielded damage). | `amount` `10..5000`, `classes` | Ignore or CC the tank instead of poking it needlessly. |
| **Distance recharge** (`rch.distance`) | Restores one charge per `metres` walked on foot (dashes, blinks, and pushes do not count). | `metres` `5..2000 m` | Root, slow, or force stationary fights to stall charging. |
| **Standing-still recharge** (`rch.still`) | Restores one charge per `seconds` spent standing completely still while alive. | `seconds` `0.5..120 s` | Force movement with ground telegraphs, zones, or knockbacks. |
| **Cover recharge** (`rch.cover`) | Restores one charge per `seconds` spent inside a cover patch. | `seconds` `0.5..120 s` | Ward cover, fight in open lanes, or flush the enemy out with AoEs. |
| **Catch recharge** (`rch.catch`) | Restores one charge per `count` catches of the Program's own returning shot (`hit.return`). | `count` `1..10` | Zone or CC the caster off the return line so the shot misses them. |
| **Runtime cost** (`res.cost`) | Discounts a Program's Credit price by adding per-use (or toggle upkeep) Bandwidth, Energy, Integrity, or Credit costs. | `bandwidth` `0..1000`, `energy` `0..500`, `integrity` `0..2000`, `credits` `0..2000` | Force extended fights to drain pools or punish Integrity self-spend (Integrity cost cannot kill). |
| **Recharge & regen boost** (`st.boost`) | Multiplies Bandwidth/Energy regeneration or all Program recharge source fill speeds by a share. | `stat` (`resourceRegen`/`recharge`), `amount` `0.01..5`, `seconds` `0.5..600 s` | Wait out timed boosts or punish the high Credit cost; cannot bypass charge caps or runtime costs. |
| **Cooldown reduce** (`cd.reduce`) | Adds flat time-recharge seconds or a direct charge fill fraction to self, other Programs, or all Programs. | `scope` (`self`/`others`/`all`), `seconds` `0..120 s`, `fill` `0..1` | Track refreshed windows and silence/CC before the reset loop snowballs. |

---

## 5. Damage, Scaling & Amplification

Every damage, heal, and shield `Amount` exposes levellable **flat** base value plus **7 scaling terms**: `weaponPower` (`%`), `compute` (`%`), `maxIntegrity` (`%`), `plating` (`%`), `firewall` (`%`), `perStack`, and `perMetre`. Every Program also exposes its levellable **`proc`** share (`0..1`) controlling how strongly its hits trigger on-hit Daemons.

| Our name | What it does | Levels | Counterplay |
|---|---|---|---|
| **Direct damage** (`dmg.direct`) | Deals Kinetic, Tech, or Override (true) damage from an `Amount` plus optional `% max`, `% current`, or `% missing` target Integrity. | `amount`, `type`, `pctOf`, `pct` `0..0.5`, `pctCap` `0..5000` | Plating (Kinetic), Firewall (Tech), Integrity/shields/invulnerability/stasis (Override), and dodging deliveries. |
| **Damage over time** (`dmg.dot`) | Deals periodic Kinetic, Tech, or Override ticks (with optional `%` target Integrity); refreshes rather than stacking and never triggers on-hit Daemons. | `amount`, `seconds` `0.5..20 s`, `interval` `0.25..2 s`, `type`, `pctOf`, `pct` `0..0.2`, `pctCap` `0..1000` | Healing, shields, regeneration, or `def.cleanse` (`scope: all`). |
| **Execute** (`dmg.execute`) | Instantly kills an Operative, Drone, or neutral at or below `threshold` Integrity share (deals Override equal to HP + shield; ignores structures). | `threshold` `0.02..0.5` | Heal above threshold, or survive with `def.health_floor`, `def.invulnerable`, `def.stasis`, or `def.revive`. |
| **Damage echo** (`dmg.echo`) | Marks a unit (one active mark per caster per target), recording post-mitigation Integrity damage taken from owner (or whole team) and detonating a share plus flat damage on expiry. | `seconds` `1..8 s`, `pct` `0.1..0.6`, `flat` `0..300`, `type`, `from` (`owner`/`team`) | Shields/stasis/invulnerability during the mark deny buildup; `def.cleanse` (`scope: all`) removes the mark early; reactive defences block detonation. |
| **Vulnerability** (`st.vulnerable`) | Amplifies all incoming damage taken by the target after mitigation (strongest applies; also usable inside `del.self` as a price-lowering drawback). | `pct` `0.05..1`, `seconds` `0.5..20 s` | Disengage during the debuff, absorb with shields/stasis, or cleanse (`scope: all`). |
| **Heal reduction** (`st.heal_reduction`) | Cuts incoming heals, life drain, and natural regeneration by `pct` (capped at `85 %`; shields and base fountain regen unaffected). | `pct` `0.1..0.8`, `seconds` `1..15 s` | Rely on shields instead of heals, disengage until expiry, or cleanse (`scope: all`). |
| **Stat buff** (`st.buff`) | Temporarily (or permanently in a passive/toggle) raises Weapon power, Compute, Plating, Firewall, Fire rate, or Integrity regen, optionally per stack. | `stat`, `amount` `0..1000`, `perStack` `0.01..500`, `seconds` `0.5..60 s` | Wait out timed buff windows or apply opposing stat debuffs. |
| **Stat debuff** (`st.debuff`) | Temporarily lowers a target's Weapon power, Compute, Plating, Firewall (floors at 0), Fire rate, or Integrity regen, optionally per stack. | `stat`, `amount` `0..1000`, `perStack` `0.01..500`, `seconds` `0.5..30 s` | Cleanse (`scope: all`), spell shield, or disengage until expiry. |

---

## 6. Control

Hard controls share the core's control-fatigue diminishing rule when active; every reducible control is shortened by Control resilience (`resilience`).

| Our name | What it does | Levels | Counterplay |
|---|---|---|---|
| **Slow** (`cc.slow`) | Cuts movement speed by `pct` (strongest slow applies; multiplies with haste). | `pct` `0.05..0.9`, `seconds` `0.1..10 s` | Haste, dashes/blinks, Control resilience, or cleanse. |
| **Root** (`cc.root`) | Stops walking and ground mobility casts (dashes/leaps) while leaving attacks, non-mobility casts, and blinks usable. | `seconds` `0.1..6 s` | Still attack, cast defensive spells, blink out, cleanse, or cut with resilience. |
| **Stun** (`cc.stun`) | Blocks movement, attacks, and casts, interrupting wind-ups and channels; can scale longer with shot travel distance (`perMetre`). | `seconds` `0.1..5 s`, `perMetre` `0..0.5 s/m`, `maxSeconds` `0.1..6 s` | Self-cleanse (`def.cleanse`), spell shield, Control resilience, or dodging long-range shots. |
| **Knock-up** (`cc.airborne`) | Stun-strength airborne lock that ignores Control resilience and cannot be cleansed. | `seconds` `0.1..2.5 s` | Spell shield, untargetability, stasis, or dodging the delivery before impact. |
| **Knockback** (`cc.knockback`) | Pushes a unit away from the delivery origin, interrupting wind-ups and channels (stopped by walls; leaps ignore pushes). | `distance` `0.5..12 m`, `speed` `5..60 m/s` | Chassis size reduces push distance (`0.5 / radius`); spell shield, stasis, or leaps bypass it. |
| **Pull** (`cc.pull`) | Pulls a unit toward the caster or delivery origin, stopping `gap` metres short and at walls. | `to` (`caster`/`origin`), `distance` `0.5..30 m`, `gap` `0..5 m`, `speed` `5..80 m/s` | Dodge or body-block the hook, resist distance with Chassis size, or block with spell shield/stasis. |
| **Silence** (`cc.silence`) | Blocks Program casts (toggles may still switch off; does not break active channels); also usable inside `del.self` as a drawback. | `seconds` `0.5..15 s` | Basic attacks, walking, and passive Daemons keep working; self-cleanse and resilience counter it. |
| **Taunt** (`cc.taunt`) | Forces the target to walk toward and basic-attack the caster, unable to cast Programs or issue orders (works on camp monsters within camp leash and the marching Wrecker mech, capped at 2 s; pit Wrecker and Relay excluded). | `seconds` `0.25..4 s` | The caster absorbs the target's basic attacks (risky against weapon carries); cleanse, spell shield, and resilience counter it. |
| **Fear** (`cc.fear`) | Forces the target to flee directly away from the caster while slowed, unable to attack or cast (works on camp monsters within camp leash and the marching Wrecker mech, capped at 2 s; pit Wrecker and Relay excluded). | `seconds` `0.25..4 s`, `slowPct` `0..0.75` | Cleanse, spell shield, and resilience counter it; poor positioning pushes the target to safety. |
| **Charm** (`cc.charm`) | Forces the target to walk directly toward the caster while slowed, unable to attack or cast (works on camp monsters within camp leash and the marching Wrecker mech, capped at 2 s; pit Wrecker and Relay excluded). | `seconds` `0.25..4 s`, `slowPct` `0..0.75` | Cleanse, spell shield, resilience, and dodging/body-blocking the delivery. |
| **Blind** (`cc.blind`) | Causes all basic attacks from the target to miss (zero damage, no on-hit Daemons). | `seconds` `0.5..6 s` | Active Programs still land normally; cleanse and resilience counter it. |
| **Disarm** (`cc.disarm`) | Prevents the target from launching basic attacks while leaving movement and Program casts open. | `seconds` `0.5..6 s` | Cast active Programs, walk to safety, cleanse, or cut with resilience. |
| **Sleep** (`cc.sleep`) | Disables movement, attacks, and casts until expiry or the first point of Integrity damage taken. | `seconds` `0.5..6 s` | Any Integrity damage (even stray Drone fire or DoT ticks) wakes the unit immediately; cleanse and resilience also apply. |
| **Suppress** (`cc.suppress`) | Total lockdown that ignores Control resilience and blocks self-cleanse. | `seconds` `0.25..3.5 s` | Spell shield or untargetability before impact; teammates can interrupt or kill the caster. |
| **Ground** (`cc.ground`) | Blocks every mobility Program (dash, leap, blink, teleport, grapple, swap, portal) while leaving walking, attacks, and combat casts open. | `seconds` `0.5..8 s` | Walk out of the area, fight back with non-mobility Programs, cleanse, or cut with resilience. |
| **Tether** (`cc.tether`) | Links target to caster or origin; if the target stays inside `breakRange` for `seconds`, `onHold` fires. | `to`, `seconds` `0.5..5 s`, `breakRange` `2..16 m` | Sprint, dash, or blink outside `breakRange` (or kill the caster when anchored to `caster`) to snap it harmlessly; cleanse removes it. |
| **Polymorph** (`cc.polymorph`) | Prevents basic attacks and Program casts while slowing movement (target retains free walking control). | `seconds` `0.25..4 s`, `slowPct` `0.1..0.75` | Walk behind cover or teammates to dodge follow-up skillshots; cleanse, spell shield, and resilience counter it. |
| **Break** (`cc.break`) | Suspends all of the target Operative's passive Programs (Daemons), pausing both standing bonuses and triggers. | `seconds` `0.5..10 s` | Body Augments, basic attacks, and active Programs keep working normally; cleanse and resilience counter it. |

---

## 7. Protection & Sustain

| Our name | What it does | Levels | Counterplay |
|---|---|---|---|
| **Shield** (`def.shield`) | Grants temporary extra Integrity absorbing all damage types after mitigation (oldest shield spent first; reserves Program price while live). | `amount`, `seconds` `0.5..20 s` | Wait out the shield window, switch targets, or execute through it once Integrity is below threshold. |
| **Heal** (`def.heal`) | Restores Integrity immediately (`seconds: 0`) or over `0.5..20 s` (never above maximum; cannot heal structures). | `amount`, `seconds` `0` or `0.5..20 s` | Heal reduction (`st.heal_reduction`) and burst damage. |
| **Life drain** (`def.lifesteal`) | Heals for a share of post-mitigation damage dealt from chosen sources (basic attacks, Programs, Daemons, DoTs; capped at `80 %`; ignores structures). | `pct` `0.02..0.5`, `sources`, `seconds` `0.5..60 s` | Heal reduction, blind/disarm/evasion, high Plating/Firewall (cuts post-mitigation drain), and CC stopping damage output. |
| **Spell shield** (`def.spell_shield`) | Negates every effect of the next `charges` hostile Program or Daemon activations hitting the unit. | `charges` `1..3`, `seconds` `0.5..15 s` | Basic attacks do not pop it; strip it with a cheap poke Program before committing hard CC or burst. |
| **Cleanse** (`def.cleanse`) | Strips hostile CC (or all debuffs at `scope: all`) with optional follow-up CC immunity; self-usable while stunned, silenced, or rooted. | `scope` (`cc`/`all`), `immuneSeconds` `0..3 s` | Never removes knock-ups, suppresses, or stasis; bait it out then chain follow-up control during its cooldown. |
| **Stasis** (`def.stasis`) | Freezes the unit invulnerable and untargetable in place, dropping homing shots and cancelling casts/displacements. | `seconds` `0.5..5 s` | Immobilises the user in a known spot so enemies can surround it and time traps, zones, or skillshots for the exact end tick. |
| **Invulnerable** (`def.invulnerable`) | Blocks all incoming damage (including Override and executes) while letting the unit move and fight freely. | `seconds` `0.25..5 s` | All crowd control (stuns, roots, slows, silences, knockbacks) still lands normally to lock down or disengage until expiry. |
| **Untargetable** (`def.untargetable`) | Drops in-flight homing projectiles and evades new attacks, skillshots, and area hits for a brief window. | `seconds` `0.25..4 s` | DoTs and tethers already attached keep ticking; track movement and punish the instant it ends. |
| **Damage reduction** (`def.damage_reduction`) | Cuts incoming Kinetic and Tech damage after armour mitigation (flat reduction applied before percentage reduction, floored at `15 %` of post-armour damage so hits still land combat hooks). | `pct` `0..0.75`, `flat` `0..150`, `seconds` `0.5..15 s` | Override (true) damage ignores it completely; wait out the duration or switch targets. |
| **Health floor** (`def.health_floor`) | Prevents Integrity from falling below `minPct` share (at least `1`), surviving even executes. | `minPct` `0.01..0.35`, `seconds` `1..8 s` | Target still drops to the floor and takes full CC; stun, kite, or leave a DoT ticking to finish it when the floor expires. |
| **Evasion** (`def.evasion`) | Causes incoming enemy basic attacks to miss (`hits = 0` for the full duration, or up to `hits` blocked attacks). | `seconds` `0.5..10 s`, `hits` `0..10` | Active Programs and areas bypass evasion completely; finite hit blocks are stripped quickly by Drones or rapid fire. |
| **Projectile barrier** (`def.projectile_block`) | Deploys a stationary or following barrier destroying incoming enemy Program projectiles (shots and homing casts; basic attacks are targeted and pass), optionally breakable after `integrity` absorbed. | `range` `0..12 m`, `radius` `1..6 m`, `seconds` `0.5..8 s`, `integrity` `0..2000` (`0` = indestructible), `follow` | Basic attacks, instant ground areas (circle, nova, cone, line area), and flanking bypass it; focus fire shatters finite barriers. |

---

## 8. Mobility

All mobility casts are blocked by `cc.ground`; ground dashes and leaps are also blocked by `cc.root`.

| Our name | What it does | Levels | Counterplay |
|---|---|---|---|
| **Dash** (`mob.dash`) | Rapidly moves the owner toward the aim, toward a target, or away from the aim (stopped by walls). | `distance` `1..15 m`, `speed` `10..60 m/s`, `toward` (`aim`/`target`/`away`) | Root, ground, knockback, temporary walls, or predictive skillshots along the dash line. |
| **Leap** (`mob.leap`) | Jumps over walls and units with travel time, immune to pushes/pulls while airborne. | `distance` `1..15 m`, `speed` `10..60 m/s` | Root or ground prevents takeoff; aim skillshots or traps at the visible landing point. |
| **Blink** (`mob.blink`) | Instantly teleports the owner toward the aim through walls and units (usable while rooted; homing shots keep following). | `distance` `1..15 m` | Ground, stun, or silence prevents casting; homing projectiles and DoTs stay attached. |
| **Haste** (`mob.haste`) | Temporarily raises movement speed by `pct` (strongest haste applies; multiplies with slows). | `pct` `0.05..1`, `seconds` `0.5..30 s` | Slows, roots, stuns, and targeted deliveries. |
| **Base teleport** *(partial)* (`mob.teleport`) | Relocates the owner to its home spawn point (behind a breakable channel, this is the innate Uplink). | `to` (`base` only) | Interrupt the channel or wind-up with damage or hard CC. *(Allied structures, Operatives, and wards as destinations are not built yet.)* |
| **Grapple hook** (`mob.grapple`) | Fires a hook that latches onto an enemy unit (or a map wall when `terrain` is on) and pulls the caster rapidly to impact. | `range` `3..20 m`, `width` `0.3..1.5 m`, `speed` `18..60 m/s`, `pullSpeed` `16..50 m/s`, `terrain`, `affects` | Dodge the hook, block with a projectile barrier, body-block with Drones, or ground/stun before latch. |
| **Return anchor** (`mob.return`) | Drops an anchor at the caster's position; recasting (or expiry when `auto` is on) snaps the caster back to it. | `seconds` `1.5..10 s`, `auto` (`on`/`off`) | Visible anchor status lets enemies camp the return spot, ground/stun the caster, or kill them before return. |
| **Phase swap** (`mob.swap`) | Instantly swaps positions with a targeted enemy, ally, marching Wrecker mech, or camp monster (when the caster stands inside the camp leash; pit Wrecker and Relay excluded). | Delivered via `del.target_enemy` / `del.target_ally` | Spell shield, CC immunity, stasis, untargetability, or grounding the caster blocks hostile swaps. |
| **Terrain pass** (`mob.terrain_pass`) | Lets the unit walk directly through walls and other unit bodies for `seconds`. | `seconds` `1..10 s` | Unit remains fully visible, targetable, slowable, and killable; snaps to nearest open ground if inside a wall at expiry. |
| **Carry ally** (`mob.carry_ally`) | Pulls a targeted allied Operative straight over walls and units to the caster's position. | `speed` `15..60 m/s` | Silence, stun, or ground the rescuer before cast, or punish both units at the destination. |
| **Warp portal** (`mob.portal`) | Opens a linked pair of ground portals between caster and target point; the pads arm after 0.5 s, carry Operatives across and stop nothing (`twoWay` / `bothTeams` optional; 2 s per-unit cooldown). | `range` `4..22 m`, `radius` `1..2.5 m`, `seconds` `4..20 s`, `twoWay`, `bothTeams` | Visible ground rings let enemies camp the exit or use a `bothTeams` portal; the pads arm only after 0.5 s; grounded units cannot enter. |

---

## 9. Vision & Stealth

All stealth, camouflage, disguise, remote vision, and smoke rules pass strict per-team fog filtering.

| Our name | What it does | Levels | Counterplay |
|---|---|---|---|
| **Reveal** (`vis.reveal`) | Forces a unit visible to the owner's team through fog, cover, stealth, camouflage, and disguise. | `seconds` `0.5..30 s` | Disengage until `seconds` ends, cleanse (`scope: all`), or spell-shield the delivery. |
| **Stealth** (`vis.stealth`) | Turns the unit invisible to normal enemy vision for a short combat window. | `seconds` `0.5..6 s` | Breaks instantly on attacking or casting; pierced by `vis.true_sight`, `vis.reveal`, `wld.sensor`, and enemy structures; untargeted skillshots and areas still hit. |
| **Camouflage** (`vis.camouflage`) | Long-duration stealth that hides the unit beyond `detectRadius`; spotted whenever an enemy Operative comes within `detectRadius`, and breaks on attacking or casting. | `seconds` `2..30 s`, `detectRadius` `3..10 m` | Spotted inside `detectRadius` or by structures, true sight, sensors, or reveal; breaks on attacking or casting. |
| **True sight** (`vis.true_sight`) | Grants finite-duration true sight revealing stealthed, camouflaged, cover-hidden units and hidden traps within `radius` (not allowed in standing or toggle-held slots). | `radius` `4..20 m`, `seconds` `1..20 s` | Stay outside `radius` or wait out the timed buff. |
| **Drone disguise** (`vis.disguise`) | Masks an Operative to enemies under a dedicated enemy-facing disguise handle with real melee, ranged, or siege Drone stats (hiding `attackCharge`, attached auras/sensors, and Program source attribution while rejecting true-alias target probes). | `as` (`melee`/`ranged`/`siege`), `seconds` `2..30 s` | Breaks immediately on taking any Integrity damage, attacking, or casting; pierced by `vis.reveal`; allies see the true Operative. |
| **Remote vision eye** (`vis.remote_view`) | Deploys a stationary destructible vision ward (`kind: "sensor", subtype: "ward"`) granting normal sight at a distant point, seeing inside the cover patch or brush it stands in. | `range` `2..35 m`, `vision` `4..18 m`, `seconds` `4..60 s`, `integrity` `50..500`, `maxActive` `1..4` | Visible whenever inside enemy sight (never hidden by cover), shootable with basic attacks, finite duration, and capped at `maxActive`. |
| **Orbiting sensors** (`wld.sensor`) | Standing passive/toggle drones orbiting the owner that see into cover and reveal hidden traps and stealth. | `count` `1..4`, `vision` `2..30 m`, `distance` `0.5..10 m`, `integrity` `1..5000`, `speed` `1..40 m/s`, `orbitSeconds` `1..120 s` | Visible and shootable in enemy sight whenever the owner is visible and undisguised (hidden while the owner is unseen or disguised), and not replaced until re-toggled/re-equipped. |
| **Holo decoy** (`wld.decoy`) | Spawns a walking holographic copy of the owner moving along the aim direction (presented as the owner's Operative to enemies, as a summon to allies), optionally firing `onDeath` when shattered or expired. | `distance` `2..16 m`, `seconds` `1..10 s`, `integrity` `50..1500` | Deals no basic-attack damage, takes full damage, expires after `seconds`, and can be cleared with attacks or AoE. |

---

## 10. Summons & Terrain

| Our name | What it does | Levels | Counterplay |
|---|---|---|---|
| **Hazard / aura zone** (`wld.zone`) | Persistent ground area (or owner-following aura when `follow` is on) pulsing its effects every `interval`. | `radius` `0.5..12 m`, `seconds` `0.5..60 s`, `interval` `0.25..5 s`, `follow`, `side`, `affects` | Walk out of the visible ground ring or disengage from the aura carrier; auras end on owner death. |
| **Ground trap** (`wld.trap`) | Arms after `arm` seconds and triggers on the first enemy touching it; optionally hidden outside `revealRange` and shootable when `integrity > 0`. | `range` `0..20 m`, `radius` `0.5..5 m`, `arm` `0.2..5 s`, `seconds` `5..300 s`, `revealRange` `0..14 m`, `maxActive` `1..10`, `integrity` `0..1000` | Spot with `wld.sensor`, `vis.true_sight`, or walking within `revealRange`, then destroy with basic attacks or skirt around it. |
| **Auto turret** (`wld.turret`) | Deploys a stationary destructible gun turret that automatically fires at nearby enemies. | `range` `1..12 m`, `attackRange` `3..12 m`, `integrity` `80..2000`, `amount`, `aps` `0.4..2.5 /s`, `seconds` `5..60 s`, `maxActive` `1..3` | Walk outside `attackRange`, focus-fire it down, or wait out `seconds`. |
| **Combat pet** (`wld.pet`) | Summons a mobile autonomous unit that follows the owner and attacks nearby enemies. | `integrity` `100..2500`, `moveSpeed` `3..8 m/s`, `attackRange` `1.2..7 m`, `amount`, `aps` `0.4..2.5 /s`, `seconds` `5..60 s`, `maxActive` `1..2` | Focus-fire or AoE the pet, kite past `moveSpeed`, or outlast `seconds`. |
| **Mirror clone** (`wld.clone`) | Creates a fighting illusion dealing `damageShare` of owner attack damage and taking `damageTakenMul` amplified damage. | `damageShare` `0.1..0.6`, `damageTakenMul` `1.5..3 x`, `integrity` `150..2000`, `seconds` `3..20 s` | Takes heavily amplified damage (making it easy to identify and burst down), deals reduced damage, and expires after `seconds`. |
| **Temporary wall** (`wld.wall`) | Raises a hard-light wall across the aim line. What it stops is bought: movement and projectiles, each for nobody, everyone or only the enemy team (breakable when `integrity > 0`). | `range` `2..16 m`, `width` `2..8 m`, `seconds` `1.5..8 s`, `integrity` `0..1000` (`0` = indestructible), `stopsMove` `none / all / enemy` (starts at `all`), `stopsShots` `none / all / enemy` (starts at `none`) | Leaps, blinks, portals, and `mob.terrain_pass` cross it; areas reach over it; basic attacks and stopped projectiles break finite-integrity segments. |
| **Arena enclosure** (`wld.enclosure`) | Raises a circular ring of temporary walls. What the ring stops is bought: movement and projectiles, each for nobody, everyone or only the enemy team (breakable pillars when `integrity > 0`). | `range` `0..14 m`, `radius` `2.5..6 m`, `seconds` `1.5..6 s`, `integrity` `0..1000` (`0` = indestructible), `stopsMove` `none / all / enemy` (starts at `all`), `stopsShots` `none / all / enemy` (starts at `none`) | Leaps, blinks, portals, and `mob.terrain_pass` escape the ring; areas reach over it; basic attacks and stopped projectiles shatter finite-integrity pillars. |
| **Ground pickup** (`wld.pickup`) | Drops an orb on the ground; the first matching Operative (`self`, `ally`, or `any`) walking onto it consumes it and runs `onPickup`. | `range` `0..14 m`, `radius` `0.8..2.5 m`, `seconds` `3..30 s`, `who` (`self`/`ally`/`any`) | Visible orb lets enemies zone the spot or steal `who: any` pickups. |
| **Smoke screen** (`wld.smoke`) | Deploys a vision-blocking cloud cutting sight lines passing through or into it. | `range` `0..16 m`, `radius` `2..6 m`, `seconds` `2..10 s` | Units inside the same cloud see each other; true sight, sensors, and reveal pierce it; untargeted skillshots and areas still hit inside. |
| **Holo brush** (`ter.brush`) | Grows a temporary cover patch hiding units inside from outside vision. | `range` `1..14 m`, `radius` `1.5..4 m`, `seconds` `10..60 s`, `maxActive` `1..3` | Stepping inside reveals everyone in the patch; true sight, sensors, and reveal pierce it. |

---

## 11. Signature Mechanics (Tier 3)

| Our name | What it does | Levels | Counterplay |
|---|---|---|---|
| **Reboot Core / Revive** (`def.revive`) | Places a timed revive buffer on an Operative (requires `act.charges` when placed in `act.passive`); lethal damage prevents death (no bounty, no death count, no `trg.on_death`), enters stasis for `delay`, and revives at `hpPct` Integrity. | `seconds` `2..10 s`, `delay` `1.5..3.5 s`, `hpPct` `0.3..0.7` | Wait out the revive window before dealing lethal damage, or surround the reviving Operative during the stasis delay. |
| **Trace Rewind** (`def.rewind`) | Rewinds the caster back `seconds` in time, restoring past position and Integrity (optionally keeping higher HP), cleansing debuffs, and dropping homing shots. | `seconds` `1..5 s`, `keepHigherHp` (`on`/`off`) | Silence, stun, suppress, or ground the Operative before casting; camp their previous trail; unusable while disabled or in stasis. |
| **Time Lock / Time stop** (`cc.time_stop`) | Opens a dome freezing every other unit inside (enemies stunned; allies in stasis when `alliesFrozen` is on) while the caster acts freely. | `range` `0..14 m`, `radius` `2.5..6 m`, `seconds` `1.5..4.5 s`, `alliesFrozen` | Spread outside `radius`, dash/blink out during cast wind-up, block with spell shield or CC immunity, cleanse it, or fire ranged attacks from outside the dome onto the caster. |
| **Phase Exile / Banish** (`cc.banish`) | Removes an enemy unit from play in hostile stasis (untargetable, invulnerable, unable to act), optionally running `onEnd` on return. | `seconds` `1..4 s` | Banished enemy is invulnerable while gone (blocks ally follow-up during the banish); spell shield and CC immunity block it; resilience shortens it. |
| **Signal Copy** (`frm.copy`) | Copies the enemy's last seen eligible Program cast into this slot for one cast within the hold window; copied Programs above `budget` add 25% of the excess as a runtime Credit surcharge on cast, and all spawned effects end when the hold window expires. | `budget` `200..3000 Credits`, `seconds` `4..20 s` | Bait with a low-impact spell before exposing an ultimate, stay out of sight when casting, block with spell shield, or disengage until the hold window expires. |
| **Target Redirect** (`cc.forced_attack`) | Makes an enemy Operative basic-attack their nearest visible allied Operative or Drone within range (basic attacks only; kill and assist credit go to the caster; never targets hidden allies). | `seconds` `0.5..3 s`, `radius` `2..12 m` | Spread out from allies, blind or evade the basic attacks, or use spell shield, resilience, or cleanse. |
| **Camp Command** (`msc.neutral_interaction`) | Temporarily commandeers a jungle camp monster (pit Wrecker and Relay excluded) to fight the commander's attack target or nearest visible enemy within camp leash; ends on commander death; enemy kills pay normal camp bounty and respawn. | `seconds` `2..12 s` | Step outside the camp leash, kill the monster for its normal camp bounty, or take down the commander. |
| **Combat stance** (`frm.stance`) | Asymmetric stat trade-off raising `gainStat` while sacrificing `tradeStat` (one active stance per Operative; toggleable or timed). | `gainStat`, `gainAmount` `5..120`, `tradeStat`, `tradeAmount` `5..120`, `seconds` `2..30 s` | Exploit the sacrificed stat (burst a glass-cannon stance or out-trade a defensive stance). |
| **Stat leech** (`st.steal`) | Drains a percentage share plus flat points of a target's stat (`weaponPower`, `compute`, `plating`, or `firewall`) and grants the stolen bonus to the caster. | `stat`, `pct` `0.05..0.3`, `flat` `0..60`, `seconds` `2..12 s` | Spell shield blocks the drain, cleanse (`scope: all`) strips the debuff on the target, or disengage until expiry. |
| **System reboot** (`cd.reset`) | Instantly restores `charges` full charges on every other equipped Program (excluding other `cd.reset` Programs). | `charges` `1..3` | Very steep Credit cost and long recharge; cannot reset itself or another `cd.reset` (no infinite loop); runtime costs still apply. |

---

## 12. Attack Passives & Ready-Made Starters

All **18 first-class passive Daemons** can be bought with one click, levelled on every defining parameter, scaled, modified, and sold back:

| Our name | What it does | Core levels | Counterplay |
|---|---|---|---|
| **Split Fire** (`splitfire`) | Every basic attack fires extra homing bolts at nearby enemies around the primary target. | `count` (`1..6`), `spread` (`1..12 m`), `share` (`0.1..1`), `speed`, `proc`, `amount` scaling | Spread past `spread`, fight away from waves, projectile barriers, blind/disarm/evasion, `cc.break`. |
| **Charged Arc** (`chargedarc`) | Walking and basic attacks charge up a jumping lightning chain released on the next attack hit. | `jumps` (`1..10`), `jumpRange` (`1..14 m`), `falloff`, `delay`, `rch.hit`, `rch.distance`, `maxCharges`, `amount` scaling | Watch the glowing weapon charge (`attackCharge`), spread past `jumpRange`, spell shield, `cc.break`. |
| **Blast Core** (`blastcore`) | Basic attacks detonate a Kinetic splash nova around every unit hit. | `radius`, `amount` + scaling | Spread out from the primary target, Plating, blind/evasion, `cc.break`. |
| **Siphon** (`siphon`) | Standing passive healing for a share of basic-attack damage dealt. | `pct` (`0.02..0.5`), `sources` | Heal reduction, blind/disarm/evasion, burst CC, `cc.break`. |
| **Sharp Shot** (`sharpshot`) | Every `every`-th basic attack lands a heavy critical strike (deterministic cadence). | `every` (`1..20`), `amount` + Weapon scaling | Watch weapon charge build across hits, Plating, blind/evasion, `cc.break`. |
| **Cryo Edge** (`cryo`) | Basic attacks slow the target's movement speed on hit. | `pct`, `seconds` | Haste, mobility casts, Control resilience, cleanse, `cc.break`. |
| **Overdrive** (`overdrive`) | Basic attacks stack temporary Fire rate ramps on the owner. | `max` stacks, `perStack` Fire rate, `seconds` | Disengage so stacks fall off, blind/disarm, `cc.break`. |
| **Breach** (`breach`) | Basic attacks stack Plating shred on the target. | `max` stacks, `perStack` Plating shred, `seconds` | Disengage before full shred stacks, cleanse (`scope: all`), `cc.break`. |
| **Reaper** (`reaper`) | Basic attacks execute low-Integrity enemies below a threshold. | `threshold` (`0.02..0.5`) | Heal above threshold, `def.health_floor`, stasis/invulnerability, `cc.break`. |
| **Barbed Plate** (`barbedplate`) | Reflects Tech damage (scaling with Plating) back onto enemies that hit the owner. | `amount` + Plating scaling, `sources` | Attack with Programs/DoTs instead of basic attacks, Firewall, `cc.break`. |
| **Orbiters** (`orbit`) | Standing passive orbiting Sensors that detect into cover, traps, and stealth. | `count`, `vision`, `distance`, `integrity`, `speed`, `orbitSeconds` | Shoot down the orbiting Sensors with basic attacks, or apply `cc.break`. |
| **Overclock** (`overclock`) | Standing passive accelerating all Program recharge sources. | `amount` (`0.01..5`) | High Credit investment; punish the lack of raw combat stats or apply `cc.break`. |
| **Beacon** (`beacon`) | Periodically pulses a Tech nova around the owner on a timer. | `seconds`, `radius`, `amount` + Compute scaling | Kite outside `radius` on the pulse rhythm, Firewall, `cc.break`. |
| **Siphon Cut** (`blight`) | Basic attacks inflict Heal reduction on the target. | `pct`, `seconds` | Shields instead of heals, cleanse (`scope: all`), `cc.break`. |
| **Safety Net** (`safetynet`) | Automatically pops an emergency shield when damage drops Integrity below threshold. | `below`, `amount` + Integrity scaling, `seconds`, recharge | Execute past threshold, burst through the shield, track cooldown, `cc.break`. |
| **Arc Surge** (`arcsurge`) | Casting an active Program empowers the next basic attack with bonus damage. | `every`, `count`, `window`, `amount` + Weapon/Compute scaling | Watch weapon charge glow after enemy casts, kite/blind/evade the follow-up auto, `cc.break`. |
| **Signal Burn** (`signalburn`) | Direct hits from active Programs ignite the target with `% max` Integrity burn over time. | `every`, `amount`, `pct`, `seconds`, `interval` | Dodge/spell-shield active Programs, healing/shields, cleanse (`scope: all`), `cc.break`. |
| **Bounty Surge** (`trophy`) | Scoring a takedown restores Integrity and grants a burst of movement haste. | `on`, heal `amount`, haste `pct` & `seconds` | Deny kills/assists, heal reduction, slows/roots, `cc.break`. |

Alongside those 18 passives, **48 active starters** cover every delivery shape and wave mechanic directly in one click (`needle`, `contact`, `ripple`, `buffer`, `stride`, `mend`, `sweep`, `pulse`, `beam`, `spark`, `field`, `snare`, `spellward`, `purge`, `stasis`, `ward`, `ricochet`, `sticky`, `echo`, `cloak`, `stalk`, `scanner`, `decoy`, `guise`, `sighteye`, `grapple`, `snapback`, `swap`, `phasewalk`, `rescue`, `gate`, `turret`, `hound`, `mirror`, `wall`, `cage`, `smoke`, `brush`, `revive`, `rewind`, `timestop`, `banish`, `stance`, `siphonstat`, `refresh`, `signalcopy`, `targetredirect`, `campcommand`).

---

## 13. Honest Status: What Is Only Partly Done

Everything above works in the deterministic rules core, is reachable through plus/minus catalogue steps, and passes unit, fog, determinism, and zero-free-step monotonicity tests. The following gaps and simplifications remain:

1. **Teleport destinations (`mob.teleport`, `status: "partial"`):** Only `to: "base"` is implemented. Teleporting to allied structures, allied Operatives, or deployed wards/objects is not built yet.
2. **Time-in-state condition (`cnd.time_in_state`, `status: "partial"`):** Only owner states (`undamaged`, `still`, `inCover`) are implemented. Target-side timers (time spent inside a zone or while tethered) are not built yet.
3. **Summons & remote eyes (`wld.turret`, `wld.pet`, `wld.clone`, `wld.decoy`, `vis.remote_view`):** All combat, fog, health, and pricing rules run in the core. Summons reuse the `drone` entity kind for allies (`subtype: "turret" | "pet" | "clone" | "decoy"`; enemies see `wld.decoy` and `wld.clone` masked as their owner's `operative`), while remote eyes (`vis.remote_view`) use `kind: "sensor", subtype: "ward"`. `wld.clone` fights autonomously around the caster rather than accepting separate manual micro-control orders.
4. **Temporary walls & enclosures (`wld.wall`, `wld.enclosure`):** Stop what their two bought properties say (`stopsMove`, `stopsShots`: nobody, everyone, enemy team only; spec v3 section 7) and destructible pillars can be broken by basic attacks and by the projectiles they stop, while A* route planning does not dynamically re-path around temporary walls yet (units stop/slide at the wall; leaps, blinks, portals, and `mob.terrain_pass` pass cleanly).
5. **Wall-slam triggers:** `cnd.terrain` detects whether a unit stands near a wall or cover at effect resolution time, whereas `cc.knockback` / `cc.pull` do not yet expose a separate mid-flight `onWallHit` child slot.
6. **Temporary cover brush (`ter.brush`):** Hides units inside from outside sight and obeys true-sight/sensor/reveal rules cleanly; rendered as a flat zone ring rather than a 3D bush mesh.
7. **Provisional pricing:** `133` newly introduced pricing coefficients in `content/pricing.json` are marked `"provisional": true` (listed via `provisionalCoefficients()`) as first-pass values awaiting multi-round league calibration.
8. **Safety & conservation invariants:** Full transaction, pricing, tick-isolation, fog, and hashing contracts are specified and verified in `docs/rules/invariants.md`.
9. **Images & audio of the blocks:** Minimal placeholder status glyphs, rings, and zone colours exist so matches remain legible; full visual, animation, and sound passes are separate work.

---

## 14. Deliberately Not Available — And Why

| Mechanic | Why it is excluded |
|---|---|
| **Randomness / dice-roll procs** | Ruled out in spec v3 §4: the core is strictly deterministic; critical strikes and rate triggers use exact cadence (`trg.on_attack_hit.every` and `trg.chance`'s carry accumulator). |
| **Credit creation or Credit amplification** | Ruled out in spec v3 §6: Programs may spend Credits as a runtime cost (`res.cost.credits`), never mint or amplify them. |
| **Shrinking body size below `0.5 m`** | `chassis` is grow-only (`0.50 m → 1.25 m`); shrinking hitboxes would be a pure dodge stat with no body-blocking trade-off. |
| **Buyable respawn timer reduction** | Respawn length is the match-pacing clock; with `sellRefund = 1.0` and shopping while dead, buying respawn speed at death and selling on respawn would be an instant exploit (death prevention lives in `def.revive`). |
| **Shopping outside base / while alive** | Spec v3 §6 ties purchasing and selling to base return tempo (or death). |
| **Buyable base fountain regen (`8 %/s`)** | Property of the base structure; universal body regens (`integrityRegen`, `bandwidthRegen`, `energyRegen`) are already buyable. |
| **Permanent cover-piercing body sight** | Would erase cover/brush counterplay globally; cover detection belongs in destructible `wld.sensor` and timed `vis.true_sight`. |
| **Changing basic-attack type (Kinetic), innate Uplink, mitigation constant (`100`), or build caps (`24` Programs / `120` nodes)** | Fixed core structural rules keeping builds readable and bounded. |
