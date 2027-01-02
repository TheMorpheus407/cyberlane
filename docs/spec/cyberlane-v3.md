# CYBERLANE, specification v3 (web)

This document is the working specification. It is a delta: where it says nothing, **v2 applies** (the earlier
full build specification, which is not part of this repository). Where v2 and this document disagree, this
document wins. Entries marked *(default)* were set during development for lack of a decision and stand until
one is taken.

## 1. What the game is

A browser MOBA without champions. Every Operative has the same regulation body. Everything that makes a player
different is bought during the match with Credits: Augments (stats) and Programs (abilities assembled from building
blocks). Automation is a supported way to play: players may script anything a human could do. The game is open
source including its assets and publicly playable.

**Naming rule.** Every block, starter Program, passive Daemon, shop label, code comment, and player-facing rule uses
original Cyberlane terminology. Names of other games, their characters, items, signature abilities, or trademarks are
forbidden across content, rules code, and documentation (generic genre terms such as stun, root, taunt, stealth,
blink, shield, or execute are fine). Enforced by automated scans in `packages/sim/test/naming.test.ts` and
`packages/league/test/recipes.test.ts`.

## 2. Changes against v2

| Topic | v2 | v3 |
|---|---|---|
| Platform | Unreal Engine 5.8, Linux and Windows clients | Browser. TypeScript throughout, three.js client, Node server |
| Language | not fixed | English only, text and voice |
| Teams | 5v5 | Team size is set by the mode. First modes: 4v4 on District, 1v1 and 2v2 on Backstreet |
| Map | one lane, no jungle, no neutral objectives | District: two lanes, alley jungle with neutral camps and buffs, trench with two contested objectives. Backstreet: one lane |
| Structures | three Defense Nodes per team, then the Core | Outer Node(s), then the Gate (tower and inhibitor in one, recharges), then an armed Core |
| Characters | one model for everyone | Ten standard characters with identical play and different looks, voices and stories. Skins later |
| Cooldowns | time | Charges with configurable recharge sources; time is one of them |
| Own drones | not attackable | Attackable with a modifier; a denied drone pays the enemy less |
| Latency | 30 Hz tick | 30 Hz tick plus command windows that equalise ping |
| Automation | one rule set | Four automation levels as modes; only "fully scripted" is ranked |
| Accounts | none | Anonymous passkeys, a skill rating, ownership records |
| Assets | free store assets, no generative services | Generated through Higgsfield, with provenance for every file |
| Visual style | open | Anime cel-shading, blue hour, "only gameplay emits light" |

Out of scope for now, but the data model must not block them: in-game shop, paid skins, real sponsors.

## 3. Modes and maps

Layouts and structure rules: `docs/maps/README.md`. A map is data (lanes, walkable areas, structures, camps, cover,
spawns); the rules core takes team size and map from the mode definition.

- **District (4v4):** two lanes with an outer Node and a Gate each per team. The Core is vulnerable only while at
  least one of its team's Gates is down. Jungle camps give Credits or a timed buff that drops as a pickup and can
  be stolen. Relay and Wrecker in the trench are contested by both teams.
- **Backstreet (1v1, 2v2):** one lane with outer Node, middle Node and Gate per team.
- **First wave.** The first Drone
  wave leaves at `30 s` on District and `26 s` on Backstreet, so that players reach their lane first: an
  Operative walks from its spawn to the middle of its lane in 24 to 26 s on District and 21 to 23 s on Backstreet
  (5 m/s), plus a few seconds. Later waves keep their rhythm, every 30 s from the first. Match time counts from
  the start of the clock, after every player has loaded (section 4).
- **Drones defend their Operatives** (the genre's call for help, as towers already answer it). When an enemy
  Operative damages an Operative
  (basic attack, Program or Daemon; a summon's hit counts for its owner, a redirected attack for its caster), every
  lane Drone of the victim's team that has the victim within its acquisition range (`8 m`, centre to edge) takes
  the attacker for `3 s`, renewed by every further hit, before its own order of targets (Drones, structures,
  Operatives). The call ends early when the attacker leaves the Drone's leash (acquisition range plus `4 m`), dies,
  or becomes untargetable, unseen or walled off; the Drone then picks its own target again or marches on from where
  it is, never back along the lane. A basic attack calls when it lands (it always lands, section 7). Hits on Drones
  and structures call nobody.
- Empty seats are filled by bots. Bots are ordinary script clients.
- Match length target: 20 to 30 minutes on District, 10 to 15 on Backstreet. *(default)*

## 4. Time, commands and fairness

- **Match start** (a loading screen, so that all players are in sync and the world can build up fully). After the
  start every human loads the match behind a loading screen (the map's
  key image, both teams with their figures, every player's progress) and reports ready once the world, the figures,
  their effect kits and the sounds are loaded and drawn once. The clock stands at tick 0 until every human is ready;
  a player whose loading moves on is waited for however large the download (the loading screen is there for
  that), one whose loading makes no progress for `60 s`, or is still loading after `10 min`,
  is not and joins when done, as after a reconnect; bots are ready at once. A server that is open to strangers waits
  less: `3 min` at most, and its `60 s` begin anew only with every further `5 %` of the loading. Whoever reconnects
  while the others still load starts again and is waited for once more, but only once in a match. A countdown of `3 s`
  follows, then the clock starts for everybody at the same moment. Commands before it are refused. *(default: the waits
  and the countdown)*
- The simulation advances in fixed ticks of 1/30 s.
- **Command windows:** commands take effect only at window boundaries. A window is 3 ticks (100 ms) in scripted
  modes and 8 ticks (267 ms) in the human mode *(default)*. Everything received within a window is applied at its
  end, in a deterministic order. Snapshots are sent once per window. The client shows the player's own movement
  immediately and corrects it when the server disagrees.
- The server validates every command against the rules: range, charges, costs, vision, state. It never sends a
  client anything its team cannot see. It cannot tell whether a command came from a hand or a script, and no command
  is refused for that; what it notes for its operator stands in section 5.
- No randomness in the rules *(default)*. Effects that other games roll for are expressed as "every N-th".
  Matches are replayable from seed, mode and the ordered command log.

## 5. Automation levels

| Level | Scripts may | Ranked |
|---|---|---|
| Human | nothing | no |
| Base scripts | shop and configure Programs, only where a human could | no |
| No movement | everything except movement commands | no |
| Fully scripted | everything | yes |

The level is a permission of the locked script package and is enforced by the official client. Only the last
level can be enforced against a modified client, which is why only it carries a rating. At the other levels the room
relies on its players: a server notes input that no hand produces for its operator, but takes no action on it and
misses whoever hides a script on purpose.

A manual command takes priority for one second only in the control it touched, leaving every other control of the
script active:

- **Movement** (`move`, `stop`, `attackMove`): holds script movement commands for one second and prevents out-of-range
  script attacks from starting a chase that would override the walk; in-range script attacks may still fire and the
  client resumes the player's standing walk order once the shot leaves.
- **Attack** (`attack`, `deny`): holds script attack commands for one second while leaving movement and Programs active.
- **Program slot** (`cast`, `cancel`): holds script casts and cancels for that single Program id for one second while
  other Program slots, movement and attacks continue.
- **Shop** (`quote`, `commit`): never pauses movement, attack or Program controls.
- Scripts inspect which controls are resting via `cyberlane.control()` (`hand` per domain and `handPrograms` per
  Program id). As section 4 states, the server validates every command uniformly against the match rules without
  distinguishing hand from script; automation levels and per-control manual priority are enforced by the official
  client's script host.

## 6. Economy

As v2 section 6, with these additions:

- Credits come from last hits on enemy Drones, kills, assists, structures, camps and passive income. Kill and assist
  bounties are fixed constants independent of the victim's build price, so selling gear cannot dodge bounty value.
- A Drone killed by its own team (deny) pays the enemy a reduced share *(default: 40 %)*.
- Programs do not create or amplify Credits *(default)*.
- Purchases and sales only in the own base or while dead, via the same atomic whole-build transaction.
- **Every numeric body stat is a purchasable Augment** (23 total: Weapon power, Fire rate, Attack range, Projectile
  speed, Critical strike, Lifesteal, Plating penetration, Firewall penetration, Integrity, Integrity regen, Plating,
  Firewall, Chassis size, Control resilience, Heal & shield power, Move speed, Vision range, Compute, Bandwidth,
  Bandwidth regen, Energy, Energy regen, Recharge haste). Chassis size grows only, from `0.5 m` up to `1.25 m`
  (capped so max-size Operatives stay in one connected walkable region on District's narrowest `4.0 m` passage while
  leaving room for a regulation Operative to squeeze past), bringing `+40` Integrity per level, hull reach on basic
  attacks and body-centred Programs, mass-weighted body-blocking, and displacement resistance, with its wider hitbox
  liability priced in. Control resilience (`0 %` to `50 %`) shortens reducible crowd-control durations while leaving
  airborne knock-ups and suppresses untouched. Critical strike (`0 %` to `100 %`) uses a deterministic carry
  accumulator (`1.75x` basic-attack damage on non-structures, zero randomness). Body lifesteal (`0 %` to `30 %`)
  heals from post-mitigation Integrity damage (`100 %` basic attacks, `50 %` direct Programs/Daemons, `33 %` DoTs,
  halved vs Drones, `0 %` vs structures, stacking with `def.lifesteal` up to `80 %` and countered by
  `st.heal_reduction`). Basic attack damage type remains Kinetic; match-pacing rules (respawn timer, shop reach in
  base/dead, base fountain regen, passive Credit rules, and cover-piercing sight) stay fixed.
- **Levels have no cap** (a player may keep buying one stat for good; it just gets more and more expensive).
  Every Augment can be bought level after level; a level adds its full
  step and the price of the build follows the stat by the same price function as before. The ranges named above
  and `maxLevel` in `content/balance.json` are reference ranges (what the balance was measured on), not caps.
  Where the simulation or a rule sets a limit, the value saturates smoothly towards it instead of the purchase
  being refused: Fire rate towards an attack every second tick (`15 /s`), Move speed towards half a metre a tick
  (`15 m/s`), Attack range and Vision range towards `30 m`, Lifesteal and Control resilience towards `80 %`, the
  penetrations towards `60 %`, Heal & shield power and Recharge haste towards `200 %`. Full steps hold up to the
  reference level and at least up to half of the room below the limit. Critical strike (`100 %`) and Chassis
  size (`1.25 m`) sit on their limit at the reference level; the shop offers no level that changes nothing. The
  only refusal left is the engineering limit of `999` levels. Bought amounts (damage, heal, shield, turret and
  pet damage) have no maximum either, for the base and for each scaling coefficient; the stat-scaled part of an
  amount stays tied to its base (five times the base plus `350`). Durations, radii, ranges, counts and shares of
  Programs keep their natural bounds: those are rules of the effect, not level caps.
- **Selling, downgrading, and complete reservations:** transitioning to a cheaper build refunds
  `floor(sellRefund * (P(old) - P(new)))` Credits (`sellRefund = 1.0` in `content/balance.json` *(default)*). Removing
  a Program or Daemon or stepping any stat or parameter down uses the same atomic transaction. Any unresolved effect
  that outlives its cast — queued events, delayed timers (`del.delay`), shots and homing missiles in flight, stuck
  fuses, tethers, zones, summons, wards, DoTs/HoTs, borrowed copies, and finite statuses spawned by active or standing
  Programs — reserves both its originating Program and the Augment levels snapshotted at cast time until every
  descendant has resolved. A Program cannot be sold, downgraded, or mechanically swapped for 45 seconds after its last
  use (`credits.usedProgramLockSeconds = 45`: covering active/channel/toggle casts, toggle-offs, triggered Daemon
  procs, standing passives acting outside base or in combat, and any live summon, zone, ward, projectile, status, or
  borrowed copy still active); pure in-place upgrades (`+`) remain allowed at exact incremental cost and inherit the
  remaining lock, and full `1.0` refund applies once the lock clears. `SelfView.programs[].sellLockedUntil` exposes
  each Program's exact unlock tick to clients and scripts. Bound commits verify `quote.refund` strictly (omitted
  `refund` checks as `0`). Rebuilding a Program under the same id keeps banked charges only on an unchanged or
  downgraded structural skeleton and resets charges on structural swaps. See `docs/rules/invariants.md`.

## 7. Programs

The vocabulary is the full block set derived from `docs/design/ability-survey.md` section 3 (**132 implemented blocks** across Tiers 1, 2 and 3; `docs/rules/buyable.md` lists every buyable stat, block, and passive along with the two partial blocks `mob.teleport` and `cnd.time_in_state`). Each block is one self-contained `BlockSpec` with dedicated resolver and price tests, organised in single-block or compact axis-family modules under `packages/sim/src/programs/blocks/`. Additions and rulings beyond v2:

- **Unified shop catalogue.** The rules core (`packages/sim/src/shop/`, data in `content/catalogue.json`) owns the
  single catalogue of steps up and down for every body stat, every non-inert numeric parameter and scaling term of
  every block, delivery shape switching (all hostile and friendly shapes plus world zones/traps and delayed wrappers),
  hit-rule switching (`hit.first`, `hit.pierce`, `hit.return`), activation mode switching (active, channel, toggle,
  recast, staged, passive triggers and standing), all nine recharge sources, condition wrappers, valid block
  additions/removals, active starters per shape, and first-class Daemons/attack passives. Every registered block in
  `BLOCKS` is reachable from the empty build using catalogue steps alone, and every deep build walks back down to empty
  returning exact starting Credits (at `sellRefund = 1.0`). Client, bots and Lua scripts all read this one catalogue.
- **Universal stat scaling.** Every `Amount` parameter (`dmg.direct`, `dmg.dot`, `def.heal`, `def.shield`,
  `wld.turret`, `wld.pet`) and every valued numeric parameter (DoT duration, slow strength and duration, hard-CC
  durations, buff and debuff amounts, reveal durations, summon Integrity, zone and area radii, cast ranges, etc.) may
  carry scaling from any of the 23 body stats (plus contextual `perStack` and `perMetre` on `Amount`), bought and
  levelled as catalogue steps on both starters and any added effect, clamped to natural parameter bounds, priced with
  the referenced stat and a monotonic scaling-potential floor, and exposed as structured multi-stat readouts on
  `ProgramCatalogue.values`. Starter Programs ship with initial scaling so stat purchases pay off immediately.
- **Charges and recharge.** Every Program holds up to N charges. One or more recharge sources restore them: time,
  hits, last hits, kills and assists, damage taken, distance walked, catching a returned object, standing still,
  time in cover. Each source names the target classes that count (enemy Operatives, enemy Drones, own Drones,
  neutrals, summons). Time is the most expensive source because it needs nothing.
- **Channels** are part of the vocabulary from the start.
- **Proc coefficient.** Every Program has a coefficient that scales how strongly it triggers on-hit effects, so
  that many small hits do not multiply on-hit Daemons for free.
- **Gaps closed** *(defaults)*: health floor, revive and rewind exist as expensive blocks; a revive prevents the
  death event, so no death reward is paid and owner-death triggers do not fire. "Break" suspends a target's passive
  Programs for a duration. Facing (last aim or movement direction) and line of sight are available as conditions;
  walls block line of sight, units do not. Wall collision during forced movement can trigger effects. Neutral camps
  are a target class.
- **Signal Copy (`frm.copy`)** borrows an enemy Operative's last equipped single-stage active or channel Program that
  the copier's team actually saw released (never fog-of-war casts, never disguised casts, never copies of copies, never
  another `frm.copy` Program) into this slot for one cast within a levellable hold window (`seconds` `4..20 s`). The
  copy uses the caster's stats, pays its normal cast costs, and is priced by a prepaid budget (`budget` `200..3000 Cr`)
  plus a `25 %` runtime Credit surcharge on cast for any incremental price exceeding `budget`. Every channel, status,
  projectile, delay, zone, ward, or summon spawned by the borrowed cast ends at or before the hold window expires, and
  the `frm.copy` Program remains reserved and sell-locked while the copy or any descendant lives.
- **Target Redirect (`cc.forced_attack`)** forces an enemy Operative for `0.5..3 s` to basic-attack their nearest
  allied Operative or Drone within `radius` (`2..12 m`) that the caster's team can see (never acquiring unseen
  stealthed or cover-hidden allies). Redirected attacks are basic attacks only (no empowered riders, split volleys,
  on-hit Daemons, or lifesteal); kill and assist credit, bounties, and tower aggression belong to the redirect caster.
  Subject to control fatigue, Control resilience, spell shield, and cleanse; ending or cleansing immediately clears
  the friendly target.
- **Neutral monster control (`msc.neutral_interaction` and forced-movement CC):**
  - **Camp Command (`msc.neutral_interaction`)** commandeers a jungle camp monster for `2..12 s` so it fights the
    commander's attack target or automatically acquires the nearest visible enemy Operative or Drone within its camp
    leash (crediting the commander on kills). Command ends immediately if the commander dies; if the enemy team kills
    a commandeered camp monster, they receive its normal camp bounty, buff drop, and respawn timer.
  - **Forced-movement CC and swaps on neutrals:** `cc.charm`, `cc.fear`, and `cc.taunt` work on jungle camp monsters
    (bounded by camp leash and capped at `2 s`) and on the marching Wrecker mech (`kind: "drone", subtype: "wrecker"`,
    capped at `2 s`); `mob.swap` works on camp monsters when the caster stands inside the camp leash and on the
    marching Wrecker mech.
  - **Objective boss exclusion:** the **pit boss Wrecker** (`kind: "neutral", campId < 0`) and the inert **Relay**
    remain immune to `msc.neutral_interaction`, `cc.charm`, `cc.fear`, `cc.taunt`, and `mob.swap` so global pit
    contests and shared-aggro boss rules cannot be bypassed by moving or flipping the objective without defeating it.
- **Field objects and what they stop** (does it stop? yes, no, or only the enemy team, which is expensive).
  Blocking is an effect one buys. A Wall (`wld.wall`) and an Enclosure (`wld.enclosure`) carry two
  properties with the same three states each:

  | Property | `none` | `all` | `enemy` |
  |---|---|---|---|
  | `stopsMove`: walking, dashes, pushes and pulls | passes | stops every team, the owner's included | stops every team but the owner's |
  | `stopsShots`: Program line, homing and returning shots (basic attacks are targeted and pass every wall) | pass | stops every team's, the owner's included | stops every team's but the owner's |

  The defaults are `all` and `none`: the wall as it was before the ruling, at the same price. An object with
  `none` twice is refused (it would do nothing). The price multiplies the object's base (seconds, size, reach,
  durability) by the sum of the two parts: movement `all` 1, `enemy` `stopsMoveEnemy`; projectiles `all`
  `stopsShotsAll`, `enemy` `stopsShotsEnemy` (`content/pricing.json`). `enemy` is the dear state of both, because it has no cost to its owner.
  What never depends on the state: leaps, blinks, portals and `mob.terrain_pass` cross a Wall; areas, novas, cones
  and targeted instant effects reach over it; melee hits are no projectiles; a Wall does not block sight; a
  projectile aimed at a segment reaches that segment. A stopped projectile is destroyed, and on a destructible
  object (`integrity` > 0) it wears the segment it hit by its damage (line and homing shots of Programs: 80,
  shots without damage: 50). Units do not plan routes around Program walls. A projectile barrier
  (`def.projectile_block`) is the fixed case (`none`, `enemy`) with a capacity instead of segments. Views carry
  both properties for every zone (`ZoneView.stopsMove`, `stopsShots`), so that a client and a script can tell
  what an object means for them.
- **Portal** (`mob.portal`): a pair of ground pads that stops nothing; bodies and projectiles of every team pass
  over them. The pads arm 0.5 s after the cast and then carry every Operative of the owner's team (with
  `bothTeams`: of every team, the cheaper state, since the enemy can use the door) that stands on a pad or
  steps onto it to the other pad, with 2 s before the same Operative is carried again. The caster is carried
  like anyone else: after the 0.5 s, if still on the entry pad. Grounded and hard-controlled Operatives are not
  carried. In the terms of the table above: a Wall decides whom it stops, a Portal decides whom it carries, and
  for both the state that serves only the owner's team is the dear one.
- **Homing and blinks** *(default)*: a targeted projectile follows its target through a dash or blink and is lost
  only when the target dies or becomes untargetable.
- **Fog** *(default)*: a projectile is visible to a team from the moment it is inside that team's vision. Being hit
  from the fog is the reward for the other side's vision control.
- **Basic attacks are targeted, not projectiles.** A basic attack that has been released
  always arrives: it follows its target and is not ended by distance, by the target leaving attack range or
  sight, by a dash or blink, or by the attacker's death. Only the target ends it: its death or removal, or its
  being untargetable or in stasis while the attack is under way. Nothing that treats projectiles applies to it:
  a projectile barrier (`def.projectile_block`) and Walls or Enclosures that stop shots let it pass, and it
  cannot be sidestepped. What still answers a basic attack are the effects bought against basic attacks as such
  (`def.evasion`, blind, disarm) and the target's protection. This holds for Operatives, Drones, summons,
  neutrals and structures alike. The extra bolts of Split Fire and every shot of a Program stay projectiles.
- **Concealment and acting from it** (an attack out of the brush makes the attacker visible for a while).
  An Operative that attacks (the release of a basic attack) or casts (from the start of
  the wind-up) is not hidden by cover or smoke for `2 s` from the release (`operative.revealAfterActSeconds` in
  `content/balance.json`), also when it stays where it is; a cast with a wind-up adds the wind-up to that time.
  Visible means: every enemy source that would see it on open ground sees it (range and walls still count). The
  Uplink is excepted: recalling from cover gives nothing away. Stealth and camouflage are not covered by this
  rule: acting ends them by itself. *(default: the length is long enough to answer the
  attack, short enough that cover keeps its value)*
- **What a team is told about its own concealment** (a player who walks into the brush must see that the figure
  becomes hidden). Views carry `hidden` for the own Operative (`SelfView.hidden`) and for every
  Operative of the own team (`EntityView.hidden`; always false for enemies): true while no enemy source sees it
  and it is stealthed or camouflaged, or stands in cover or smoke and is not exposed by an act. The own team so
  learns that some enemy sees the Operative (a Sensor, an enemy in the same patch, a reveal), never which source
  or where; that is the genre's convention for a figure in brush and the only thing it gives away.
- **A started basic attack goes through.** Range decides whether an Operative's
  basic attack starts; a started attack is released when the attack is ready and then arrives as above. It starts
  `7` ticks (`0.23 s`) before the attack is ready, or at once if it is ready already, so the cadence is unchanged;
  the client's wind-up animation plays inside that time. Until the release the Operative stands instead of
  following, and the target walking out of range or sight does not end it. Unreleased, it is ended only by the
  target (death, removal, untargetable, stasis), by a new order of the player (move, stop, attack-move, another
  target) and by anything that keeps the Operative from attacking (stun, disarm, its own Program wind-up, a push).
  An order given after the release ends nothing of the attack.
- **Whoever was attacking keeps attacking.** After a click on an enemy (the
  client sends the attack order with `keep`) or an attack-move the Operative stays in attack mode until the player
  orders something else; a script's attack without `keep` ends with its target as before. When its target is gone
  (dead, removed, out of sight, untargetable) it takes the next enemy in attack range by the attack-move rule (the
  nearest to the Operative; units and neutrals before structures; never own Drones or Sensors); with none in range
  it stands where it is and takes the next enemy that comes into range. An attack-move that reaches its point
  stays there in attack mode. A move order, a stop and an escape end attack mode; casting does not.
- **An escape ends the attack.** An Operative that leaves its place other than on foot or
  by a push or pull (dash, leap, blink, grapple, swap, return, rewind, portal, Uplink) drops its attack order
  and its attack-move; it stands where it lands until the player orders something, and nothing takes the old
  target up again. The one exception is a dash or grapple at the very unit under attack: closing in is no
  escape. A move or stop order ends an attack order as before; attacks already released arrive (they are
  targeted).
- **After a gap closer the figure stays where it ended** (it must not walk back after a gap closer towards a wall,
  away from the enemy). After a movement of its own Program (dash,
  leap, blink, grapple, swap, return, rewind) an Operative does only what it was told from that cast on: a walk
  order given before the cast ends as well, so nothing walks it back to a point clicked before. Orders given
  after the cast, in the same command window, during the wind-up or the movement, or later, count as always; a
  walk ordered then goes on from where the movement ended. Moved by others (carried, swapped, a portal), an
  Operative keeps its walk order. This replaces "a walk order stays in force" of the escape rule above.
- **Hard crowd control and protection rules** *(default)*: instant targeted hard CC is allowed and expensive; a
  wind-up lowers the price. Control fatigue (`controlFatigueSeconds = 6`) shortens rapid chained hard CC, and
  `cc.time_stop` respects spell shields, cleanse, and CC immunity. Flat damage reduction (`def.damage_reduction`)
  applies before percentage reduction with a `15 %` post-mitigation floor so Kinetic and Tech attacks always land
  combat hooks. Each caster holds at most one active `frm.stance` and one active `dmg.echo` mark per target, and
  `def.revive` inside `act.passive` requires `act.charges`.
- **Validation, isolation, and disguise privacy** *(default)*: `compileProgram` enforces a maximum block tree depth
  of `12`, homing missile speed `0` (instant) or `>= 5 m/s` (capped at `15 s` flight), `def.heal` HoT duration `0` or
  `>= 0.5 s`, no summon-spawning inside `onDeath`, no impossible `ownDrone`-only recharge sources, and pure
  self-cleanse eligibility for `usableWhileDisabled`. Runtime resolution isolates players with a per-seat tick budget
  (`2000` resolutions and `256` delayed timers per seat) plus per-node and per-seat entity caps. Disguised Operatives
  (`vis.disguise`) appear to enemies under a dedicated disguise handle matching real Drone archetype stats and reject
  true-alias target probes with `notVisible`.

## 8. Pricing

As v2: one price `P(E)` for the whole build; an upgrade costs `max(0, P(E_new) - P(E_old))` and a downgrade refunds
`floor(sellRefund * max(0, P(E_old) - P(E_new)))`. Principles added in v3:

- **Price everything as if played and countered perfectly.** No discount for needing fast hands.
- **Reliability is the main axis.** For a skillshot the price follows the distance within which a target moving at
  reference speed cannot leave its path in time (see `docs/architecture.md`, pricing). Targeted delivery is the
  limiting case. Attack range scales the standing weapon value super-linearly by reach; projectile speed adds a small
  lead/hit-timing premium; vision range is priced high on a convex curve; Integrity, Bandwidth and Energy
  regenerations are decoupled Augments priced by sustained fight/minute value.
- **Synergy is priced.** Crowd control raises the value of every skillshot in the same build; on-hit Daemons raise
  the value of multi-hit Programs; life drain (`def.lifesteal`) scales with the build's weapon DPS and matching
  Program output; scaling raises with the stat it scales from (`weaponPower`, `compute`, `maxIntegrity`, `plating`,
  `firewall`). Mobility is priced as a defence.
- **Recharge is priced by the highest rate reachable in play,** discounted by what the source demands and by how
  easily the opponent can deny it.
- **Strictly monotonic upgrades, no free steps, and no free power.** Every Program pays an additive base fee
  (`programFloor`) and carries zero negative cross-subsidy into other parts of the build (unused toggles and standing
  drawbacks can never lower total build price). Every levelled parameter moves `P(E)` strictly so that no upgrade step
  in the catalogue costs `0` Credits and no reversible downgrade refunds `0` Credits. Timed stat buffs feed fight-stat
  synergy (scaling, burst, `WP * FR`, and lifesteal), reactive cast/hit triggers read actual equipped cast/hit rates,
  conditions observe a cumulative floor with duplicate and tautology guards, and build-wide immunity, stealth, and
  revive uptimes carry steep convex surcharges. Full invariant contract: `docs/rules/invariants.md`.
- Reactive defences (stasis, spell shield, cleanse, revive) are priced as if always timed perfectly.
- Information (reveals, vision) is priced high *(default)*.

## 9. Characters and presentation

- Ten standard characters, owned by every player: `docs/characters/README.md`. Same starting hit area (`0.5 m`,
  growable in-match up to `1.25 m` via the Chassis size Augment), same starting stats, same animation slots. Looks,
  voice and lines differ. Rivalry lines are lore only.
- Team colour: ground ring, health bar and one LED element per character. Magenta rose and lime yellow are
  reserved for teams.
- Only gameplay-relevant things emit light. Scenery never covers or distracts from play.
- Program effects are drawn from components as flat vector holograms: shape shows geometry, pattern shows damage
  type, colour shows team.
- Program icons are illustrations chosen by a Program's main focus; they do not have to encode the definition.
- Brands and sponsored moments: `docs/world/brands.md`.

## 10. Accounts and matchmaking

- Identity is an anonymous passkey. No e-mail, no password. A second passkey can be added as a backup.
- Per account: a rating per mode and automation level, and ownership records (characters, later skins).
- Community servers keep their own accounts. A rough rating matches players of similar strength; bots carry
  ratings too.

## 11. Definition of complete

As v2 section 61 with the changes above, and in addition:

1. A match on District with eight seats, any mix of humans and script clients, runs to a destroyed Core.
2. The same match can be replayed from its log.
3. A headless league runs many bot matches faster than real time and reports dominant builds.
4. Each milestone has been played and found to be fun, or the milestone is not done.
