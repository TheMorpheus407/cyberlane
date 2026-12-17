# Programs: building blocks, runtime and price

Status 2026-11-16 (milestone M3; sections 5 and 7 and chapter 9 follow the price revision). This is the working guide to the Program system in `packages/sim`: what a
Program definition looks like, how the runtime executes it, how to add a building block, and how the price
function `P(E)` is put together. Read `docs/spec/cyberlane-v3.md` sections 7 and 8 and `docs/architecture.md`
sections 5 and 6 first. The vocabulary and its ids come from `docs/design/ability-survey.md`, section 3.

## 1. A Program is a tree of blocks

```json
{
  "id": "needle",
  "name": "Needle",
  "proc": 0,
  "root": {
    "block": "act.active",
    "castTime": 0.1,
    "charges": { "block": "act.charges", "max": 1, "sources": [{ "block": "rch.time", "seconds": 5 }] },
    "cost": { "block": "res.cost", "bandwidth": 25 },
    "do": [
      { "block": "del.line", "range": 13, "width": 1.2, "speed": 26,
        "onHit": [{ "block": "dmg.direct", "amount": { "flat": 70, "compute": 0.6 } }] }
    ]
  }
}
```

- Every node is `{ "block": "<axis>.<name>", parameters, slots }`. A slot holds one child or a list of children.
- `id` is unique within a build; a cast command names it. `proc` is the proc coefficient (0 to 1, default 0):
  how strongly the Program's direct hits trigger the owner's on-hit Daemons. It is deterministic: every hit adds
  the coefficient to a counter, and the Daemon fires each time the counter reaches 1.
- Units: metres, seconds, metres per second, whole degrees. The core converts to ticks.
- An amount is a number or an object with `flat`, `weaponPower`, `compute`, `maxIntegrity` (ratios of the owner's
  stats), `perStack` and `perMetre`.

**Categories.** A slot says which categories it accepts.

| Category | What it is | Blocks |
|---|---|---|
| root | the activation | `act.active`, `act.passive`, `act.channel`, `act.toggle` |
| charges, source, cost, recast, stage | parts of an activation | `act.charges`, `rch.*`, `res.cost`, `act.recast`, `act.stage` |
| delivery | decides who or what is hit; runs its children once per hit | `del.*` |
| hit | hit rule of a travelling shot | `hit.first`, `hit.pierce`, `hit.return` |
| effect | happens to one unit | `dmg.*`, `cc.*`, `def.*`, `st.*`, `vis.reveal`, `mob.haste`, `stk.stack` |
| action | the owner does it, or it happens at a place | `mob.dash`, `mob.blink`, `mob.leap`, `mob.teleport`, `wld.zone`, `wld.trap`, `cd.reduce` |
| trigger | fires a Daemon | `trg.on_attack_hit`, `trg.periodic` |
| condition | runs one of two child lists | `cnd.hp`, `cnd.time_in_state` |

**Who is hit.** A delivery has `side` (enemy, ally, any) and `affects` (operative, drone, neutral, structure).
Hostile Program effects hit enemies and helpful effects hit allies. Target Redirect makes an enemy Operative's
basic attacks hit their own allies for its duration.
A helpful effect without a delivery lands on the owner. Inside `del.self` a hostile effect lands on the owner by
choice: that is how self-inflicted drawbacks are written, and they lower the price. The drawbacks on offer:
`cc.slow`, `cc.root`, `cc.stun` (the owner holds itself), `cc.silence` (no further Program casts for a duration),
`st.vulnerable` (more damage taken for a duration), `st.debuff` (a stat given up), and `vis.reveal`, which inside
`del.self` shows the owner to the other team through fog and cover.

**Where it happens.** Children of the activation run at the owner's place with the aim of the cast. Children of a
delivery run at the unit or place that delivery hit: a `del.nova` below `onHit` is an explosion at the impact, a
`wld.zone` below `atPoint` of a `del.circle` lies at the target point.

## 2. Validation

`compileProgram(definition, BLOCKS, settings)` returns a compiled Program or every reason for the rejection, each
with the place in the tree:

```
Program "x": root.do[0] (del.line): "speed" must be a number between 5 and 80 m/s, got 500
Program "x": root.do[0]: unknown block "del.laser"
Program "x": root.do[0] (dmg.direct): this effect needs a unit to land on; put it inside a delivery (del.*) or a trigger
```

Rejected: unknown blocks, unknown, missing or out-of-domain parameters, blocks in a slot that does not take their
category, hostile effects without a unit, casts that would need an enemy and an ally at once, more than 120 blocks,
and expansions beyond the server's limit of effect resolutions per activation (`balance.programs.expansionLimit`;
the message names the number and what to lower). `checkBuild` adds what needs the whole build: unique ids, the
number of Programs, and trigger cycles. A Program whose hits trigger on-hit Daemons (`proc` above 0) and that is an
on-hit Daemon itself can trigger itself, directly or through other Daemons; it must state a finite `chain` count on
its trigger (v2 section 32), otherwise the build is refused.

Finite repetition in the vocabulary: `del.delay` (`repeat`, 0 to 20), the pulses of a zone or of damage over time
(lifetime over interval), the stages of `act.recast`, the units of `hit.pierce`, and `chain`. Nothing loops
without a number.

A compiled definition is frozen and normalised (defaults filled in, sets in a fixed order). The normalised form is
what views publish, and buying it back compiles to the same Program.

## 3. Runtime

Files: `programs/runtime.ts` (casting, channels, toggles, triggers, the Program phase of a tick), `api.ts` (queue,
unit queries, amounts, damage), `status.ts`, `objects.ts` (shots, zones), `charges.ts`, `move.ts` (displacement).

- **Execution context.** A cast or a trigger creates an `Exec`: owner seat, team, the compiled Program it captured,
  and the causal root (`Activation`) it shares with everything it sets off. Shots, zones, statuses and damage keep a
  reference to it. Rebuilding or selling the Program afterwards changes nothing that is under way.
- **Lineage.** `lineageOf(damageInstance)` gives seat, Program id, execution, causal root and the chain of block
  ids down to the block that dealt the damage (`act.active > del.line > wld.zone > dmg.dot`). Kills are credited
  through it after the owner died or sold the Program.
- **Queue.** Effects never call each other. A resolver queues its children (`run(rt, x, node, slot, ctx)`), with or
  without a delay. The Program phase of a tick runs after movement, shots and new attacks and before damage is
  applied: (1) per player in seat order wind-ups, channels, toggles, periodic triggers; (2) recharge; (3) statuses
  (expiry, pulses); (4) zones in id order; (5) delayed effects that are due; (6) the queue is resolved front to
  back, appended effects included. Damage goes into the tick's damage queue and is applied with everything else.
  What a hit triggers (on-hit Daemons, riders of an empowered attack) is queued when the damage is applied and
  resolves in the Program phase of the next tick.
- **Values at resolution.** Amounts read the owner's current stats and the target's current Integrity when the
  effect resolves; every pulse of damage over time reads again. What is captured at the cast is the definition and
  the aim, nothing else.
- **No randomness.** Proc coefficients and `every` are counters.
- **Charges.** Every Program has `charges` (0 to max) and one number `fill` (progress toward the next charge). All
  recharge sources add to `fill`. A newly bought Program starts empty.
- **Casting.** `cast` is checked when the command is applied: the Program exists, the owner lives and is neither
  stunned, knocked up nor silenced, a charge and the runtime cost are there (Integrity, Bandwidth, Energy, and
  Credits per use if the Program asks for them), the target is visible, on the right side, of an accepted class
  and in range (centre to edge). Then the charge and the cost are spent; Credits spent this way are told to the
  owner in a private `credits` event with the reason `programCost`. A rooted Operative casts, and blinks; a
  stunned or knocked-up one casts nothing, so it cannot blink either. With a wind-up the Operative neither moves
  nor attacks until it ends; a stun, knock-up, push or pull interrupts it and nothing is refunded. A targeted cast
  cannot be walked out of; its target only has to be alive at the end of the wind-up.
- **Statuses** live in one list in creation order. A unit's current stats are derived from its base stats and its
  statuses whenever the set changes. An application with the same origin on the same unit refreshes (value and
  duration); the strongest slow and the strongest haste apply, everything else adds up. Shields take damage of
  every type after Plating and Firewall, oldest first.

## 4. Writing a block

A block is one exported `BlockSpec` in `programs/blocks/<axis>.ts`, registered in `programs/registry.ts`.

```ts
export const ccRoot: BlockSpec = {
  id: "cc.root", axis: "cc", tier: 1, category: "effect", status: "done", hostile: true,
  summary: "No movement; the unit may still attack and cast.",
  params: { seconds: seconds(0.1, 6, "Duration.") },         // every parameter with its domain and a doc line
  slots: {},
  resolve(rt, n, c, x) {                                      // run it: queue children, never call them
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    addStatus(rt, x, n, t, "root", { value: 1, ticks: ticksOf(rt, n.p.seconds) });
  },
  value(pr, n, env) {                                         // price: value of one application on one unit
    return pr.k("rootPerSecond") * appliedSeconds(pr, n.p.seconds, env);
  },
  lock(pr, n, env) { ... },                                   // control only: how well it stops dodging
};
```

1. **Parameters and slots** with domains. Validation is generic; add `check` only for what domains cannot say.
2. **Resolver.** Read values now, queue children, deal damage through `dealDamage` (it carries the lineage). The
   core's arithmetic rule holds: only `+ - * /` and `Math.sqrt/abs/min/max/floor/round/ceil`; angles through
   `math/trig.ts`. `test/determinism.test.ts` scans every source file.
3. **Price contribution.** A leaf has `value` (value units for one application on one unit, before any delivery
   weight). A container has `price`: it builds the environment for its children and returns their sum. Recharge
   sources have `rate` (charges per minute reachable in play). Every coefficient is a named entry in
   `content/pricing.json` with a one-line reason; `pr.k(name)` throws if it is missing.
4. **Tests.** `packages/sim/test/blocks/*.test.ts` needs `test("<id> resolver: ...")` and `test("<id> price: ...")`.
   `test/registry.test.ts` fails for a registered block without both. A block that does only part of what the
   survey describes is registered as `partial` and says what is missing.
5. **View.** If the block creates something new that players must see, extend the view additively and add an
   information test.

## 5. The price function P(E)

`pricing/price.ts`. One price for the whole build E: Augments, equipped Programs, and Programs that are no longer
equipped but still fund live sustained effects. It is pure and rounds once at the end.

**Value units.** One unit is one point of damage arriving on the reference target (1000 Integrity, 40 Plating,
30 Firewall), once per minute at a moment that matters. `creditsPerValue` turns units into Credits.

**Per Program.** `credits = creditsPerValue * (g(U) * valuePerUse + valuePerMinute - discounts)`, at least
`programFloor`.

- *Uses per minute U* is the highest recharge rate the sources allow in play: time needs nothing (availability 1),
  every other source is its highest event rate in a match times an availability below 1 for what it demands and
  how easily the opponent denies it. Rates follow the build where the game does: hits follow the purchased fire
  rate, distance the purchased speed, damage taken the purchased Integrity.
- *g(U)* `= min(U, fightsPerMinute * charges) + fightShare * U`: a stored charge is worth one use per fight,
  recharge during a fight counts for the share of time spent fighting. An effect on a 100 s recharge is worth about
  a fifth of the same effect on 6 s.
- *valuePerUse* is the sum over effects of delivery weight times effect value. A delivery hands an environment to
  its children: `w` (reach x reliability with pressure x expected units), `wFull` (the same if nobody could dodge),
  and `pve` (weight on units that do not dodge).
- *Reliability* is the reference model of `docs/architecture.md` section 6. For a travelling shot:
  `d_safe = speed * ((width/2 + 0.5) / 5 + reaction - windUp)`, clamped to the range; the share `d_safe / range`
  counts in full, the rest with the weight `pressure`. Instant areas use the same idea with the distance to the
  nearest edge and the warning (wind-up plus delay). Targeted delivery has share 1; a wind-up divides it by
  `1 + targetedWindup * windUp`. The reaction time is `reactionWindows` command windows of the mode (two: one until
  a snapshot shows the cast, one until the answer is applied; 0.2 s in scripted modes, 0.53 s in the human mode).
- *Damage on Drones and camps* is priced separately with `droneValue`, without a reliability factor, and for a
  zone's whole lifetime: they do not dodge and do not walk out.
- *Damage on structures* is a third term ("on structures") for deliveries that touch them: damage x the factor
  Programs deal to structures x `structureValue` x the share of uses that find a structure (`siegeUseShare`). It
  counts all uses per minute, not g(U): a siege is not a fight. No reach, no reliability, one structure.
- *Discounts*: runtime costs (capped at half the Program), self-inflicted effects inside `del.self` (capped at
  40 %), channels, wind-ups, conditions.
  - *Credits per use* (`res.cost` with `credits`): the Credits that the uses of the next `creditCostMinutes`
    minutes take, for the share `creditCostShare`, at most `creditCostCap` of the Program. The discount follows
    the uses that matter, so a rarely used Program earns little whatever its cost per use.
  - *A drawback that costs nothing earns nothing.* Control on oneself (slow, root, stun) counts for the seconds
    beyond those the Program keeps its owner in place anyway (wind-up plus channel). A silence on oneself is
    worth what it keeps the build's other castable Programs from doing in that time, and nothing without them.
    Showing oneself to the enemy counts for the share of casts made out of its sight (`selfRevealShare`).

**Across the build.**

- *Augments and always-on stat bonuses* share one term with products in it: attack = Weapon Power x Fire Rate x
  the share of attacks that land on Operatives, siege = the same product x the shares that land on Drones and on
  structures, each with its worth (`attackOnOperatives`, `attackOnDrones`, `attackOnStructures`, measured in
  league matches; `attackDroneValue`, `structureValue`), defence = Integrity x (1 + weighted Plating and
  Firewall), mobility as a share of the defence. An always-on `st.buff` is added to the stat before the term is
  evaluated, so a passive costs what the Augment costs. A timed attack buff counts its fight part for the fights
  it covers and its siege part for the share of the minute it is up.
- *Control is priced as what it enables.* Every control effect has `hold`: the seconds for which it holds its
  target for the owner's damage (a stun fully, a root for `rootHold`, a slow for `slowHold` x its strength, a
  push or pull for its flight). Across the build, H is the held time per fight and R the damage per second the
  build deals to a held target (basic attacks plus Programs at their rate in fights). Two terms follow:
  *control guarantees* = held seconds per minute x R x `controlEnables`, and *control chains* =
  `fightsPerMinute` x `stunPerSecond` x H² / `chainSeconds`. The first makes a stun dearer on a build with more
  damage, the second makes chains and long durations cost more than the sum of their parts. Both read the whole
  build, so the same control in one Program or in several costs the same.
- *Scaling*: amounts are evaluated with the build's standing stats, so a scaling Program costs more on a build
  that bought the stat, in either order of purchase.
- *Control synergy*: what dodging takes from a delivery (`wFull - w`) is won back for the share of its uses that
  control elsewhere in the build can cover. A control effect cannot help the shot that carries it; a zone's own
  control does keep units inside it.
- *On-hit synergy*: an on-hit Daemon is priced for basic attacks on the classes its trigger names, each with the
  measured share of attacks that land on it (Operatives; Drones and camps; structures, where Program damage is
  halved), and, on top, for the hits of every Program in the build times that Program's proc coefficient.
- *Recharge boosts* (`cd.reduce`) are worth the extra uses of the Programs they reach.

**Changed in balance round 1** (2026-11-16; every coefficient with its reason in `content/pricing.json`):

- *Burst.* Across the build, B is the Program damage on Operatives per fight (every Program at its uses per
  fight that matter, plus what the control synergy makes land). The first `burstFree` points are plain damage.
  What goes beyond is paid a second time, as the square of the excess over `burstIntegrity`. One large hit,
  several small Programs and a scaling stat that makes a hit large cost the same, because the term reads the
  build's sum.
- *No more targets than the mode has.* Areas, piercing and returning shots and global effects are priced for at
  most as many further Operatives as the enemy team has: in a duel, for one.
- *Areas on waves follow the wave rule.* With `waveRules.areaDroneHits` on, an area is priced for that many
  Drones' worth of damage. An area triggered from a Drone inherits its share. Overlapping copies of the same
  nested area from one activation apply to a given target at most once in the same tick.
- *Empowered attacks* are priced for no more attacks on Operatives than land on them (`attackOnOperatives`);
  the rest counts as attacks on Drones.
- *The ground of a zone.* A hostile zone on the ground that touches Operatives is priced for the place it
  takes (`zoneGroundPerSecond` per second and 2 m of radius), in full once staying in it would cost
  `zoneThreat` points.
- *Order of the build-level terms:* control synergy first; the damage it makes land counts in the control
  guarantees and in the burst term, so a covered skillshot costs what a sure hit costs in the same build.
- *Built, measured and left off:* `chainFreeSeconds` (held seconds per fight that carry no chain surcharge; 0)
  and `fireRateShare` (share of the fire rate above the regulation rate that the attack terms count; 1). Both
  were measured with other values and taken back because the table of the example scripts got worse.
- `regenPerPoint` 60 (was 150), `moveShare` 2.5 (was 3), `pressure` 0.25 (was 0.35).

**Splitting is not cheaper.** The per-use value is linear in effects and magnitudes, g is concave in the rate and
additive in charges, discounts are capped per Program, stat bonuses are summed before they are priced, and every
synergy is computed across the build. `test/pricing.test.ts` checks eight ways of splitting one behaviour.

**Explain.** `priceBuild` returns the total, one entry per Program (Credits, U, g, lines by block and term) and the
build-level lines (stat terms, synergies). The lines add up to the total. `createPreview(balance, pricing,
windowTicks)` gives clients and bots the same function without a match.

## 6. Transactions

`systems/transaction.ts`. A build is `{ augments, programs }`; a commit replaces the whole build and costs
`max(0, P(E_new) - P(E_old))`.

- Only in the own base or while dead; all or nothing; a smaller build pays nothing back; building up again costs
  the difference again.
- `quote` (a command, or `quoteBuild`) answers with cost, price and the player's build revision. A commit may carry
  `quote: { revision, cost }`; it is refused with `staleQuote` or `priceChanged` if either no longer holds, and the
  refusal comes with the current numbers. A commit without it buys at the current price.
- **Reservations.** A live zone, trap or telegraph, and a live helpful status with a duration (shield, buff, haste,
  healing over time) keep their Program inside E until they end. Shots in flight, delayed effects and hostile
  statuses already applied reserve nothing. A Program that is still equipped with the same definition (under any
  id) is not counted twice. Releasing pays nothing.
- **Charges are not washed.** Charge state survives only under the same id with an unchanged charges block.
  Everything else starts empty: selling and buying back, renaming and duplicating give no ready charge.
- Changing a maximum does not refill Integrity, Bandwidth or Energy.

## 7. Tools for finding price errors

- `node packages/league/src/cli/recipes.ts --verbose`: the examples in `content/programs/examples` with price and
  every line of the breakdown.
- `node packages/league/src/cli/compare.ts --map backstreet --mode 1v1 --seeds 1-10`: every build of
  `packages/botclient/src/builds.ts` against every other with swapped sides; win rates with intervals next to
  build prices at fixed match times. `--dodging` lets every build step out of what it can, `--set name=value`
  replaces coefficients for the run, `--journal file` makes it resumable. Up to eight matches at once.
- `node packages/league/src/cli/search.ts --out <directory>`: the search for price errors (chapter 9). Start the
  same command again to continue an interrupted run. `--focus credits` and `--focus drawbacks` give every cast
  Program a cost in Credits or self-inflicted drawbacks.
- `node packages/league/src/cli/evaluate.ts --in <directory>/top.json`: measures the builds a search found
  again: on the other map, with more rounds, or under changed coefficients.
- `node packages/league/src/cli/calibrate.ts --coef droneValue --values 0.1,0.2,0.3 --family zone,poke`: sets
  one coefficient from data: the family of builds that hangs on it plays the reference group at each value.
- `node packages/league/src/cli/rates.ts --map backstreet`: what players reach per minute (attacks landed by
  class, Program hits, last hits, metres, Integrity lost, engagements): the numbers behind the availabilities.
- `node packages/league/src/cli/explain.ts --build burst` and `--augments`: a build's price line by line.
- Since balance round 1 the yardstick is the league of the script packages: `npm run yardstick` (the table of the ten example scripts on both maps), `npm run scripts --
  confirm --in <top.json>` (what a search found, played by the generic script against the example scripts;
  `search.ts` runs it after every search), `npm run scripts -- probes` (one purchase against the Augments it
  displaces), `npm run anatomy` (where damage to structures, Drones and Operatives came from).
- `node packages/league/src/cli/match.ts --map backstreet --mode 1v1 --a poke --b dodger`: one match between two
  builds, with casts and final build prices.
- The dodging bot (`botclient/src/dodge.ts`) is the reference opponent of the price function. A test fires shots
  at it from growing distances and compares the distance at which it starts to get away with `d_safe`.

## 8. First comparison (2026-11-15, first draft of the coefficients)

Measured with the coefficients as committed in `content/pricing.json`; nothing was tuned towards these tables
after they were taken. A build that wins far more than half of its matches at the same price is too cheap, one
that wins far less is too expensive. The bots cast by simple tactics and do not combine Programs, so the tables
say how the price fits bot play and are only a first hint for play between people.

Backstreet 1v1, 8 builds, seeds 1 to 10, sides swapped, 560 matches of 7.9 to 33.1 minutes, none unfinished:

| build | wins | rate | P at 3 min | P at 6 min | P at 9 min | P at 12 min | kills | deaths | casts |
|---|---|---|---|---|---|---|---|---|---|
| poke | 60/140 | 43 % | 2146 | 4412 | 6734 | 9166 | 1.9 | 2.5 | 94 |
| burst | 111/140 | 79 % | 2241 | 4436 | 6784 | 9223 | 2.6 | 1.0 | 50 |
| onhit | 21/140 | 15 % | 2139 | 4286 | 6561 | 8972 | 1.0 | 2.8 | 16 |
| tank | 84/140 | 60 % | 1916 | 4129 | 6324 | 8637 | 0.1 | 0.8 | 56 |
| assassin | 56/140 | 40 % | 2275 | 4641 | 7285 | 10084 | 4.3 | 1.3 | 33 |
| zone | 27/140 | 19 % | 2198 | 4364 | 6634 | 9043 | 0.8 | 2.1 | 57 |
| dodger | 104/140 | 74 % | 2085 | 4407 | 6833 | 9286 | 1.2 | 1.5 | 0 |
| augments | 97/140 | 69 % | 2077 | 4439 | 6855 | 9291 | 1.5 | 1.5 | 0 |

District 4v4, every seat of a team plays the same build, seeds 1 and 2, sides swapped, 112 matches of 12.3 to
38.5 minutes, none unfinished. Four matches per pairing is a small sample; only the large gaps mean something.

| build | wins | rate | P at 5 min | P at 10 min | P at 15 min | P at 20 min | kills | deaths | casts |
|---|---|---|---|---|---|---|---|---|---|
| poke | 13/28 | 46 % | 751 | 2421 | 3609 | 5065 | 2.6 | 3.5 | 140 |
| burst | 28/28 | 100 % | 1276 | 2542 | 3847 | 5257 | 3.8 | 1.6 | 86 |
| onhit | 9/28 | 32 % | 1146 | 2206 | 3444 | 4645 | 1.6 | 3.2 | 25 |
| tank | 9/28 | 32 % | 1064 | 2103 | 3058 | 4166 | 0.6 | 2.3 | 78 |
| assassin | 12/28 | 43 % | 1045 | 2236 | 4051 | 5472 | 3.5 | 1.3 | 38 |
| zone | 10/28 | 36 % | 1223 | 2303 | 3411 | 4471 | 1.8 | 3.2 | 92 |
| dodger | 15/28 | 54 % | 1171 | 2491 | 3813 | 5300 | 2.1 | 2.2 | 0 |
| augments | 16/28 | 57 % | 1140 | 2479 | 3786 | 5277 | 2.4 | 2.1 | 0 |

What the tables say about the price function:

- **Targeted stuns are too cheap.** `burst` wins 79 % alone and every match as a team of four. `stunPerSecond`
  is a fixed 100 value units per second, while what a stun is worth grows with the damage the enemy team deals
  in that second, and four stuns in a row are worth more than four times one. The price has no term for the
  owner's team or the opponent's build (the price follows the own build only).
- **Programs have no value against structures in the price, and little in play.** The two builds without
  Programs sit above one half in both tables. Basic attacks push structures all the time; Programs deal half
  damage to structures and on-hit Daemons do not fire on them, yet a Daemon is priced with the full attack
  uptime. `onhit` is the clearest case (15 % and 32 %).
- **Zones react strongly to the wave term.** Before damage on Drones had a price (`droneValue`), `zone` won 93 %
  of a first short table; with `droneValue` 0.2 it wins 19 % and 36 %. The right value lies between and needs
  more than one zone build to find.
- **Dodging works as the reference model says.** Against `poke`, the dodging build wins 95 % and the same
  Augments without dodging 60 %. A skill shot priced for the reference opponent is overpriced against bots that
  stand still and fairly priced against one that reacts in two command windows.
- **1v1 exaggerates.** One early kill decides most 1v1 matches, so small differences in strength show as large
  differences in win rate. `tank` is at 60 % alone and 32 % in a team of four, where nobody on its side deals
  damage.

The second comparison, with the search and the revised price function, is chapter 9.

## 9. Search, price revision and second comparison (2026-11-15)

### 9.1 The search for price errors

`packages/league/src/search/`, started with `node packages/league/src/cli/search.ts --out <directory>`.

- **Builds as purchase orders.** A genome is a list of purchases in order (Programs and Augment levels) and the
  Augment cycle that follows. With the Credits of a match that order decides what a player owns when; the bot buys
  the next step as soon as it can pay for it. `genome.ts` draws Programs from the registered blocks (strikes with
  every hostile delivery, protection, movement, on-hit Daemons, auras, zones, channels, toggles; time and event
  recharge; costs in Bandwidth, Energy, Integrity and Credits; self-inflicted drawbacks), changes them (a
  parameter within its block's domain, an effect more or less, another recharge, another Program, another order)
  and crosses two purchase orders. Every prefix of an order is a legal build. The generator is seeded.
- **A tactic for any build.** `botclient/src/analyse.ts` reads a compiled definition: what a cast must name, the
  shape and reach of its hostile part, damage, control, protection, movement, costs. `tactic.ts` plays from that:
  stay alive (heal, shield, flee by dash, blink or haste, peel with control), finish what is low enough, control
  first and the dodgeable shot while the target is held, the next control only when the first runs out, sure hits
  always and dodgeable ones by how the last ones fared, gap closers into fights it expects to win, attack buffs
  while attacking, areas on waves and structure damage on structures with resources kept back. The registered
  builds use it too; against their hand-written kits (`<name>.kit`) it wins 50 % (burst), 42 % (poke), 67 %
  (zone), 50 % (assassin), 33 % (tank) and 50 % (onhit) of twelve mirror matches each, which is within the noise
  of twelve matches. It is no better player than the kits; it plays builds nobody wrote a kit for.
- **Bots that answer.** Two weaknesses of the reference bots would have passed for price errors: they ignored
  damage from Programs (only basic attacks made them fight back or leave), and they stepped out of every zone
  and shot whatever it dealt. They now treat Program damage like an attack, and a build bot leaves a zone, a
  telegraph, a shot or a wind-up only if it holds or its damage is a share of the bot's Integrity (a tenth for
  zones, three hundredths for a sidestep). The pure reference dodger of the price model still leaves everything.
- **Evaluation.** A candidate plays a reference group (the eight registered builds, all of them dodging, because
  prices assume an opponent who counters perfectly) in rounds: one seed against every reference build on both
  sides. After each round the Wilson interval of its win rate decides. A candidate whose 90 % interval lies inside
  30 to 70 %, or wholly above or below, is clear and stops; the others play on, up to five rounds (80 matches).
- **Parallel and resumable.** Matches run on worker threads, never more than eight (`pool.ts`). Every finished
  match is a line in the run's journal, keyed by the job and the content files; the search itself is
  deterministic, so starting the same command again replays what the journal has and continues.
- **The report** (`report.ts`): for every build the win rate, its interval, the expectation from its price, and
  the excess. The expectation is one half at equal prices; one slope, fitted over all matches, corrects for
  builds that had spent more or less than their opponents. Then two tables. *Price terms*: every build's price at
  a fixed budget is split into shares by term (the stun, the attack stat, damage on Drones, a delivery, ...), and
  a ridge regression over all builds says which terms go with winning above the expectation (too cheap) and
  which with losing (too dear); each build lists its suspects. *Blocks*: in how many builds a block sits, and how
  many of those are clearly strong or clearly weak. `top.json` keeps the twenty builds of each end.

### 9.2 What was measured in play

`node packages/league/src/cli/rates.ts`, registered builds against each other, per player and match (mean and
90th percentile; 1v1 Backstreet, then 4v4 District). The first draft had estimated all of these.

| Quantity | 1v1 mean | 1v1 p90 | 4v4 mean | 4v4 p90 | First draft assumed | Now |
|---|---|---|---|---|---|---|
| Basic attacks that land on Operatives, share of the attacks possible | 0.04 | 0.07 | 0.05 | 0.09 | 0.25 (`attackUptime`), 0.3 for recharge | 0.08 |
| on Drones | 0.20 | 0.26 | 0.14 | 0.19 | 0.6 for recharge | 0.25 |
| on structures | 0.03 | 0.04 | 0.02 | 0.04 | not priced | 0.05 |
| Program hits on Operatives per minute | 2.3 | 5.8 | 2.6 | 7.1 | not counted | 6 |
| Program hits on Drones per minute | 6.5 | 27 | 4.3 | 18 | not counted | 26 |
| Last hits on Drones per minute (12.7 Drones per lane and minute) | 7.2 | 9.3 | 3.7 | 4.8 | 7.6 | 8.9 |
| Kills and assists per minute | 0.14 | 0.36 | 0.18 | 0.40 | 0.6 | 0.4 |
| Metres walked per minute (at 5 m/s) | 185 | 222 | 205 | 242 | 225 | 240 |
| Integrity lost to Operatives, pools per minute | 0.36 | 0.59 | 0.39 | 0.66 | 0.53 | 0.63 |
| Integrity lost to Drones, pools per minute | 0.31 | 0.50 | 0.24 | 0.34 | 0.75 | 0.45 |
| Exchanges of damage with Operatives per minute | 1.35 | 1.66 | 1.44 | 1.81 | 1.5 (`fightsPerMinute`) | 1.5 |
| Share of time in such exchanges | 0.14 | 0.21 | 0.16 | 0.23 | 0.25 (`fightShare`) | 0.2 |
| Length of an exchange, seconds | 6.1 | 9.0 | 6.4 | 8.7 | 10 (`fightSeconds`) | 8 |
| Share of time standing still | 0.40 | 0.47 | 0.32 | 0.41 | 0.35 | 0.45 |

Availabilities follow the 90th percentile, because a source is priced by the highest rate reachable in play.
Time in cover is zero in every match: no bot uses cover, so `avail.cover` stays an estimate. The decisive number
is the first row. The first draft priced every basic attack as if it hit an Operative a quarter of the time;
in play one attack in twenty does, four in twenty hit Drones and under one in twenty a structure. Attack stats
are worth what they do to waves and structures, and on-hit Daemons that work on Operatives only were priced three
times too high.

### 9.3 What the search found under the first draft

320 builds, 15 600 matches, 11 minutes (`docs/design/league/before-search-report.txt`; old price function, the
bots of this chapter). The twenty builds furthest above their price expectation won 91 % of 960 matches on
Backstreet and 92 % of 320 on District against the reference group.

- **Targeted control and targeted damage.** 120 of the 172 builds with `cc.stun` and 137 of the 207 with
  `del.target_enemy` were clearly strong; "via del.target_enemy" was the price term with the strongest trend
  (+0.53). The leading builds carry two targeted stuns and two targeted hits: the chain the first table pointed to.
- **Too dear:** mobility (-0.62), pulls, damage on Drones, timed buffs, on-hit Daemons, cones and line areas,
  shields, damage over time. Zones (24 of 29 builds clearly weak), lines, last-hit and hit recharge lost.
- An earlier run of the same search with bots that still stepped out of everything led elsewhere: to builds
  with one small zone on the wave, cheap Compute and a plain Augment cycle (9.7).

### 9.4 What changed in the price function

Every coefficient that changed carries its reason in `content/pricing.json`; the reference lists all 155.

| Change | Coefficients | Reason |
|---|---|---|
| Attacks priced by what they land on; a siege term for Drones and structures | `attackOnOperatives` 0.08, `attackOnDrones` 0.25, `attackOnStructures` 0.05, `attackDroneValue` 0.55, `structureValue` 1.2 (replace `attackUptime` 0.25) | measured shares; the siege value set where builds of Augments only met builds with Programs at one half |
| On-hit Daemons priced for the classes the trigger names | the same shares; `droneValue` on Drones | a Daemon on Operatives only costs a third of what it did; one that names structures pays for them |
| Program damage on structures as a term per use | `structureValue`, `siegeUseShare` 0.1 (replace `structureAccess` 0.15) | no reliability, all uses per minute |
| Control as what it enables | `controlEnables` 0.5, `chainSeconds` 3.5, `rootHold` 0.5, `slowHold` 0.25, `allyFollowUp` 40 | held seconds x the build's damage (and, by team size, its allies'); a term in the square of the held seconds per fight |
| Targeted delivery costs a premium | `targetedPremium` 1.3 | strongest trend in both first searches |
| Fights as measured | `fightShare` 0.2, `fightSeconds` 8 | telemetry |
| Recharge sources as measured | `avail.hit.*`, `max.programHit.*`, `avail.lastHit.enemyDrone` 0.7, `max.takedown` 1, `avail.damageTaken.*`, `avail.distance` 0.8, `avail.still` 0.45 | telemetry; `rch.hit` now counts Program hits |
| Wave damage | `droneValue` 0.3 | two calibrations that disagree (9.7) |
| Sustain | `healUseShare` 0.55, `regenPerPoint` 150, `shieldValue` 1, armour factor on heals and shields | heals count out of fights; a point restored is worth more behind Plating; regeneration set where the builds that stacked it won one half |
| Defence | `kineticShare` 0.8, `ehpUsesPerMinute` 0.95 | Plating was the cheapest defence in every strong build, Firewall in none |
| Mobility | `moveShare` 3, `mobilityPerMetre` 9 | set where the Augment cycle with mobility won one half; dashes sat in losing builds |
| Dodgeable deliveries | `pressure` 0.35 | against a field that mostly does not dodge, 0.25 left the skillshot build at 70 % |
| Timed buffs | `buffShare` 0.6 | in losing builds at every price |
| Scale | `creditsPerValue` 1.28 | keeps the first weapon and Integrity Augments together near 500 Credits |
| Credits per use | `creditCostMinutes` 5, `creditCostShare` 0.5, `creditCostCap` 0.25 | new cost kind (9.6) |
| Drawbacks | `silencePerSecond` 40, `vulnerablePerSecond` 80, `selfRevealShare` 0.2 | new drawbacks (9.6) |

First levels of the Augments now: weapon 293, Integrity 219, mobility 138, fire rate 98, Plating 58, bandwidth
35, Firewall 15, compute 13, energy 12 Credits (were 257, 245, 103, 86, 49, 43, 33, 16, 14). Examples at a
budget of 4500 Credits: the 1 s targeted stun of `burst` costs 1010 Credits (was 443), its damage Program 810
(976, with two Compute levels more), the two on-hit Daemons of `onhit` 341 and 313 (586 and 575), its fire-rate
buff 398 (637), the shield of `tank` 622 (560), its heal 674 (679).

`createPriceContext` and `createPreview` take the team size as an optional fourth argument; without it the price
is that of a duel. A client that shows prices for a team mode has to pass it, or its preview of a build with
control is lower than what the server charges.

### 9.5 A rule that was checked and left off: control fatigue

The question was whether control needs a diminishing return in the rules: a price is paid per build, but control
chains across a team. The rule was built (`hardControlTicks` in `programs/status.ts`): a stun or knock-up on an
Operative that is still held, or was released less than `controlFatigueSeconds` ago, lasts
`controlFatigueFactor` times as long as the one before; a visible marker counts them; roots, slows, pushes and
pulls are untouched. Measured on District with the stun build as a team of four against three other builds, six
seeds, 36 matches each: 19 wins with the rule (6 s, 0.5), 22 without. That difference is inside the noise, and
these bots do not time their stuns onto each other. The rule is therefore **switched off** in
`content/balance.json` (`controlFatigueSeconds` 0); its test switches it on. It should be measured again when
scripts chain control on purpose.

### 9.6 New costs and drawbacks

- **Credits per use** (`res.cost` with `credits`): a use takes Credits from the owner and is refused without
  them (`noCredits`); the owner is told in a private `credits` event (`programCost`). Credits are spent, never
  created. The discount is the Credits of five minutes of uses that matter, for one half, at most a quarter of
  the Program; all runtime costs together stay under one half.
- **Drawbacks** inside `del.self`: `cc.silence` (new block: no Program casts), `st.vulnerable` (new block: more
  damage taken; one hook in the damage step), `vis.reveal` (shows the owner to the other team), next to the slow,
  root and stun that existed. The cap of 40 % stands.
- **Neutralised drawbacks earn nothing.** Control on oneself counts only beyond the Program's own wind-up and
  channel: a self-root on a 3 s channel costs what the channel costs without it. A silence counts for what it
  keeps the build's other castable Programs from doing, and nothing without them.
- **Searched on purpose.** `--focus credits` (90 builds, every cast Program with 10 to 750 Credits per use) and
  `--focus drawbacks` (90 builds, one to three drawbacks on every cast Program): see 9.8.

### 9.7 Second comparison

Both sides of every comparison use the same bots and the same league code; "before" is the price function and
the coefficients of the first draft, "after" the revised ones. The result files are in `docs/design/league/`.

**The eight builds of the first table.** Backstreet 1v1, seeds 1 to 20, sides swapped, 1120 matches (before: 7.2
to 26.6 minutes; after: 7.9 to 32.6); District 4v4, seeds 1 to 6, 336 matches (before: 9.4 to 37.9 minutes;
after: 11.3 to 53.5). None unfinished. 95 % intervals are about 6 points to either side on Backstreet and 11 on
District.

| build | Backstreet before | Backstreet after | District before | District after |
|---|---|---|---|---|
| poke | 41 % | 59 % | 56 % | **68 %** |
| burst | 82 % | 60 % | 95 % | **85 %** |
| onhit | 15 % | 43 % | 18 % | 38 % |
| tank | 55 % | 65 % | 31 % | 33 % |
| assassin | 36 % | **21 %** | 37 % | 51 % |
| zone | 27 % | 43 % | 31 % | 43 % |
| dodger | 73 % | 55 % | 65 % | 42 % |
| augments | 71 % | 55 % | 67 % | 40 % |

- On Backstreet no build is above 65 % any more (before: three, up to 82 %), and the spread went from 15 to 82 %
  down to 21 to 65 %. The builds without Programs fell from 71 and 73 % to 55 %; the on-hit build rose from 15 to
  43 %. The dash build fell to 21 %: its Augment cycle buys mobility, which the last calibration made dearer
  (9.8), and its dash is still priced as a defence that it does not use as one.
- On District the stun build still wins 85 % as a team of four (95 % before) and the skillshot build 68 %. The
  goal is not met there. Seven of the eight builds do not dodge, which favours skillshots that are priced for
  opponents who do: with every build dodging (`--dodging`, three seeds) the skillshot build wins 26 % and the
  stun build 88 %. What keeps the stun build up in teams is four targeted hits on one target more than the chain
  of stuns (9.5), and a price that follows one build cannot see four of them.

**The twenty builds furthest above their price before**, against the reference group, the same builds and the
same seeds under both price functions (48 matches each on Backstreet, 16 each on District):

| | before | after |
|---|---|---|
| Backstreet: mean win rate | 91 % | 48 % |
| Backstreet: builds above 65 % | 20 of 20 | 7 of 20 |
| District: mean win rate | 92 % | 51 % |
| District: builds above 65 % | 20 of 20 | 8 of 20 |

The builds that fell furthest are the ones with two targeted stuns (96 % to 6 % and 4 %); the ones that stayed
high carry two or three targeted damage Programs scaled by Compute next to a single stun (92 % to 75 %, 85 % to
73 %, 90 % to 88 %).

**The wave-clearing builds** (`wave-specialists.json`, 80 matches each on Backstreet, 32 on District): 88 % and
95 % before, **91 % and 99 % after**. The revision did not touch them (9.9).

### 9.8 What still stands out

The search on the revised prices (320 builds, 14 800 matches, 11 minutes; `after-search-report.txt`) found builds
that win as much as the ones it found before. Its twenty strongest win 83 % on District, 18 of them above 65 %.
The goal "no build above 65 %" holds for the eight registered builds on Backstreet and for nothing the search
looks for.

- **What leads now:** a targeted hit with damage over time (110 + 0.8 Compute, then 34 per second), a heal with
  a fire-rate buff, a wide zone on the wave on a 6.5 s recharge with two charges, and the Augment cycle compute,
  Integrity, compute, weapon, Plating, bandwidth: 94 to 97 % in duels. Terms that go with winning: targeted
  delivery (+0.51), heal (+0.45), damage over time (+0.45). Terms that go with losing: mobility (-0.88), chains
  of control (-0.48), lines, novas, pulls, shields.
- **Each correction uncovered the next build.** The first search led to stuns; with stuns dearer, the next led to
  a targeted hit with heal and shield; with heals dearer, to always-on regeneration (`regenPerPoint` 35: 96 %,
  set to 150); then to a plain Augment cycle with mobility (`moveShare` 1.3: 95 %, set to 3); and the last one
  shows mobility as too dear at 3 and targeted damage as too cheap again. Coefficients that were set from one
  family of builds (regeneration, mobility) are fitted to that family and overshoot for others. A value between
  the two measurements (mobility near 2) is the next step, and it needs the search run again after every step:
  one round of tables, search and re-measurement takes about 25 minutes.
- **Builds of Augments alone, in a good order, still beat the reference group** in duels: integrity, weapon,
  Plating, weapon, fire rate, mobility wins 88 % of 32 matches against it. The registered builds follow fixed
  orders written for the first draft; the search's builds choose theirs. Part of every excess in the search is
  therefore the weakness of the reference group and no price error.
- **Credits per use and drawbacks are not what wins.** In the search with a cost in Credits on every cast
  Program (90 builds), the 54 builds with that discount in their price are 10 points below their expectation on
  average and the term has no trend (+0.11). In the search with drawbacks on every cast Program (90 builds), the
  builds that carry them are 5 to 41 points below their expectation and no drawback term has a verdict; the
  strongest build of that search is a control build without Programs. Neither search found a combination that
  turns a drawback into a discount for nothing; the two neutralised cases that were known (control during the own
  channel, silence without other Programs) are priced at zero by construction and tested.
- **Classes that lose throughout:** line skillshots (37 of 46 builds clearly weak), last-hit recharge (18 of 21),
  novas, pulls, executes, line areas. Against a reference group that dodges, dodgeable deliveries lose at any
  price above their pressure share; `pressure` was raised for the opposite reason (the field that does not
  dodge). One number cannot serve both fields.

### 9.9 The open case: a cleared wave pushes the lane

One small zone on the wave every ten seconds, cheap Compute to scale it and an ordinary Augment cycle win 91 %
of duels and 99 % of team matches against the reference group, before and after the revision alike.

- **What happens.** In a sample duel the build and its opponent took the same last hits (103 and 104) and earned
  the same Credits (11 200 and 11 000). The zone dealt 11 000 damage to Drones. The build's basic attacks dealt
  5430 damage to structures, the opponent's 1950: with the enemy wave gone, the own wave and its Operative stand
  at the structure. The damage that wins is dealt by attacks and Drones, the Program only clears their way.
- **What the price can do.** The price values damage on Drones per point (`droneValue`). The twenty wave builds of
  an earlier search won 85 % at 0.17, 64 % at 0.6, 42 % at 1.2 and 35 % at 2.5: one half lies near 1.0, five
  times the value at which the registered wave builds win one half. At 0.6 the registered zone build wins 14 %
  and at 1.0 it wins 4 %. The value is 0.3 now, between the two.
- **Why a price per point does not fit.** What is bought is a threshold: the wave dies before it arrives, or it
  does not. The first zone that reaches the threshold is worth a great deal, every further point of wave damage
  nothing. A term that saturates across the build (the first stretch of wave damage per minute at about 1.0, the
  rest near zero) would price that and stay safe against splitting, because it reads the build's sum. It would
  also make the cheapest wave clear the first purchase of every build, which is the dominant buying order the
  specification rules out. The cause lies in the rules: nothing answers a pushed wave except the opponent's own
  wave clear. Rule variants were proposed with this work; none of them is built.

### 9.10 Limits of these numbers

- Bots, not people. The tactic plays any build, and no build well. Sustain and wave clear are easy for a bot to
  use fully; combinations, timing and positioning are hard, so what needs them is undervalued here.
- A duel exaggerates: one kill decides most 1v1 matches. District needs 2.5 seconds per match against 0.3, so it
  has six seeds where Backstreet has twenty, and every seat of a team plays the same build there.
- The excess of a build is measured against the reference group. A better purchase order alone gives an excess.
- The calibrations during the work (9.4, 9.5, 9.9) were run at the coefficients of their moment; the tables of
  9.7 and 9.8 are the ones that belong to the coefficients in the repository.

## 10. Balance round 1 (2026-11-16)

In short, as far as it changes what this guide says:

- The reference group is the ten example scripts; the registered builds only serve the search as a fast way to
  find candidates. A finding is what holds when the generic script plays it against the example scripts.
- The open case of 9.9 has two halves. The wave half is answered by a rule (area damage is shared among the
  Drones it hits; `waveRules.areaDroneHits`, on provisionally), the other half by the price (burst, the ground
  of a zone).
- `regenPerPoint` and `moveShare`, each set from one family in 9.8, did overshoot; both are set from script
  play now.
- The round's first set of price changes made the table worse and was cut back; what it leaves open is listed
  there.
- The tables of chapters 8 and 9 were measured with the TypeScript bots and are kept as the record of that
  round.

## 11. Balance round 2 (2026-11-16)

In short, as far as it changes what this guide says:

- The field a build is measured against is computed: the stable mixture (Nash equilibrium) of a population's
  table in script play, with a search against that mixture (`npm run meta`). The ten example scripts are
  members of the population with purchase orders that are searched again after every price change
  (`npm run orders`); they are no longer a fixed reference group.
- The Uplink is held by every Operative without a purchase, outside P(E), behind a switch
  (`content/balance.json`, `innateUplink`; `packages/sim/README.md`).
- A build's opening may contain upgrades: `{ replace, program, at }`.
- Coefficients that act together are set together against a panel (`npm run fit`), then confirmed in script play.
