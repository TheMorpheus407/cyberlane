# @cyberlane/sim

The rules core of Cyberlane: a pure, deterministic simulation of a match. No I/O, no timers, no dependencies.
Milestone M1 (`docs/architecture.md`, section 9): a headless match that bots play to the end.
Milestone M3: Programs (building blocks, runtime, charges), the price function `P(E)` and whole-build
transactions. The sections on M3 are at the end of this file; the guide is `docs/design/programs.md`.

Read `docs/spec/cyberlane-v3.md` and `docs/architecture.md` first. This file describes what exists.

## Running it

Node 22.18 or newer runs the TypeScript sources directly (type stripping); there is no build step.

```
npm install                 # installs typescript, the only development dependency
npm test                    # all tests, Node test runner
npm run typecheck           # tsc, strict
npm run match -- --map district --mode 4v4 --seed 1
npm run match -- --map backstreet --mode 1v1 --seed 3
npm run replay -- packages/league/out/matches/district-4v4-seed1.log.jsonl
npm run batch -- --map district --mode 4v4 --seeds 1-10 --verify
npm run maps                # regenerates content/maps/*.json from tools/design/layout.py
```

- `match` plays one match with the mode's default bots as fast as the machine allows, prints a summary (match
  time, winner, Credits, kills, last hits, denies and camp kills per player, structure events with their times)
  and writes `<map>-<mode>-seed<n>.log.jsonl` and `.summary.json` to `packages/league/out/matches` (or `--out`).
  Exit code 0: a Core was destroyed. 2: the safety limit (`--max-minutes`, default 90) stopped the match, which
  counts as a failed run and is reported as such. 1: error.
- `replay` plays a command log again without bots and compares the state hash at every window boundary.
  Exit code 0: identical. 3: diverged (it names the window). 1: error.
- `batch` plays one match per seed and prints a table; `--verify` replays every log. Exit code 2 if a match
  failed or ended outside the target range (`--min`, `--max` in minutes).

Modes: `4v4` (District), `1v1` and `2v2` (Backstreet), `4v4-human` (District with the long command window).

## Layout

```
content/balance.json        starting numbers (metres, seconds)
content/modes.json          modes: maps, team size, window length, default bots, balance overrides
content/maps/*.json         maps, written by tools/design/export_maps.py from tools/design/layout.py

packages/sim/src
  content/data.ts           shapes of the JSON files
  content/rules.ts          balance -> tick-based rules, mode overrides
  context.ts                immutable side of a match: map, rules, grid, Drone routes
  types.ts                  world state: Entity, Player, World, DamageInstance
  world/grid.ts             0.5 m grid from capsules and discs, line of sight, nav clearance
  world/pathfind.ts         A* with integer costs and string pulling
  world/spatial.ts          bucket index over bodies
  world/entity.ts           entity creation, ids, per-team handles
  world/world.ts            initial world
  systems/step.ts           one tick, in a fixed order
  systems/commands.ts       command buffer and command windows
  systems/orders.ts         standing orders of Operatives (move, attack)
  systems/movement.ts       path following, separation, wall collision, stuck guard
  systems/targeting.ts      who may attack whom
  systems/combat.ts         basic attacks and projectiles
  systems/damage.ts         mitigation, damage instances, simultaneous resolution
  systems/death.ts          deaths, rewards, end of match
  systems/drones.ts         waves, target choice, lane routes
  systems/structures.ts     vulnerability order, Gate cycle, Core, tower target rule
  systems/jungle.ts         camps and neutrals
  systems/objectives.ts     M5: camp buffs and pickups, the Relay, the Wrecker and its mech
  systems/economy.ts        Credits and passive income
  systems/transaction.ts    the shop: whole-build transactions
  systems/respawn.ts        respawn, regeneration, base
  systems/vision.ts         vision per team
  systems/events.ts         events, filtered per team when they happen
  systems/hashState.ts      state hash
  view/view.ts              the filtered snapshot for a team or a player
  math/hash.ts, prng.ts     hashing; seeded generator for bots (the rules use no randomness)

packages/botclient/src      bot interface and the three default bots
packages/league/src         match loop, command log, replay, command line
```

## Using the core

```ts
const ctx = createContext(map, balance, mode);   // immutable: grid, routes, rules in ticks
const world = createWorld(ctx, seed);            // all mutable state
submitCommand(ctx, world, seat, command);        // buffered; returns the stamped envelope for a log
step(ctx, world);                                // one tick of 1/30 s
buildPlayerView(ctx, world, seat);               // what that player may know: snapshot and events
hashWorld(world);                                // 16 hex digits over everything that shapes the future
```

Everything mutable hangs off `World`. `MatchContext` is not changed after creation. Derived data (spatial index,
search buffers) lives in the world and is never hashed.

A tick, in order: on a window boundary apply the buffered commands; timers (respawns, camps, waves, Gate
recharge) and structure vulnerability; decisions of Operatives' orders, Drones, towers and neutrals, all reading
the vision of the previous tick; movement, separation and wall collision; projectiles fly and new attacks start;
all damage of the tick is applied together; deaths are resolved in id order; regeneration, income, pickups;
vision is recomputed from the final positions.

## Commands and windows

```ts
type Command =
  | { type: "move"; x: number; y: number }
  | { type: "stop" }
  | { type: "attack"; target: number; allowOwn?: boolean }   // target: a handle from the player's own view
  | { type: "commit"; build: { augments: Record<string, number> } };
```

Commands are buffered when they arrive and applied together at the next window boundary, seat by seat. Per seat
and window the latest movement command (`move`, `stop`), the latest action (`attack`) and the latest transaction
(`commit`) take effect, in that order. The window length comes from the mode: 3 ticks for scripted modes, 8 for
the human mode. A bot that answers a snapshot therefore acts one window later.

An Operative does nothing by itself. `attack` makes it close in and keep attacking until the target is no longer
a legal target. Own Drones are legal targets only with `allowOwn: true`.

## The bot interface

```ts
interface Bot {
  onWindow(view: PlayerView): Command[];
}
type BotFactory = (init: BotInit) => Bot;
```

`init` is what every player knows before the match: seat, team, the map, the balance numbers in effect, the
mode, the match seed and the role parameter (lane). `view` is the filtered snapshot of the window boundary with
the events of the window that just ended. Both are plain data and so are the commands, so the Lua host of M4 can
pass them as tables without any change to the rules core. A bot keeps its own memory between calls.

A view contains: `self` (the own Operative in full, Credits, build, whether a commit would be accepted),
`players` (kills, deaths, assists and builds of everyone; Credits, last hits and life state of allies only),
`entities` (everything the team sees right now except structures), `structures` (all of them: public state
always, Integrity only while seen) and `events`.

The three default bots (`packages/botclient`):

- **laner** walks its lane, last-hits, fights when the estimate is in its favour, attacks structures behind Drone
  cover or when it can afford the tower's fire, walks home when low and threatened, buys Augments by a plan.
- **jungler** clears camps by what they are worth for the time they take (Credits plus a guess for the buff),
  buff camps of the enemy half included once the match is a few minutes old; it visits its lane after every third
  camp and plays it while no camp is up.
- All of them play the neutral objectives (M5, `botclient/src/objectives.ts`): the nearest takes a pickup, the
  nearest fit bot captures the Relay and the team defends it, a group goes for the Wrecker when it can afford to.
- **denier** is a laner that also finishes its own low Drones (`allowOwn`).

All bots of a team converge on a lane whose enemy Gate is down (structure states are public). Each bot draws a
persona (retreat threshold, standoff, aggression, shopping threshold, purchase plan) from the match seed and its
seat; that is the only thing the seed changes.

## Information

Everything a bot or client gets comes from `buildPlayerView` or `buildTeamView`. The tests in
`test/information.test.ts` stage fog, cover, walls and a shot from the fog. Most of them compare two worlds that
differ only in hidden state and require byte-identical views.

- Views contain no entity ids. Each team has its own handle per entity, handed out at first sight. Ids count
  everything ever created, including projectiles fired in the fog.
- A command against a handle that is out of sight, dead out of sight or made up is refused with the same reason.
- Events are filtered per team at the moment they happen. A team perceives damage if it sees the target, and the
  attacker only if it sees the attacker. Deaths of unseen units stay unseen. Kills of Operatives are a public
  feed of seats, without positions.

## Rule decisions taken in M1

Where the spec and the architecture were silent or ambiguous, the nearest reading was chosen. Each is marked in
the code.

Combat
1. Attack range is measured from the attacker's centre to the target's edge.
2. A basic attack fixes its damage at launch; mitigation is applied on impact.
3. A projectile homes in on its target, is lost only when the target dies or stops existing, and outlives its
   attacker.
4. All damage of a tick is applied together. Two units can kill each other in the same tick; both Cores falling
   in one tick is a draw. For the question which instance was the killing blow, the queue is read front to back
   on even ticks and back to front on odd ticks.
5. Operatives never attack on their own. There is no wind-up: an attack starts the moment it is ready.
6. Attacking does not reveal the attacker. (The spec rewards hits from the fog.)

Drones
7. Target order: Drones, then structures, then Operatives. Siege Drones take structures first. A Drone keeps its
   target until it is illegal or 4 m beyond acquisition range, and looks for a better class every 9 ticks.
   A unit behind a wall is no target: a Drone takes and keeps only what it
   can attack from where it stands or walk at in a straight line (structures always). A Drone without a target
   marches on from where it is: it heads for the end of the route leg nearest to it and never for a route point
   behind it, however far a fight took it to the side. A way planned round an obstacle is dropped as soon as
   the route point can be walked at directly, and a unit that is stuck gets a new plan from where it stands
   (the stuck guard used to keep the route it was stuck on). `test/droneMarch.test.ts`.
   An enemy Operative that damages an Operative comes before that order for the victim's Drones within 8 m of
   it, for 3 s after each hit and within the leash (`src/systems/droneAggro.ts`).
8. "40 to structures" for the siege Drone is read as 40 damage against everything, with structures preferred.
9. Not in the starting table and chosen: Drone attack rate 1/s, first wave after 30 s (26 s on Backstreet; spec v3
   section 3), acquisition 8 m, vision 9 m, projectile speeds, radii. Siege Drones come with waves 3, 6, 9 and so on.
10. Drones attack only what their team sees, and they ignore neutrals.
11. The team whose wave is created first alternates by wave and lane; formations are mirror images.

Structures
12. Middle Node (Backstreet): Integrity 3000, 170 damage, otherwise like the outer Node. Gate and Core attack 0.9
    times per second like the outer Node.
13. A Gate pays its reward every time it goes down. Destroyed structures and downed Gates stay obstacles.
14. "Both Gates down" needs two Gates: with one Gate (Backstreet) the Core keeps its attack rate.
15. Tower rule: a tower shoots Drones first. An enemy Operative that damages an allied Operative while the
    attacker stands in the tower's range becomes the target until it dies, leaves the range or drops out of
    sight. A tower shooting an Operative switches to a Drone as soon as one is in range.
16. Structure rewards go to every member of the other team, whoever dealt the last hit.
17. Override damage does not get past the order of vulnerability.

Economy
18. Passive income is paid in whole Credits spread evenly over the ticks, also while dead.
19. Deny: own Drones can be attacked at any Integrity, only with `allowOwn`. The reduced share (40 %, rounded)
    goes to the nearest living enemy Operative within 14 m of the Drone; if none is there, nobody is paid.
20. A kill belongs to the player of the killing blow. If a Drone, structure or neutral dealt it, it goes to the
    enemy player who damaged the victim most recently within 10 s; otherwise nobody is credited. The assist
    reward is split evenly among the other enemy players who damaged the victim within 10 s.
21. Shop: a transaction replaces the whole build and costs `max(0, P(new) - P(old))`; a smaller build is accepted
    and pays nothing back. New maximum Integrity is added to the current value. The price is a placeholder with
    linear prices per level (M3 replaces `buildPrice`).
22. Respawn: at the own spawn point with full Integrity; the delay steps up per full minute of match time.

Vision and information
23. Vision is centre to centre within the source's radius, with line of sight over the wall grid. Structures do
    not block sight. A unit in a cover patch is seen only by sources in the same patch. Projectiles and pickups
    are never hidden by cover.
24. Vision radii not in the table: Drones 9 m, structures 12 m. Neutrals give nobody vision.
25. Public: structure state (up, down, destroyed, vulnerable, return time of a Gate), kills, deaths, assists and
    builds of all players (v2 section 42), the wave counter. Private to a team: Credits, last hits, life state.
    The target of an enemy Operative is never shown; that of an enemy Drone or tower is shown if the target is
    visible.
26. The kind of a damage source (basic attack, Drone, structure, neutral) is perceivable with the damage.

Jungle
27. Camps appear after 30 s and return 90 s after the camp was cleared (buff camps: 150 s, see M5). Neutrals stand
    at their post, turn on whoever hit a member of their camp while that unit is within 10 m of the post, then
    walk back and recover. The last hitter is paid; a neutral killed by anything but a player pays nobody.
28. Replaced in M5: the buffs, the Relay and the Wrecker have rules now (section "M5: neutral objectives" at the
    end of this file). Each can still be switched off with `"implemented": false` in `content/balance.json`; a
    buff that is off drops a pickup that does nothing, an objective that is off stands on the map as an entity
    that cannot be attacked.

Navigation
29. All units are routed with 0.5 m of clearance (one cell). Routes for units of team B are searched in the
    mirrored map, so that mirrored situations give mirror-image routes.
30. Seats 0 to n - 1 are team A, n to 2n - 1 team B. Commands are applied in seat order.

## Balance changes against the starting table

`docs/architecture.md`, section 10, has the full table. With the starting numbers and the first bots no match
ended: structures fell slowly and Cores never. Three things carried the fix, in this order of weight.

1. **Bots.** Most of the gap was bot behaviour: attacking structures only with Drone cover, walking back to the
   next wave, going home at every scratch, duelling a defender inside its base. The bots now treat structures as
   the objective and converge on an open lane.
2. **Augment placeholder.** The first table (+10 damage for 300 + 50 per level) scaled Operatives too slowly
   against 2500 to 5000 Integrity. Now: +15 damage, +150 Integrity, +10 Plating for 250 + 25 per level; +0.1
   attacks/s for 300 + 30; +0.25 m/s for 300 + 100. These are placeholders until M3 prices builds.
3. **Respawn** 8 s + 3 s per minute, at most 60 s (was 2 s and 40 s). A late kill has to open a window long
   enough to reach a Gate or the Core; with 40 s District had a tail beyond 35 minutes.

District needed nothing else. **Backstreet** did: the lane is as long as District's, has one more structure per
side, and a single defender next to its Core heals faster than a single attacker can hurt it. Equal bots took 25
to 60 minutes. The short modes therefore carry overrides in `content/modes.json`: passive income 10/s (1v1) and
8/s (2v2), respawn 8 s + 5 s per minute up to 90 s, structure Integrity 1000 / 1200 / 1400 / 2000, and 4 (1v1) or
5 (2v2) siege Drones per wave while a Gate is down. Tried and dropped: Drone growth over time (`growthPerMinute`
stays 0; stronger waves made Operatives matter less and stalemates longer), weaker tower damage, longer wave
intervals.

## Known weaknesses

- The balance fits these bots. Persona decides many matches (the more aggressive side often wins a lane), and a
  human would play differently. About 1 in 100 matches ends just outside the target ranges.
- Bots do not time last hits against Drone damage, do not kite, and coordinate only through what the whole team
  sees (the lane focus, and since M5 who goes for a pickup, the Relay and the Wrecker).
- A fresh enemy wave meets a winning wave before it reaches the second tower. Pushes therefore depend on kills
  and on Operatives that can take a tower's fire. That is the main reason Backstreet needed overrides.
- No wind-up on attacks and no body blocking beyond the soft push: kiting is free, and units can be pushed
  through each other.
- A collision with a unit one cannot see (in cover) still pushes: a physical side channel that views do not hide.
- Views are built per seat from scratch every window; there are no deltas yet (M2).
- Path searches are not cached; they are the largest single cost (about 15 % of a District match).
- Determinism is tested on Node only. The arithmetic is restricted to exact operations, but no second engine
  has run the hashes yet.
- The command line wrappers and `export_maps.py --check` are not covered by `npm test`.

## M3: Programs, pricing, transactions

Guide: `docs/design/programs.md`. Short map of what is where:

```
content/pricing.json            every coefficient of P(E) with a one-line reason
content/programs/examples/      twenty example Programs (the recipe probe)

packages/sim/src
  programs/types.ts             definitions, compiled Programs, execution context, what a block provides
  programs/validate.ts          compileProgram (one Program), checkBuild (ids, trigger cycles)
  programs/registry.ts          the block register: implemented, as parameter, planned
  programs/runtime.ts           casts, wind-ups, channels, toggles, triggers, the Program phase of a tick
  programs/api.ts               the effect queue, unit queries, amounts, damage with lineage
  programs/status.ts            statuses, derived stats, shields
  programs/objects.ts           travelling shots, homing shots, zones, telegraphs, traps
  programs/charges.ts           charges and the events that recharge sources listen to
  programs/move.ts              dashes, leaps, blinks, pushes, pulls
  programs/lineage.ts           owner, Program and block chain of a damage instance
  programs/blocks/*.ts          the blocks, one exported spec each, grouped by axis
  pricing/price.ts              P(E) and its breakdown
  pricing/reference.ts          the reference model of dodging (safe distance of a shot)
  pricing/preview.ts            the same price function for clients and bots, without a match
  math/trig.ts                  sine and cosine from a table
```

```
npm test                                                             # 314 tests
node packages/league/src/cli/match.ts --map backstreet --mode 1v1 --a poke --b dodger
node packages/league/src/cli/batch.ts --map district --mode 4v4 --seeds 1-10 --a poke,burst,onhit,tank --b assassin,zone,dodger,augments --verify
node packages/league/src/cli/compare.ts --map backstreet --mode 1v1 --seeds 1-10
node packages/league/src/cli/recipes.ts --verbose
```

Since the M2/M3 merge they have `npm run` names too: `npm run compare -- ...`, `npm run recipes -- --verbose`,
`npm run reference` (writes `docs/design/programs-reference.md`) and `npm run reference:check`.

### Commands added

```ts
| { type: "cast"; program: string; target?: number; x?: number; y?: number }
| { type: "cancel" }                                   // ends the own channel
| { type: "quote"; build: BuildRequest }               // answered by a private `quote` event
| { type: "commit"; build: BuildRequest; quote?: { revision: number; cost: number } }
// BuildRequest = { augments: Record<string, number>; programs?: ProgramDef[] }
```

A cast and an attack share the one action of a window. Rejections of a cast: `unknownProgram`, `dead`, `passive`,
`disabled`, `busy`, `noCharge`, `noBandwidth`, `noEnergy`, `noIntegrity`, `rooted`, `needsTarget`, `needsPoint`,
`notVisible`, `invalidTarget`, `wrongSide`, `wrongClass`, `invulnerable`, `notSelf`, `outOfRange`. Rejections of a
commit: as in M1, plus `invalidProgram` (with `errors`), `staleQuote`, `priceChanged`.

### The view, extended additively

Nothing that M1 had was renamed or changed in meaning. New:

- `TeamView.zones`: zones, telegraphs and traps the team sees (kind, team, position, radius, ticks left, whether
  it follows its owner; owner and Program id only if the owner is seen). Zones are not in `entities`.
- `EntityView`: `shield`, `moveSpeed`, `effects` (statuses on the unit: kind, name, value, ticks left, hostile),
  `disabled`, `rooted`, `casting` (wind-up or channel of a visible Operative: Program id, ticks left, aim point
  for aimed casts), and for shots of Programs (`kind: "projectile"`, `subtype: "program"` or `"homing"`) `vx`, `vy`,
  `rangeLeft`; `program` (id, only if the owner is seen).
- `PlayerInfo`: `build.programs` (public: the normalised definitions, frozen), `buildPrice` (public: P(E) of the
  equipped build), `programs` (charges and recast state; allies only, null for enemies).
- `SelfView`: `bandwidth`, `maxBandwidth`, `energy`, `maxEnergy`, `compute`, `shield`, `effects`, `disabled`,
  `rooted`, `casting`, `programs`, `revision`, `buildPrice`; `build.programs`.
- Events: `cast` (to teams that see the caster: Program id, wind-up, aim, target if seen), `castEnded` (private:
  a wind-up or channel ended without effect, with the reason), `heal` (to teams that see the unit), `quote`
  (private). `damage` gained `program` (only together with the attacker) and `absorbed`; `purchase` gained `price`
  and `revision`; `rejected` gained `errors`.

Content that changed shape: `balance.augments.*` lost `basePrice` and `priceStep` (a build's price is P(E));
`balance.operative` gained Compute and the two resources; `balance.programs` and `content/pricing.json` are new.

### Rule decisions taken in M3

Where the spec was silent or two readings were possible.

Programs and casting
31. A newly bought Program starts with no charges. Charge state survives a rebuild only under the same id with an
    unchanged charges block (v2 section 6: no washing of spent charges). All recharge sources of a Program feed
    one progress number; nothing is banked beyond the maximum. Time recharges also while dead.
32. Charge and runtime cost are spent when the command is applied. A wind-up that is interrupted (stun, knock-up,
    push, pull, death) refunds nothing. During a wind-up the Operative neither moves nor attacks.
33. A targeted cast is checked for range and sight when the command is applied; after a wind-up its target only
    has to be alive. Homing shots are lost only if their target dies.
34. Integrity paid as a cost is not damage, is not absorbed by shields and cannot kill (the cast is refused).
35. A root stops walking, dashes and leaps; a blink works while rooted. Stun, knock-up and being pushed or pulled
    stop everything and interrupt wind-ups and channels.
36. A channel ends without its completion when its owner moves, attacks, stops or cancels, when the owner is
    disabled, and on any damage if it says so.
37. Statuses: an application from the same block on the same unit refreshes value and duration; a refresh does not
    delay a pulse that is on its way. The strongest slow and the strongest haste apply; other statuses add up.
    A slow is capped at 95 %. Statuses end with their carrier's death.
38. Shields absorb every damage type after Plating and Firewall, oldest first. Plating and Firewall below zero
    count as zero.
39. Program damage on structures is halved; percentage damage on anything but Operatives is capped. Control does
    not land on structures. Executes do not work on structures.
40. On-hit Daemons fire on the owner's basic attacks on enemies of the classes they name, and on Program hits
    by counting the proc coefficient. What a hit triggers resolves in the Program phase of the next tick.
    Pulses of damage over time are not hits. A Daemon still fires for an attack that lands after its owner died.
41. A Daemon that could trigger itself needs a finite `chain` count; within one causal chain a Program enters once
    for free and then at most `chain` times.
42. Walls stop travelling shots and pushes; leaps and blinks cross them and land on the furthest legal point.
    A unit in the middle of a leap is not pushed. Instant areas ignore walls.
43. A shot starts to fly in the tick after it was launched. A returning shot follows its owner on the way back
    and is lost if the owner is dead.
44. Always-on parts of passives and toggles end with the owner's death, return with the respawn, and end when
    the Program leaves the build. A toggle switches off when its upkeep cannot be paid.
45. Stacks belong to their owner and their key: Programs of one player share a key. A consumer cashes in at most
    its own `max`.

Economy
46. Bandwidth 300 (+3/s) and Energy 100 (+10/s) are the two runtime resources; both regenerate in the base like
    Integrity and are full after a respawn.
47. A transaction never refills: current Integrity, Bandwidth and Energy keep their absolute value and are clamped
    to a lower maximum (v2 section 6). This replaces decision 21 of M1, where new maximum Integrity was added to
    the current value.
48. Reservations: live zones, traps and telegraphs, and live shields, buffs, hastes and healing over time keep
    their Program inside E. Shots in flight, delayed effects and hostile statuses already applied do not. The
    same definition under another id is the same capability and is not counted twice.
49. A commit without a quote buys at the current price; with a quote it is refused if revision or cost differ.
50. The reference reaction time of the price function is two command windows of the mode, because that is what
    the command pipeline gives a script (`docs/architecture.md`, section 6, says one).
51. Prices follow the build where the game does (fire rate, speed, Integrity, the purchased stats that amounts
    scale with), never anything of the opponent or of the match's course.

Vision and information
52. Builds are public: definitions and the standing price. Charges, resources, recast state and statuses follow
    sight; charges are known to the own team only.
53. A cast is perceived by the teams that see the caster when the command is applied. A wind-up shows the aim
    point of an aimed cast; a cast on a unit does not give that unit's position to a team that does not see it.
54. The Program id behind damage, a shot or a zone is given only together with its owner: ids are unique per
    build and builds are public, so the id alone would name an unseen owner.
55. A reveal status makes a unit visible to the revealing team through fog and cover. A hidden trap is seen by the
    other team only from within its reveal range.

## Merge of M2 and M3: what the core added for the browser client

Additive; replays stay identical (`npm run batch -- --verify`), the arithmetic scan stays green. Tests:
`test/merge.test.ts`.

```ts
| { type: "attackMove"; x: number; y: number; target?: number }   // a movement command (replaces move and stop)
```

- **Attack-move** walks to the point and attacks what comes into attack range on the way: among the enemy units and
  neutrals the team sees and that are in range (centre to edge), the one nearest to the Operative, structures only
  when no unit qualifies, ties to the lower id. At the command the enemy in range nearest to the point is taken at
  once; a named `target` is attacked first (a refused target is reported with the attack's reason and the
  attack-move goes on without it). When the target is gone the Operative walks on; at the point the attack-move ends.
  Own Drones are never taken (deny stays `attack` with `allowOwn`). `move`, `stop`, `attack`, a teleport and death
  end it; a cast does not. State: `Entity.amActive`, `amX`, `amY` (hashed).
- **Private `lastHit` event** to the player who dealt the killing blow on a Drone or neutral: `{ target, kind,
  subtype, denied, credits }`; the handle only if the team saw the unit die, `credits` what the blow paid that player
  (0 for a deny: the denier learns that the deny counted, not whether an enemy was near enough to be paid).
- **The own route** in the own view: `self.route` (remaining waypoints, flat x, y pairs) and `self.attackMove`
  (`{x, y}` or null).
- **Vision sources** in the view: `EntityView.vision` and `StructureView.vision` give the vision radius of the own
  team's units and standing structures (0 for everything else), and the rule itself is exported: `sourceSees(grid,
  sx, sy, radius, sourceCover, x, y, targetCover)` and `visionCover(grid, kind, alive, x, y)`. `teamSees` uses the same
  function, so a client that evaluates it on the view's sources draws exactly the core's fog (tested cell by cell in
  `packages/client/test/casting.test.ts`).
- **Stack names follow their owner** (rule decision 56, below).

Rule decisions taken in the merge:

56. A stack's name on a unit is shown only to the stack owner's team and to teams that see the owner, like a Program
    id (decision 54): names are chosen per build and builds are public, so the name alone would name an unseen
    owner. The stack itself (count, time left, hostile) stays visible with the unit.
57. Attack-move's target choice is the client rule of M2 moved into the core (units and neutrals before structures,
    nearest to the click at the command, nearest to the Operative while walking).
58. An attack-move counts as the window's movement command; an `attack` or `cast` in the same window is applied
    after it.

### Known weaknesses of M3

- The coefficients are a first reasoned draft. The league's first table (`docs/design/programs.md`, section 7)
  shows builds far from a win rate of one half.
- Programs have no price term for what they do to structures beyond a flat `structureAccess`, while basic attacks
  push structures all the time. In bot matches attack Augments are worth more than the function says.
- A zone inside a dodgeable delivery (a shot that leaves a zone) does not get the benefit of its own control in
  the price, only of control elsewhere.
- The neutralised-drawback rule of v2 section 7 is only a cap (40 % of a Program); a self-slow next to a blink
  keeps its discount.
- The expansion bound counts a nominal eight units per area; the tick has a hard limit of 200000 resolved effects.
- `mob.teleport` knows only the base; `cnd.time_in_state` only states of the owner. Summons are a target class
  without a block that creates them. There is no facing, no stealth, no walls, no pets (tier 2 and 3, see the
  register).
- Bots cast by simple tactics and do not combo; the dodging bot always dodges, which is the reference model, not
  good play.
- `statuses` are kept in one list and searched linearly; fine at today's counts, a cost with many units.

## Balance round 1: rule variants for wave clearing

The core carries six switches for the case "a cleared wave pushes
the lane" in `content/balance.json` under `waveRules` (shape: `WaveRulesData` in `content/data.ts`; compiled into
`rules.waves`; tests: `test/wave-rules.test.ts`). Every switch has an off value, and with all of them off the rules
are exactly those without the block (`WAVE_RULES_OFF`).

| Switch | Off | What it does | Where |
|---|---|---|---|
| `programDroneDamageFactor` | 1 | Program damage on Drones is multiplied by it, like `programs.structureDamageFactor` on structures | `programs/api.ts`, `dealDamage` |
| `areaDroneHits` | 0 | One hit of an area (circle, nova, cone, line area, a pulse of a zone) has that many Drones' worth of damage for Drones; if it touches more enemy Drones they share it equally | `programs/api.ts`, `droneShare`, `runOnUnits` |
| `structureSplashRadius`, `structureSplashShare` | 0, 1 | A structure's shot that lands on a Drone also damages that team's other Drones within the radius, for the share | `systems/combat.ts`, `splash` |
| `reinforceFrontShare`, `reinforceDrones` | 0 | A team's wave on a lane comes with the extra Drones while an enemy Drone of that lane stands further down the lane than the share of its length | `systems/drones.ts`, `reinforced` |
| `droneStructureDamageFactor` | 1 | A Drone's attack on a structure is multiplied by it | `systems/combat.ts`, `fireAttacks` |
| `droneOperativeDamageFactor` | 0.85 | A lane Drone's attack on an Operative is multiplied by it (balance round 3: Drones were a little too strong) | `systems/combat.ts`, `fireAttacks` |
| `loneStructureCooldownFactor`, `guardRange` | 1, 12 | A structure with no Drone of its own team within the guard range waits that share of its usual time between two shots at Drones | `systems/combat.ts`, `standsAlone` |

Rule decisions taken with them:

59. Only enemy Drones count toward `areaDroneHits` and share the damage. Operatives, camps and structures in the
    same area take the full amount. What a hit on a Drone sets off in turn (an explosion at the Drone) inherits the
    Drone's share. A shot that pierces is not an area: every unit it passes takes its own hit (with its falloff).
60. The splash of a structure's shot carries the shot's damage type and source; it reaches Drones only, and only
    when the shot's target is a Drone.
61. Reinforcement is decided when the wave is created, from the positions of the enemy Drones of that lane, for
    both teams before either wave exists. "Further down the lane" is measured along the enemy's own route.
62. A structure counts as alone by its own team's living Drones only; Operatives do not guard it.

A league run can switch them without editing the file: `CYBERLANE_BALANCE='{"waveRules":{"areaDroneHits":2}}'` in
the environment (`packages/league/src/content.ts`).

## M5: neutral objectives

The camps' buffs, the Relay and the Wrecker (`docs/maps/README.md`) have rules. Every number is in
`content/balance.json` under `camps`, `buffs` and `objectives`. Tests: `test/objectives.test.ts`,
`packages/botclient/test/objectives.test.ts`, `packages/league/test/objectives.test.ts`.

```
packages/sim/src
  systems/objectives.ts     buffs (grant, end, drop), pickups, Relay, Wrecker, the mech, the lane rule
  programs/blocks/obj.ts    st.boost and wld.sensor (used by both camp buffs and purchasable builds)
  programs/runtime.ts       grantPrograms, revokePrograms
```

### The rules as a player would hear them

- **Buff camps.** Three camps per half drop a buff when their last member dies: the disc swarm ESCORT, the scrap
  hounds BITE, the feral vendor OVERCLOCK. The buff lies at the camp's post for 30 seconds as a pickup; whoever
  walks over it holds it for 120 seconds. Die with it and it falls where you died, with the time it had left, for
  anybody to take. You can hold all three; the same one twice only moves its end. Buff camps return after 150
  seconds, the others after 90.
- **BITE.** Your basic attacks slow what they hit by 20 % for 1.5 seconds and set it burning for 3 seconds (6 + 10 %
  of your Weapon Power as Tech damage per second). Operatives, Drones and camp monsters; not structures.
- **OVERCLOCK.** Bandwidth and Energy regenerate twice as fast, and everything that recharges your Programs
  fills 30 % faster.
- **ESCORT.** Two Sensors circle you at 4 metres. Each sees 12 metres for your team, sees into cover and shows
  hidden traps. Enemies see them and can shoot them down (150 Integrity each); they are not replaced.
- **Relay.** From 2:00 on, stand within 6 metres of the mast for 8 seconds without an enemy Operative there and
  your team holds it. While you hold it, your team sees everything in the trench and its two pits that is not in
  cover, and every member earns 1 Credit every two seconds. It cannot be taken for 90 seconds after a capture.
- **Wrecker.** From 5:00 on a machine with 4000 Integrity stands in the lower pit. It hits whoever fights it,
  switching every 4 seconds to the attacker with the most Integrity. The team that lands the killing blow gets
  50 Credits each and, 5 seconds later, the machine as a mech on its side: it walks to the lane on which that team
  is furthest ahead and pushes it like a very large siege Drone (3000 Integrity, 110 damage per second, structures
  first) until it is destroyed, which pays its killer 120 Credits. A new Wrecker stands in the pit 5 minutes after
  the last was taken.

### Buffs are granted Programs

`balance.buffs.<NAME>.programs` is a list of Program definitions. `createContext` compiles them with the ordinary
compiler; `grantPrograms` gives their run-time states to the holder in `Player.granted`, next to `Player.programs`.
From there on they are Programs: always-on parts start, on-hit Daemons count the holder's hits, statuses and
damage carry owner, Program id and block chain (`lineageOf`), views show them as effects on units. They are not
in the build, cannot be cast, are not priced and reserve nothing (`Exec.granted`).

Two blocks originally built for camp buffs live in `programs/blocks/obj.ts` and are registered in `BLOCKS` alongside
all other purchasable blocks with full pricing terms:

| Block | What it does |
|---|---|
| `st.boost` | A status of kind `buff` with the stat `resourceRegen` or `recharge`: a share added to Bandwidth and Energy regeneration, or to what every recharge source adds |
| `wld.sensor` | Sensors: entities of kind `sensor` that circle the owner, vision sources of its team with `detects` |

The dose of a buff is therefore changed by changing its definition, with the same parameters a Program has.

### What is hidden, and what ESCORT and the Relay see

Hidden in the core are: everything outside a team's vision (range and line of sight over the wall grid), units
standing in a cover patch or smoke cloud, stealthed or camouflaged units (`vis.stealth`, `vis.camouflage`), and
traps with a reveal range (seen by the other team only from that close).

- A Sensor is a vision source that also sees into every cover patch and shows a hidden trap anywhere in its
  radius. It stays over open ground in its owner's line of sight (its place on the circle moves inward at a
  wall), because sight is traced over the wall grid.
- The Relay shows its holder what stands in the map's walkable shapes tagged `trench` and `pit`, without a
  line-of-sight test. Cover hides from it, and it shows no hidden traps: that stays ESCORT's.

### Information

Nothing below reaches a team that could not see it. `test/objectives.test.ts` compares two worlds that differ
only in hidden state (a buff on an unseen Operative, a pickup and Sensors in the fog, a capture in progress, a
fight with the Wrecker) and requires byte-identical views.

| What | Who knows |
|---|---|
| A pickup, with its buff and the time it would give | Teams that see the place (pickups are not hidden by cover) |
| The buffs an Operative holds, with their time left | Teams that see the Operative; its own team always |
| That a camp was cleared, a buff collected, dropped or ended | Nobody is told. `pickup` events go to teams that see the collector |
| Sensors | Like units: teams that see them. That a Sensor detects is told to its own team only |
| Who holds the Relay, and until when it is locked | Public (`view.objectives`, event `objective`/`captured`) |
| A capture of the Relay in progress | Teams that see the mast. The holder always sees its own mast, so it always learns of an attempt, and the trench vision shows who it is |
| The Relay's income | The holder's team (its Credits); not announced tick by tick, like passive income |
| The Wrecker stands in its pit, when it returns, who took it last, the lane of its mech | Public (`view.objectives`, events `objective`/`spawned` and `taken`) |
| The Wrecker's Integrity and target, a fight in the pit | Teams that see the pit |
| The mech | Like any Drone: teams that see it |

Why the three announcements are public: the mast shows its holder's colour and both teams' income changes with
it; the Wrecker's return follows from published numbers and the last take; and a machine of that size setting
off for a lane is a call to defend it, which is what makes the take a reason for a fight.

### The view, extended additively

- `TeamView.objectives`: one `ObjectiveView` per objective of the map (`id`, `type`, `x`, `y`, `radius`,
  `entityId`, `visible`, `up`, `owner`, `lockedUntilTick`, `captureRadius`, `capturingTeam`, `captureProgress`,
  `respawnTick`, `lane`). Empty on a map without objectives.
- `EntityView`: `kind` may be `"sensor"`; `buffs` (`{ name, ticksLeft }`: on Operatives what they hold, on a
  pickup the buff it gives), `expiresIn` (pickups), `detects` (own Sensors), `sourceId` of a Sensor is its
  holder if seen. `inert` is now only the Relay (and objectives that are switched off); pickups are no longer
  `inert`. A Drone may have the subtype `"wrecker"` (the mech), a neutral the subtype `"wrecker"` or `"relay"`.
- `SelfView.buffs`.
- Events: `objective` (public; `objective`, `change`: `captured`, `spawned` or `taken`, `team`, `lane`);
  `pickup` gained `ticks`. An attack on the Relay is refused with `notTargetable` (was `notImplemented`).
- Statuses of a buff appear in `effects` like those of Programs: `slow` and `dot` on what BITE hit, `buff` with
  the names `resourceRegen` and `recharge` on the holder of OVERCLOCK.

### Rule decisions taken in M5

Where the design was silent. Each is marked in the code.

Buffs
63. A buff is a set of granted Programs; what the vocabulary lacks is a rule-only block that cannot be bought.
64. The pickup falls at the camp's post, not into the killer's hands, and lies for `camps.pickupSeconds`.
    Any living Operative of either team collects it by touching it.
65. If several Operatives touch a pickup in the same tick, the nearest gets it; at equal distance the lower seat
    on even ticks and the higher seat on odd ticks.
66. A camp's fresh buff lasts its full length from the moment it is collected.
67. An Operative holds any number of different buffs. The same buff again does not stack: the later end counts.
68. When the holder dies, every buff falls at the place of death as a pickup that carries the buff's end tick.
    The clock keeps running on the ground: the pickup is gone when the buff would have ended, and no later than a
    camp's pickup would lie. Whoever collects it holds it until that tick; that is the theft, and the rescue.
69. Buff camps return after 150 s, so that a buff of 120 s from the own camp is not permanent.
70. BITE lands on Operatives, Drones and camp monsters, not on structures. Its burn is Tech damage and scales
    with Weapon Power, so that it stays a share of the attack as builds grow.
71. OVERCLOCK does nothing for Integrity and nothing for a build without Programs.
72. Sensors: seen like units and never hidden by cover (a holder hiding in cover is given away by them); only
    basic attacks of enemy Operatives on an explicit attack command hurt them; Drones, structures, Programs and
    attack-move leave them alone; a destroyed Sensor pays nothing and is not replaced while the buff lasts.

Relay
73. It is held by standing at it, not by damage: the Wrecker is the objective that is fought. A team makes
    progress in a tick in which one of its living Operatives is within the capture radius and no enemy is;
    with both there nothing moves; with nobody there the progress runs back at the same speed; a new capturer
    starts from nothing. More Operatives do not capture faster. Taking it from the other team is the same
    capture, without a neutral step.
74. After a capture it is locked for `lockSeconds`. The holder defends by being there: an enemy capture needs
    the circle to itself.
75. Income is paid to every member of the holding team, alive or dead, in whole Credits spread over the ticks.
76. Its sight covers the trench shapes without a line-of-sight test and stops at cover (see above).
77. The change of holder is public; the capture in progress is not.

Wrecker
78. It turns on the attacker with the most Integrity among those who damaged it within the last two retarget
    periods and stand within its leash, every `retargetSeconds` and whenever it has no target. Left alone it
    walks back and recovers like a camp.
79. The take belongs to the team of the killing blow, whoever did the rest of the damage, and pays every member.
80. The mech joins the lane on which the taking team is furthest ahead: the lane with the most enemy structures
    that do not stand (destroyed Nodes, Gates that are down). Level lanes go to the lane whose route passes
    nearest to the pit (District: bottom), then to the map's first lane. The rule reads only public state.
81. The mech is a Drone of its team (subtype `wrecker`): towers, enemy Drones, Programs, the wave rules, the
    deny rule and the last-hit reward treat it as one. It lasts until it is destroyed.
82. The neutral machine returns `respawnSeconds` after the take, whatever became of the mech.
83. The take is public, with the lane.

### What the client has to draw

- Pickups: one of three buffs by silhouette (`subtype`), a countdown from `expiresIn`, the time it would give
  from `buffs[0].ticksLeft`.
- Buffs on Operatives: an icon per entry of `buffs` with its time left, on enemies too while they are seen.
  The effects themselves arrive as statuses (the slow and the burn of BITE on the victim, the two boosts of
  OVERCLOCK on the holder).
- Sensors: entities of kind `sensor` in team colour, with a health bar; targetable by a click for an attack.
  The fog: an own Sensor is a vision source like any unit (`vision`), and where `detects` is set the cover test
  is skipped (pass the target's cover patch as the source's to `sourceSees`) and hidden traps show in its radius.
- Relay: the mast in its holder's colour (`objectives[].owner`), the capture circle (`captureRadius`), the
  progress ring while `capturingTeam` is known, the lock countdown from `lockedUntilTick`, an announcement on
  `objective`/`captured`. The fog of the holder's team is open over the map shapes tagged `trench` and `pit`
  (`balance.objectives.relay.visionTags`), except inside cover patches. The extra income needs a line in the HUD.
- Wrecker: the neutral machine when seen (an entity of kind `neutral`, subtype `wrecker`, with Integrity and
  target), an empty pit with a countdown from `objectives[].respawnTick`, announcements on `spawned` and
  `taken` with team and lane, and the mech as a Drone of subtype `wrecker` (larger body, 3000 Integrity).
- The refusal `notTargetable` for a click on the Relay; `notImplemented` is no longer sent.

### What the server has to know

- Nothing new on the command side: there is no new command. Views carry the new fields; the protocol sends
  `objectives` whole when it changed and the new entity fields through the generic entity delta
  (`packages/protocol`, tested in `test/snapshot.test.ts`).
- A view message may contain entities of kind `sensor` and events of type `objective`.
- `MatchContext` compiles the buff Programs at match creation; a balance file with an invalid buff definition
  makes `createContext` throw with the compiler's message.
- Summaries: `Player.relayCredits`, and the authoritative events `objective`, `pickup` (with `originTeam` and
  `fresh`), `buff` (`expired`, `dropped`) and `camp` are in `World.events` for match records and a death recap.

### Known weaknesses of M5

- The first values are reasoned guesses.
- A collision with a unit one cannot see still pushes (known since M1); Sensors do not collide.
- The Relay's sight is a fixed area of the map. A Program that blocks vision (`wld.smoke`, planned) will need a
  rule for it.
- The mech takes the wave rules as a Drone: with `areaDroneHits` on, an area that hits it shares its damage
  with the Drones around it.
- OVERCLOCK is worthless to a build without Programs, and the bots know it; whether that is wanted is a design
  question.
- Bots decide alone from the shared view. They do not bait, do not guard the Relay ahead of time, and judge the
  Wrecker by basic attacks only (Programs are not counted in their estimate).

## Balance round 2: the Uplink as part of every Operative

The reason: a purchase that every build has to make is ruled out by the design principles. A switch in
`content/balance.json`, on since this round:

```json
"innateUplink": { "enabled": true, "definition": { "id": "uplink", "name": "Uplink", "root": { ... } } }
```

With `enabled` every Operative holds the Program `definition` from the first tick (`innatePrograms` in
`systems/transaction.ts`, equipped in `world/world.ts`; tests: `test/innate-uplink.test.ts`). With the switch off,
or without the block, the rules are those from before it: a world is the same tick for tick (tested).

| | With the switch on |
|---|---|
| Held, not bought | The Program is in `Player.programs` (it has a charge state, it can be cast, its channel and teleport run like any Program's) and **not** in `Player.build.programs`. A build is what was bought. |
| Price | It is not part of E: `priceBuild` leaves out a Program marked `innate`, so `buildPrice`, quotes, previews and every build-level term (silence on oneself, control synergy, ...) are those of the purchases alone. |
| Not for sale | Every transaction equips it again, after the purchased Programs (so a purchased Program keeps its index in `self.programs`). A build that lists the same definition under the same id is accepted and that entry is dropped; the price does not change. Its charge and progress survive every rebuild. |
| Reserved id | Another Program under its id is refused: `invalidProgram`, "this id is reserved for the Uplink every Operative has". The same definition under another id is a purchase like any other, at its price, next to the innate one. |
| First charge | It starts without a charge and recharges from the first tick, like a Program that was just bought (decision 31). |
| Views | `self.programs` carries its state (id, charges, fill) for the own team; `build.programs` and `buildPrice` of nobody mention it. Its definition is public content: `balance.innateUplink.definition`, the same for all. |

Rule decisions taken with it:

63. The innate Uplink is held and not part of the build (it would otherwise change what "an empty build" is for
    every client and script that counts Programs). Who needs its definition reads it from the balance data.
64. It starts without a charge (as decision 31 says for a new Program), not with a full one.
65. A request that lists it unchanged is accepted, not refused: views and old scripts hand whole builds back.

What a script needs to know is in the helper library: `retreat.innate_uplink()` and `retreat.uplink(view)`
(`packages/script-host/lua/lib/retreat.lua`); the example bots drop the Uplink step from their purchase orders
where the switch is on (`content/scripts/common/pilot.lua`), and the TypeScript bots do the same
(`packages/botclient/src/brain.ts`, `innateUplink`).
