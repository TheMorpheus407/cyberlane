# Shop Catalogue, Buy/Sell Protocol & Scaling Views

Reference for the shop UI, bots, and Lua scripts. All rules live in `@cyberlane/sim` (`packages/sim/src/shop/`) and tunable defaults live in `content/catalogue.json`, `content/balance.json`, and `content/pricing.json`. The client never hardcodes upgrade steps, prices, or bounds.

---

## 1. Tunable Data (`content/catalogue.json`)

`DEFAULT_CATALOGUE` (`CatalogueData`) exports the parsed contents of `content/catalogue.json`:

- `stats`: display metadata (`label`, `unit`, `group: "offence" | "defence" | "utility" | "resources"`) and ordering for all **17 purchasable body stats** (`weapon`, `fireRate`, `attackRange`, `projectileSpeed`, `integrity`, `integrityRegen`, `plating`, `firewall`, `chassis`, `resilience`, `mobility`, `vision`, `compute`, `bandwidth`, `bandwidthRegen`, `energy`, `energyRegen`).
- `amountSteps`: step sizes for every part of a Program `Amount` (`flat`, `weaponPower`, `compute`, `maxIntegrity`, `plating`, `firewall`, `perStack`, `perMetre`).
- `statParamSteps`: stat-specific step sizes for `st.buff` and `st.debuff` (`amount` and `perStack`).
- `procStep`: step size for Program-level on-hit `proc` share (`0.1`).
- `paramSteps`: step size, direction inversion (`invert: true` means lowering the number is an upgrade, e.g. `rch.time.seconds`, `act.active.castTime`, `res.cost.*`, `trg.on_attack_hit.every`), `zeroIsMax` ladders (`Instant` for `del.target_enemy.speed`/`del.split.speed`, `Indestructible` for `def.projectile_block.integrity`/`wld.wall.integrity`/`wld.enclosure.integrity`/`wld.trap.integrity`), and human labels for numeric parameters across all **129 blocks**.
- `additions`: block additions offered in valid slots across all 8 mechanic waves (damage, control, protection, mobility, vision/stealth, summons/terrain, signature mechanics, hit rules, conditions, and triggers).
- `programs`: **45 active starters** covering every delivery shape and wave mechanic plus **18 first-class passive Daemons** (`splitfire`, `chargedarc`, `blastcore`, `siphon`, `sharpshot`, `cryo`, `overdrive`, `breach`, `reaper`, `barbedplate`, `orbit`, `overclock`, `beacon`, `blight`, `safetynet`, `arcsurge`, `signalburn`, `trophy`). See `docs/rules/buyable.md` for the plain player-facing inventory of every buyable stat, block, and passive.

---

## 2. Core TypeScript API (`@cyberlane/sim`)

Use `createPreview(balance, pricing, windowTicks, teamSize)` (already held by the client `Shop` and `BotClient`) or the pure functions directly:

```ts
import {
  DEFAULT_CATALOGUE,
  createPreview,
  describeAmount,
  programAmounts,
  // Pure functions taking a PriceContext directly:
  buildCatalogue,
  statEntries,
  programCatalogue,
  additionSteps,
  findStep,
} from "@cyberlane/sim";
```

### `Preview` methods

| Method | Returns | Notes |
|---|---|---|
| `preview.statEntries(build, data?)` | `StatEntry[]` | All 17 body stats in display order, each with `id`, `stat`, `label`, `unit`, `group`, `level`, `maxLevel`, `value`, `perLevel`, `up: CatalogueStep \| null`, `down: CatalogueStep \| null`. |
| `preview.additionSteps(build, data?)` | `CatalogueStep[]` | Every active starter (`entryKind: "active"`) and passive Daemon (`entryKind: "passive"`) that can legally be added to `build` (empty when `maxProgramsPerBuild` is reached). |
| `preview.programCatalogue(build, programId, data?)` | `ProgramCatalogue \| null` | All valid steps for one equipped purchased Program/Daemon (`id`, `name`, `kind`, `price`, `amounts`, `steps`, `remove`). Returns `null` for innate Programs such as `uplink`. Call lazily per inspected Program. |
| `preview.catalogue(build, data?)` | `BuildCatalogue` | Everything in one object: `{ price, standing, stats, programs, additions, steps }`. |
| `preview.findStep(build, stepId, data?)` | `CatalogueStep \| null` | Validates and prices one step by stable id without compiling unrelated Programs. |
| `preview.standing(augments?)` | `Standing` | All 17 standing body stats computed from Augment levels. |
| `preview.describeAmount(amount, augments?)` | `AmountBreakdown` | Resolves any number or `Amount` object against standing stats. |

Every `CatalogueStep` returned by the catalogue is **already validated through `normaliseBuild`** and priced through `priceBuild`:

```ts
interface CatalogueStep {
  id: string;                 // Stable step id (see grammar below)
  kind: "stat" | "param" | "scaling" | "proc" | "blockAdd" | "blockRemove" | "programAdd" | "programRemove";
  direction: "up" | "down";
  label: string;              // e.g. "Weapon power", "Damage", "Weapon power scaling", "Extra targets", "Remove Split Fire"
  targetId: string;           // Augment id, Program id, or catalogue entry id
  path: string;               // Tree path e.g. "root.do[0].onHit[0]" (empty for stats / program-level steps)
  field: string;              // Param key, amount part ("amount.weaponPower"), "proc", or block/program id
  block: string;              // Block id e.g. "dmg.direct", "del.split"
  before: string;             // Formatted value before e.g. "30%", "8 m", "2", "—"
  after: string;              // Formatted value after e.g. "40%", "9 m", "3", "—"
  resolvedBefore?: string;    // Full amount readout before e.g. "20 + 30% Weapon power = 35"
  resolvedAfter?: string;     // Full amount readout after e.g. "20 + 40% Weapon power = 40"
  cost: number;               // Credits paid: max(0, P(new) - P(old))
  refund: number;             // Credits refunded: floor(sellRefund * max(0, P(old) - P(new)))
  price: number;              // Total build price P(new)
  build: BuildRequest;        // Canonical next build ready for `quote` / `commit`
  program?: ProgramDef;       // Present on `programAdd` steps
  entryKind?: "active" | "passive";
  entrySummary?: string;
}
```

### Stable Step ID Grammar

| Kind | ID format | Example |
|---|---|---|
| Body stat up/down | `stat:<augmentId>:up\|down` | `stat:attackRange:up`, `stat:weapon:down` |
| Add starter / passive | `add:<entryId>` | `add:needle`, `add:splitfire`, `add:chargedarc` |
| Remove Program / Daemon | `remove:<programId>` | `remove:splitfire` |
| Numeric parameter | `prog:<progId>:<path>:<param>:up\|down` | `prog:splitfire:root.trigger.effects[0]:count:up` |
| Amount base / scaling | `prog:<progId>:<path>:<param>.<part>:up\|down` | `prog:contact:root.do[0].effects[0]:amount.weaponPower:up` |
| On-hit proc share | `prog:<progId>:proc:up\|down` | `prog:splitfire:proc:up` |
| Add child block | `prog:<progId>:<path>:<slot>:add:<addId>` | `prog:needle:root.do[0]:onHit:add:cc.slow` |
| Remove child block | `prog:<progId>:<path>:remove` | `prog:needle:root.do[0].onHit[1]:remove` |

---

## 3. Wire Protocol (`PROTOCOL_VERSION = 8`)

Buying, upgrading, downgrading, and selling are all the **same atomic whole-build transaction** (`quote` then `commit`), permitted only when `view.self.canShop` is true (standing in own base or dead).

Program definitions in the full snapshot and its deltas carry exact bought values, including coefficients
such as 0.005. Live simulation readouts still use the compact two-decimal wire representation.

- Upgrade price: `cost = max(0, P(new) - P(old))`
- Downgrade refund: `refund = floor(sellRefund * (P(old) - P(new)))` where `sellRefund` is in `content/balance.json` under `credits` (currently `1.0`).
- **Reservations:** If a Program has a live sustained effect (shield, zone, buff, debuff, lifesteal, empowered attack), its price is reserved until the effect expires; selling or downgrading while reserved sees the effective old price lowered by the reservation so selling cannot dodge the cost of an active effect.
- **Death bounty:** Kill/assist rewards are fixed constants in `content/balance.json` and do not depend on the victim's build price, so selling before dying confers no bounty dodge.

### Commands (Client → Server)

```ts
// 1. Ask server for authoritative quote (includes live reservations)
{ type: "quote", build: step.build }

// 2. Commit bound to the server's quote (include `refund` when > 0)
{
  type: "commit",
  build: step.build,
  quote: { revision: q.revision, cost: q.cost, refund: q.refund },
}
```

### Private Events (Server → Client)

```ts
// Answer to `quote`
{
  type: "quote",
  tick: number,
  seq: number,
  ok: boolean,
  cost: number,       // >= 0
  refund: number,     // >= 0
  price: number,      // P(new)
  revision: number,   // current build revision
  errors: string[],
  reason: string | null,
}

// Answer to accepted `commit`
{
  type: "purchase",
  tick: number,
  cost: number,
  refund?: number,    // > 0 when credits were refunded
  credits: number,    // new wallet balance
  price?: number,     // new buildPrice
  revision?: number,  // old revision + 1
}

// Refusal (e.g. "notInBase", "insufficientCredits", "staleQuote", "priceChanged", "invalidBuild")
{ type: "rejected", tick: number, seq: number, command: "commit", reason: string, errors?: string[] }
```

The client's `Checkout` (`packages/client/src/shop/purchase.ts`) already implements this two-phase quote → bound commit flow for both purchases (`price > 0`) and sales (`price === 0, refund > 0`), including allowing sales when `credits === 0`.

### Attack Passive Events & Weapon-Charge State (`PROTOCOL_VERSION = 5`)

So client visuals (such as `FigureFxPlanner` for Split Volley and Charged Arc) do not have to guess from damage tick proximity, `PROTOCOL_VERSION = 5` adds three strictly fog-filtered signals:

1. **`attack.extraTargets?: number[]` on `ViewEvent` (`type: "attack"`):**
   ```ts
   {
     type: "attack";
     tick: number;
     attacker: number;
     target: number | null;
     extraTargets?: number[]; // Secondary del.split targets around primary, nearest first
   }
   ```
   - Populated on attack launch whenever the attacking Operative has a ready `del.split` passive (`trg.on_attack_hit` / `trg.chance[on="attack"]`, not suppressed by `cc.break`) or `del.attack` empower rider carrying `del.split`, targeting an enemy unit (never on ally denies).
   - **Fog rule:** Only sent to teams that see `attacker`. Every handle in `extraTargets` is filtered to units currently seen by the receiving team (`seenByTeam(u, team)`) and mapped to that team's aliases; `extraTargets` is omitted when empty.

2. **`EntityView.attackCharge: number` (`0..1`):**
   - Always present as a number on `EntityView` (default `0`, so snapshot deltas cleanly detect `1 -> 0` transitions on release).
   - For visible non-disguised Operatives, reports the maximum normalized weapon-charge progress across:
     - `del.attack` empower buff (`1` while primed, `0` once consumed),
     - `trg.on_attack_hit` with `act.charges` (e.g. Charged Arc: `ps.fill` while charging, `1` when `ps.charges >= 1`),
     - `trg.on_attack_hit` with `every > 1` (e.g. Sharp Shot: `ps.nth / (every - 1)` so the shot before release reads `1`),
     - `trg.chance` with `on: "attack"` (progress toward the next deterministic trigger, `1` when the next attack will fire).
   - **Fog rule:** Allies see the continuous `0..1` build-up; enemies see strictly binary primed state (`1` when the next basic attack is empowered/primed, `0` otherwise), so partial private recharge fill never leaks across teams. Unseen enemies never appear in `view.entities`; disguised enemies (`vis.disguise`) report `attackCharge: 0`; suppressed passives (`cc.break`) report `0`.

3. **`attackArc` `ViewEvent` (ordered `del.chain` release):**
   ```ts
   {
     type: "attackArc";
     tick: number;
     attacker: number | null; // null if attacker is not visible to the receiving team
     targets: number[];       // Ordered visible target handles along the jump chain
     program: string | null;  // Program id (e.g. "chargedarc"), null if attacker is unseen
   }
   ```
   - Emitted when `del.chain` resolves (including multi-tick jump chains with `delay > 0`, giving the full jump order at release).
   - **Fog rule:** Filtered per receiving team to only currently visible targets in jump order; omitted entirely if the team sees zero targets of the chain. `attacker` and `program` are `null` whenever the attacker is unseen by that team (matching `damage` event fog rules).

---

## 4. Scaling & Live Readouts in Views

### `SelfView` (`view.self`)

`PlayerView.self` exposes every body stat needed to display character sheets and live values:

- Offence: `attackDamage`, `attackCooldown` (ticks; fire rate = `tickRate / attackCooldown`), `attackRange`, `projectileSpeed`, `critChance`, `lifesteal`, `kineticPen`, `techPen`
- Defence: `integrity`, `maxIntegrity`, `regen`, `plating`, `firewall`, `radius`, `resilience`, `healPower`, `shield`
- Utility: `moveSpeed`, `visionRange`
- Resources: `compute`, `bandwidth`, `maxBandwidth`, `bandwidthRegen`, `energy`, `maxEnergy`, `energyRegen`, `rechargeHaste`
- Shop state: `credits`, `canShop`, `inBase`, `revision`, `buildPrice`, `build`
- Visible entity weapon charge (`EntityView`): `attackCharge` (`0..1`)

Note: `SelfView` stats reflect active buffs/debuffs; `preview.standing(view.self.build.augments)` reflects permanent build stats (used for pricing and base shop readouts).

### Structured Scaling Breakdown (`AmountBreakdown` and `ValueBreakdown`)

Every Program in `ProgramCatalogue.amounts` (and every `amount.*` step's `resolvedBefore` / `resolvedAfter`) exposes structured scaling data from `describeAmount(raw, standing)`:

```ts
const bd = preview.describeAmount({ flat: 20, weaponPower: 0.5 }, {});
// bd === {
//   flat: 20,
//   terms: [
//     {
//       key: "weaponPower",
//       label: "Weapon power",
//       coefficient: 0.5,
//       ratio: true,
//       unitText: "50% Weapon power",
//       statValue: 50,
//       contribution: 25,
//     },
//   ],
//   total: 45,
//   hasScaling: true,
//   text: "20 + 50% Weapon power = 45",
// }
```

Supported scaling keys on `Amount` cover **all 23 body stats** (`weaponPower`, `fireRate`, `attackRange`, `projectileSpeed`, `critChance`, `lifesteal`, `kineticPen`, `techPen`, `maxIntegrity`, `regen`, `plating`, `firewall`, `radius`, `resilience`, `healPower`, `moveSpeed`, `visionRange`, `compute`, `bandwidth`, `bandwidthRegen`, `energy`, `energyRegen`, `rechargeHaste`) plus situational `perStack` and `perMetre`.

In addition, every Program in `ProgramCatalogue.values` exposes a unified `ProgramValueView[]` covering **both `Amount` parameters and every scalable numeric parameter** (DoT duration, slow strength & duration, hard-CC duration, buff/debuff magnitudes, reveal duration, summon Integrity, zone/area radii, cast ranges, etc.) via `describeValue(...)` / `preview.describeValue(blockId, param, node, augments)`:

```ts
// Example: dmg.dot with amount scaled by Fire rate & Attack range, and duration scaled by Attack range
// values[0].breakdown.text -> "12/s + 2 per /s Fire rate + 0.5 per m Attack range = 17/s"
// values[1].breakdown.text -> "3 s + 0.1 s per m Attack range = 3.6 s"
// When a bounded parameter reaches its natural cap (e.g. cc.slow.pct = 90%):
// breakdown.capped === true, breakdown.total === 0.9, breakdown.text -> "50% + 50% per 100 Compute = 90% (max)"
```

---

## 5. Worked Examples

### Buy a stat, install Split Fire, level its spread, and sell back

```ts
const preview = createPreview(match.balance, DEFAULT_PRICING, match.mode.windowTicks, match.mode.teamSize);

// 1. Inspect all 23 stats (with + and - steps)
const stats = preview.statEntries(view.self.build);
const rangeUp = stats.find((s) => s.id === "attackRange")!.up!;
// rangeUp.id === "stat:attackRange:up", before "6 m", after "6.5 m", cost > 0

// 2. Install an attack passive (no cast-key slot needed; Daemons live outside active slots)
const splitAdd = preview.findStep(view.self.build, "add:splitfire")!;
// splitAdd.entryKind === "passive", splitAdd.program.id === "splitfire"

// 3. After Split Fire is installed, inspect all its steps (count, spread, share, proc, scaling, additions, remove)
const cat = preview.programCatalogue(view.self.build, "splitfire")!;
// cat.amounts[0].breakdown.text -> "100% Weapon power = 50" (scaled by del.split.share at runtime)
const spreadUp = cat.steps.find((s) => s.block === "del.split" && s.field === "spread" && s.direction === "up")!;
// spreadUp.before === "4 m", spreadUp.after === "5 m"

// 4. Sell Split Fire completely for a refund
const removeSplit = cat.remove!;
// removeSplit.id === "remove:splitfire", removeSplit.cost === 0, removeSplit.refund > 0
```

### Lua Scripting API (`cyberlane` & `cyberlane.shop`)

```lua
local cl = require("cyberlane")
local shop = require("cyberlane.shop")

local cat = shop.catalogue()                          -- all 23 stats, equipped program steps, additions
local bd = cl.describe_amount({ flat = 20, weaponPower = 0.5 })  -- bd.text == "20 + 50% Weapon power = 45"
local next_build, step = shop.apply_step(cl.build(), "add:chargedarc")
if next_build and step.cost <= view.self.credits then
  cl.commit(next_build, { revision = view.self.revision, cost = step.cost })
end

-- Selling a step down
local sold_build, down = shop.apply_step(cl.build(), "stat:weapon:down")
if sold_build then
  cl.commit(sold_build, { revision = view.self.revision, cost = 0, refund = down.refund })
end
```

---

## Changes since version 1

All changes below are additive and backwards-compatible with version 1 consumers:

1. **Five new `StepKind` values** on `CatalogueStep.kind` (all existing kinds keep their exact shape and id format):
   - `"shape"` (`prog:<progId>:<path>:shape:<targetBlock>`): switches a Program's delivery shape (`del.line`, `del.line_area`, `del.cone`, `del.circle`, `del.nova`, `del.target_enemy`, `del.target_ally`, `del.self`, `del.global`, `del.attack`, `wld.zone`, `wld.trap`), carrying over payload effects and geometry hints.
   - `"activation"` (`prog:<progId>:root:act:<mode>`): switches a Program's root activation (`act.active`, `act.channel`, `act.toggle`, `trg.on_attack_hit`, `trg.on_damage_taken`, `trg.periodic`, `act.passive.standing`). Recast (`act.recast`) and further stages (`act.stage`) appear as `"blockAdd"` steps on `act.active`.
   - `"hitRule"` (`prog:<progId>:<path>:hit:<hitBlock>`): switches a `del.line`'s hit rule between `hit.first`, `hit.pierce`, and `hit.return`.
   - `"sourceAdd"` (`prog:<progId>:<chargesPath>:sources:add:<rchBlock>`): adds any of the 9 recharge sources (`rch.time`, `rch.hit`, `rch.last_hit`, `rch.takedown`, `rch.damage_taken`, `rch.distance`, `rch.still`, `rch.cover`, `rch.catch`) to `act.charges`; removing a source uses `"blockRemove"`.
   - `"conditionWrap"` (`prog:<progId>:<path>:wrap:<wrapperId>`): wraps a payload node in a condition (`cnd.hp`, `cnd.time_in_state`) or `del.delay`; removing a wrapper via `"blockRemove"` unwraps its `then` children cleanly back into the parent slot.
   - For `"shape"`, `"activation"`, `"hitRule"`, and `"conditionWrap"`, `direction` is `"down"` when `refund > 0 && cost === 0`, and `"up"` otherwise.
2. **All 66 existing blocks are now purchasable and reachable:** `st.boost` and `wld.sensor` were promoted from rule-only to `BLOCKS` with price terms; `content/catalogue.json` adds natural shape/Daemon starters (`mend`, `sweep`, `pulse`, `beam`, `spark`, `field`, `snare`, `orbit`, `overclock`, `beacon`) alongside the original 5 actives and 10 attack passives.
3. **Provisional pricing metadata:** `PricingCoefficient` now carries optional `provisional?: boolean` in `content/pricing.json`, and `provisionalCoefficients(pricing)` / `preview.provisional()` return the sorted list of provisional coefficient names for balancing tools.
4. **Two new body Augments (17 stats total):**
   - `chassis` ("Chassis size", group `defence`, unit `m`): grows Operative hit radius from `0.5 m` up to `1.25 m` (`+0.05 m/lv`, `maxLevel: 15`, capped by District's narrowest `4.0 m` passage), adds `+40` max Integrity per level, grants proportional displacement resistance (`0.5 / radius`), mass-weighted (`(radius / baseRadius)²` for Operatives) body-blocking, and `+extraRadius` hull reach on basic attacks and body-centred Programs (`del.nova`, `wld.zone` follow-auras, `del.cone`, `del.line_area`), with its wider hitbox liability discounted in `P(E)`.
   - `resilience` ("Control resilience", group `defence`, unit `%`): `0 %` to `50 %` (`+5 %/lv`, `maxLevel: 10`), shortening durations of reducible crowd control (`cc.slow`, `cc.root`, `cc.stun`, `cc.silence`, and reducible Wave 2 controls; `cc.airborne` and `cc.suppress` ignore resilience). Exposed on `SelfView.resilience` and `Standing.resilience`.
5. **Waves 1–8 implemented (129 / 129 blocks reachable via catalogue) & `"mode"` steps:**
   - Added 63 new blocks across Protection (Wave 1), Control (Wave 2), Damage & Hit Rules (Wave 3), Triggers & Conditions (Wave 4), Stealth & Vision (Wave 5), Mobility (Wave 6), Summons & Terrain (Wave 7), and Signature Tier 3 mechanics (Wave 8), raising the registry from 66 to **129 blocks** (all 129 reachable from empty via `+`/`-`, with **44 active starters** and **18 passive Daemons**).
   - Added `"mode"` to `StepKind` (`packages/sim/src/shop/modes.ts`) for enum/mode switches (e.g. damage type `kinetic`/`tech`/`override`, `% max`/`current`/`missing` target Integrity, stack `add`/`consume`, dash direction, hit rules `hit.bounce`/`hit.stick`, condition switches) plus `zeroIsMax` ladders (`Instant` / `Indestructible`) and a symmetric `rch.time` coarse ladder above 16 s.
6. **Base fee & zero-free-steps strict monotonicity:**
   - Replaced the `Math.max(programFloor, raw)` clamp with an additive base fee (`programFloor = 25`), introduced smooth knees (`boundedDiscount`, `softCap`, harmonic `softMin`, `areaEase`, `lineWidthBonus`/`lineSpeedBonus`, `castWindupShare`, `delayDiscount`, `homingFlightDiscount`, `storedChargeFee`), and verified via automated whole-catalogue testing that **no upgrade step costs `0` Credits and no downgrade step refunds `0` Credits** where the corresponding upgrade cost Credits.
7. **Protocol v5 attack visual signals (`PROTOCOL_VERSION = 5`):**
   - Added fog-filtered `attack.extraTargets?: number[]`, `EntityView.attackCharge: number`, and `attackArc` `ViewEvent` (see section 3 above), synced to `@cyberlane/script-host` (`schema.ts`, `encoder.generated.ts`, `view.generated.wasm`, `docs/scripting/api.md`).
8. **Legacy advanced editor labels (`packages/client/src/shop/editorModel.ts`):**
   - `editorModel.ts` still maps plain-word names/labels for the original 64 blocks only (causing `packages/client/test/editor.test.ts` "every block, slot and parameter has a name in plain words" to report `129 !== 64` until the client either adds labels for the 65 new blocks or retires the legacy editor table).

---

## Changes since version 2

All step IDs and wire shapes remain backwards-compatible with version 2 consumers; the changes below harden pricing monotonicity, transactions, and validation:

1. **Smooth `wld.trap.revealRange` ladder (`zeroIsMin`):**
   - `wld.trap.revealRange` now steps monotonically via `zeroIsMin: true` (`0` "Visible" → `14 m` → `13 m` → ... → `1 m`), matching the smooth pricing curve and removing the previous binary cliff between `0` and `0.01 m`.
2. **Non-tautological `cnd.distance` wrappers:**
   - `prog:<id>:<path>:wrap:cnd.distance.below` and `cnd.distance.above` keep their exact step IDs while calibrating initial thresholds below the enclosing delivery's reach (e.g. `Within 2 m` inside a `3.5 m` nova) so wrapping a short-range spell always applies a genuine restriction and never produces a zero-Credit tautology.
3. **Strict bound `quote.refund`, complete reservations, and 45 s post-use Program sell lock:**
   - Bound commits verify `quote.refund` unconditionally (an omitted `refund` checks as `0`). Any unresolved descendant effect (including `del.delay`, projectiles in flight, stuck fuses, tethers, zones, summons, wards, DoTs/HoTs, and finite statuses spawned by standing zones) reserves both its originating Program and cast-time snapshotted Augment levels until resolved. `credits.usedProgramLockSeconds = 45` locks selling a Program for 45 seconds after its last use (`sellRefund = 1.0` otherwise), exposed on `SelfView.programs[].sellLockedUntil`.
4. **Hardened validation bounds:**
   - `del.target_enemy.speed` accepts `0` (instant) or `>= 5 m/s`; `def.heal.seconds` accepts `0` (instant) or `>= 0.5 s`; `def.revive` inside `act.passive` requires `act.charges`; summon blocks disallow summon-spawning inside `onDeath`; maximum Program block depth is capped at `12`; impossible `ownDrone`-only `rch.hit(with: "program")` and `rch.damage_taken` sources are rejected.
5. **Pricing invariant guarantees (`docs/rules/invariants.md`):**
   - Unused toggles and standing drawbacks can never lower total build price; standing zone container blocks (`wld.clone`, `cc.banish`, `wld.decoy`, `cc.tether`, `wld.trap`, `cd.reset`) are priced in full; timed stat buffs feed fight-stat synergy; `trg.on_cast`/`trg.on_program_hit`/`trg.chance` read actual equipped cast/hit rates; build-wide immunity, stealth, and revive uptimes carry steep convex surcharges.
6. **Original Cyberlane naming, `guise` starter, and enemy `attackCharge` privacy:**
   - Replaced all foreign starter IDs and display labels across `content/catalogue.json` with original Cyberlane names (`spellward`, `sharpshot`, `safetynet`, `arcsurge`, `signalburn`, `Stealth Cloak`, `Stalker Shroud`, `Pulse Scanner`, `Phase Walk`, `Tether Rescue`, `Reboot Core`, `Trace Rewind`), added the `guise` (`Drone Guise`) active starter for `vis.disguise`, removed `vis.true_sight` from standing/toggle modes (spec v3 §6 exclusion), and made `EntityView.attackCharge` binary (`0 | 1`) for enemy viewers.
7. **Six new body stats (23 Augments total) & `PROTOCOL_VERSION = 6`:**
   - Added six first-class body Augments in `content/balance.json`, `content/catalogue.json`, `Standing`, and `SelfView`:
     - Offence: `critChance` ("Critical strike", `0..100 %`, deterministic `1.75x` basic-attack cadence on non-structures), `lifesteal` ("Lifesteal", `0..30 %`, returns post-mitigation Integrity damage at `100 %` basic attacks / `50 %` Programs & Daemons / `33 %` DoTs, halved vs Drones, `0 %` vs structures), `kineticPen` ("Plating penetration", `0..45 %`), `techPen` ("Firewall penetration", `0..45 %`).
     - Defence: `healPower` ("Heal & shield power", `0..60 %`, amplifies outgoing `def.heal` and `def.shield`).
     - Resources: `rechargeHaste` ("Recharge haste", `0..60 %`, permanently accelerates Program charge recharge rate).
   - Bumped `PROTOCOL_VERSION` from `5` to `6` and synced `@cyberlane/script-host` (`schema.ts`, `encoder.generated.ts`, `view.generated.wasm`, `stdlib.generated.ts`, `native-fingerprint.generated.ts`, `docs/scripting/api.md`).
8. **Universal stat scaling across all 23 body stats and every valued parameter:**
   - `Amount` accepts all 23 body stat keys (plus `perStack` and `perMetre`).
   - Every block node in a `ProgramDef` accepts an optional `scale?: Record<paramName, Partial<Record<BodyScaleKey, number>>>` map scaling any non-drawback, non-structural numeric parameter (DoT duration, slow strength & duration, CC durations/distances, buff/debuff amounts, reveal durations, summon Integrity/speed/APS, zone/area radii, cast ranges, etc.) from any of the 23 body stats, evaluated live at cast/resolve time and clamped to natural parameter bounds (`numericParamCap`).
   - **Step ID grammar & grouping fields:** Every scaling step (`kind: "scaling"`) carries `scalesParam: string` (e.g. `"amount"`, `"seconds"`, `"pct"`, `"radius"`) and `scaleStat: ScaleKey` (e.g. `"fireRate"`, `"attackRange"`, `"lifesteal"`), with stable ID `prog:<progId>:<path>:<param>.<stat>:<up|down>`, human-readable dimensional `before`/`after` (e.g. `"0%" -> "10%"`, `"0" -> "0.1 s per m"`, `"0" -> "5% per 100"`), and full `resolvedBefore`/`resolvedAfter` readouts. Once a bounded parameter reaches its natural cap at current standing stats, `+` scaling stops being offered while `-` remains available to refund.
   - **Unified `ProgramCatalogue.values` (`ProgramValueView[]`):** Each Program exposes `values` containing `{ path, block, param, label, breakdown: ValueBreakdown }` for every `Amount` and scalable numeric parameter, with `ValueBreakdown = { base, unit, terms: ValueTermView[], unclamped, total, max, capped, hasScaling, text }` so the shop can render live multi-stat equations (and `"(max)"` when capped) without re-implementing scaling math. `AmountTermView.unitText` carries the formatted term expression for `Amount` breakdowns as well.
   - **Post-add editability guarantee:** Every one of the catalogue additions (including `dmg.dot`) exposes all of its non-inert numeric parameter steps and all 23 body-stat scaling steps immediately after being added, with zero free `+` steps and zero `0`-Credit `-` refunds (enforced permanently by `packages/sim/test/universalScaling.test.ts`).
9. **Three newly enabled interference mechanics (132 blocks, 66 starters/passives, 82 additions) & sell-lock catalogue awareness:**
   - Added `frm.copy` (`signalcopy`, Signal Copy: `budget` `200..3000 Cr` + `25 %` runtime surcharge on excess, `seconds` `4..20 s` hold window & hard lifetime cap, fog-safe via `lastSeenCast`), `cc.forced_attack` (`targetredirect`, Target Redirect: `seconds` `0.5..3 s`, `radius` `2..12 m`, fog-safe, caster kill/assist credit), and `msc.neutral_interaction` (`campcommand`, Camp Command: `seconds` `2..12 s`, camp monsters only, pit Wrecker & Relay excluded), along with `ProgramStateView.borrowed` and `ProgramStateView.sellLockedUntil`.
   - `buildCatalogue`, `programCatalogue`, `findStep`, and `Preview` now accept optional `CatalogueOptions` (`{ sellLockSeconds?: Record<string, number> }`), setting `ProgramCatalogue.sellLockSeconds` and annotating blocked sell/downgrade/swap steps (`programRemove`, `blockRemove`, `shape`, `activation`, `hitRule`, `direction: "down"`, `refund > 0`) with `lockedSeconds` and `lockedReason` (e.g. `"Locked for 38s after use"`) while leaving pure `+` upgrade steps unlocked.
10. **Core-owned shop metadata & consistent `"mode"` step kind (for the shop UI):**
    - **`BlockSpec.label` and `BlockSpec.counterplay`:** Every one of the `132` blocks in `BLOCKS` now exposes a plain-word `label: string` and structured `counterplay: string` directly on `BlockSpec` (existing `note` stays intact for backwards compatibility).
    - **Parameter and slot labels on `BlockSpec`:** Every `ParamSpec` (all 89 non-numeric enum/bool/key/set params as well as numeric and amount params) and every `SlotSpec` (all 27 slot names including `onHold`, `onDeath`, `onPickup`) carries a plain-word `label: string` directly on `BLOCKS[id].params[k]` and `BLOCKS[id].slots[k]`.
    - **`description`, `counterplay`, `family`, and `tradeOff` in `content/catalogue.json`:**
      - `stats` (all `23` entries): `StatMeta` and `StatEntry` now carry `description` and `counterplay`, plus `tradeOff` on `chassis`.
      - `programs` (all `66` entries): `CatalogueProgramEntry` carries `family: CatalogueFamily`, `description`, and `counterplay` (keeping short `summary` intact), forwarded on `programAdd` steps as `entryFamily`, `entryDescription`, and `entryCounterplay`.
      - `additions` (all `82` entries): `BlockAdditionRule` carries `family: CatalogueFamily`, `description`, and `counterplay`.
    - **Consistent `kind: "mode"` on enum switches:** Added `"mode"` to `StepKind` (`packages/sim/src/shop/types.ts`) and updated `packages/sim/src/shop/modes.ts` to emit `kind: "mode"` on every `:set:` mode-switch step (`type`, `pctOf`, `from`, `scope`, `on`, `status`, `relation`, `near`, `as`, `toward`, `who`, `gainStat`, `tradeStat`, `stat`).

## Changes of 2026-11-23: levels without a cap

- `StatEntry.maxLevel` and `maxLevel` in `content/balance.json` are a stat's **reference level**, no cap. `up` is
  non-null at and beyond it; it is `null` only where a level would not move the build's price (a stat on its limit:
  `critChance` at `100 %`, `chassis` at `1.25 m`) and above level `999` (`MAX_AUGMENT_LEVEL`, also the wire's limit).
- What a level is worth: `augmentBonus(rules, augment, level)` in `packages/sim/src/content/statLimits.ts`, used by
  `standingStats` (prices, readouts) and by the live Operative alike. Full steps up to the reference level and at
  least up to half the room below a limit, then a smooth rational saturation towards the limit.
- Amount parameters: `amountPartCap(key)` is an engineering limit (`1 000 000` for the base, `10 000` for a
  coefficient); the `max` of an amount `ParamSpec` and `amtCap` of a body stat are reference scales for step sizes,
  editors and searches. A commit refused with `aboveMaxLevel` now means the engineering limit.
- Bots and the Lua shop library (`shop.lua`, the planner's cycle) no longer stop a stat at `maxLevel`; a stat leaves
  the cycle when `findStep`/`cyberlane.step` offers no further level.

## Changes since version 3 (`PROTOCOL_VERSION = 8`, balance round 3)

1. **Blocking is bought (`wld.wall`, `wld.enclosure`).** Both blocks carry two enum parameters, `stopsMove` and
   `stopsShots`, each `none`, `all` or `enemy` (spec v3 section 7, "Field objects and what they stop"). The
   catalogue offers them as `kind: "mode"` steps with the usual id grammar
   (`prog:<id>:<path>:stopsMove:set:enemy`, `prog:<id>:<path>:stopsShots:set:all`); a step to `none` on one
   property is offered only while the other stops something. Definitions without the two parameters compile to
   the defaults (`all`, `none`) and cost what they cost before.
2. **`ZoneView.stopsMove` and `ZoneView.stopsShots`** (`"none" | "all" | "enemy"`) on every zone of a view:
   what a Wall or Enclosure segment was bought to stop, `none` and `enemy` for a projectile barrier, `none` twice
   for everything else. `@cyberlane/script-host` carries both fields (`schema.ts`, generated encoder and reader).
   This changes the shape of a view message, hence protocol 8.
3. **`mob.portal`** pads arm 0.5 s after the cast (`PORTAL_ARM_SECONDS`); before, the caster was carried on the
   next tick. No change to definitions or steps.
