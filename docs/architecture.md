# Architecture

Status 2026-11-15. Read `docs/spec/cyberlane-v3.md` first. This document says how the game is built and in what
order. Numbers marked *(tunable)* live in `content/` as data, never in code.

## 1. Packages

One repository, npm workspaces, TypeScript in strict mode, Node 22, no build step needed to run tests.

| Package | Contents | May depend on |
|---|---|---|
| `packages/sim` | The rules core: world state, tick, movement, combat, vision, economy, Program runtime, pricing. Pure, deterministic, no I/O, no timers, no dependencies. | nothing |
| `packages/protocol` | Types of commands, snapshots and events as they travel between server and client; encoding. | `sim` (types only) |
| `packages/server` | Authoritative match server: rooms, command windows, per-client filtering, WebSockets, replay log. | `sim`, `protocol`; since M2 also `botclient` (bots on free seats) and `league` (log format, content loader) |
| `packages/client` | Browser client: three.js scene, HUD, Program editor, input, interpolation. | `protocol`; since M2 also `sim` for its pure grid and path search (prediction) |
| `packages/script-host` | Lua 5.4 as WebAssembly, the public scripting API, automation levels. Runs in a Web Worker and in Node. | `protocol` |
| `packages/botclient` | Headless script client for bots and for the league. | `protocol`, `script-host` |
| `packages/league` | Runs many headless matches, collects results, searches for price errors. | `sim`, `botclient` |
| `packages/accounts` | *(M7)* Passkey accounts, ownership records, ratings, the matchmaker; one SQLite file. | `protocol` (types only); `@simplewebauthn/server` |
| `content/` | Maps, balance numbers, block and price coefficients, character manifests. JSON. | |

The server is the only place where the truth lives. The client and every script see the world only through
`protocol` snapshots that the server has filtered for their team. In-process bot matches use the same filter
through an in-memory transport, so a bot can never see more than a remote client would.

**State after M1.** Three packages exist: `sim`, `botclient` and `league`. Until `protocol` and `script-host`
exist, they are cut like this:

- `sim` also holds the filter (`buildPlayerView`, `buildTeamView`) and the types of commands, snapshots and
  events. `protocol` will re-export and encode them in M2.
- `botclient` holds the bot interface (`onWindow(view) → commands`, plain data both ways, so that the Lua host of
  M4 can serve it one to one) and the three TypeScript bots. It imports the view and command types and the seeded
  generator from `sim`.
- `league` holds the in-memory match loop (`runMatch`), the command log, the replay check and the commands
  `npm run match`, `npm run replay` and `npm run batch`. It is the only code that reads files.
- `packages/node-min.d.ts` declares the few Node APIs used (test runner, assert, fs, path, process), because
  `typescript` is the only development dependency.

**State after M2.** `protocol`, `server` and `client` exist (`packages/server/README.md`,
`packages/client/README.md`). Deviations from the table above, each for a reason:

- `protocol` re-exports the core's view, command and content types unchanged and adds the envelope (lobby, match
  start, views, acknowledgements, errors), the validation of client input, the canonical wire form of a view
  (numbers rounded to 0.01, entities sorted by handle) and snapshot deltas.
- `server` imports `botclient` for the bots on free seats and `league` for the command log format and the content
  loader, so that `npm run replay` plays a server match exactly like a headless one. Server-side bots receive the
  wire form a remote client rebuilds, not the core's view object.
- `client` imports `sim` for `buildGrid`, `findPath` and `lineClear` only: predicting the own Operative needs the
  route the server will plan, and these are pure functions of the map. It never runs the simulation.
- Allowed dependencies: `ws`, `vite`, `three` and their types. `@types/ws` brings `@types/node`, which clashes
  with `packages/node-min.d.ts`; `server` and `client` are therefore type-checked as their own projects
  (`packages/server/tsconfig.json`, `packages/client/tsconfig.json`, `packages/client/tsconfig.node.json`), and
  `npm run typecheck` runs all four.

**State after M3.** `sim` has two new folders: `programs/` (definitions, validation, runtime, the block modules and
their register) and `pricing/` (the price function, the reference model of dodging, previews for clients and
bots). `sim` reads `content/pricing.json` as a module import for the default coefficients; `createContext` takes
other pricing data as an optional fourth argument. `botclient` holds the builds, the casting tactics and the
dodging bot; `league` holds the build comparison and the recipe probe. Guide: `docs/design/programs.md`.

**State after the M2/M3 merge.** Protocol, server and client speak Programs: the protocol validates and rebuilds
`attackMove`, `cast`, `cancel`, `quote` and `commit` with whole builds (build commands may use 48 KiB), the start
message publishes the pricing in effect, snapshot deltas carry zones and patch lists of Program states, and rooms
can fill free seats with the Program bots. The core gained what the client needed (`packages/sim/README.md`, merge
section): attack-move as a command, a private last-hit event, the own route and the team's vision radii in the view
plus the exported vision rule. The client imports from `sim`, besides grid and path search, the vision rule, the
Program validator and register (`compileProgram`, `BLOCKS`) and the price preview (`createPreview`), all pure; and
from `botclient` the bot builds' Programs for the shop's catalogue. Details: `packages/client/README.md`,
`packages/server/README.md`.

**State after the accounts part of M7** (`docs/accounts.md`). A seventh package,
`accounts`, holds identity (anonymous passkeys, verified by `@simplewebauthn/server`), the account database
(`node:sqlite`, migrations, backup, restore), the rating (Weng-Lin, teams as a whole) and the matchmaker as a pure
function. `server` imports it and adds the account interface over HTTP (`/api/*`, `src/api.ts`) and the queues
(`src/queue.ts`); a server started without `--accounts-db` is unchanged. `protocol` gained the shapes of that
interface (`account.ts`), a `ticket` in `hello`, the messages `queue`, `unqueue`, `party` and `result`, and is at
version 2. `client` has a module of new files (`src/account/`, a try-out page) that the game does not use yet.
`accounts` is type-checked as its own project with `@types/node`, like `server`. `sim` is untouched.

## 2. Determinism

- Fixed tick of 1/30 s. All durations are integer ticks.
- No `Math.random`, no `Date`, no iteration over unordered collections. A seeded PRNG exists only for cosmetic
  server-side choices; the rules use none (spec v3, section 4).
- Arithmetic is restricted to `+ - * /`, `Math.sqrt`, `Math.abs`, `Math.min/max`, `Math.floor/round/ceil`
  (and `Math.imul` for hashing). Angles are handled as unit vectors; where a trigonometric function is
  unavoidable the core uses its own table-based implementation so that a replay gives the same result on every
  engine. A test scans the core's sources for anything else.
- Entities live in arrays ordered by id. Ids are assigned in creation order.
- A match is defined by mode, map, seed and the ordered command log. `sim` can re-run it and must produce an
  identical state hash at every window boundary. This is a test.
- **A tick has a fixed order** (`systems/step.ts`): commands at a window boundary; timers and spawns; decisions
  (they read the vision of the previous tick); movement and displacement; projectiles, Program shots and new
  attacks; the Program phase (wind-ups, recharge, statuses, zones, delayed effects, then the effect queue in
  order); all damage of the tick at once; deaths in id order; regeneration and income; then vision from the final
  positions. Because damage is
  applied together, two units can kill each other in the same tick, and two Cores falling together is a draw.
- **No team may gain from an order.** Ids break ties, and searches break ties by cell index, so three things are
  mirrored or alternated on purpose: the team whose wave is created first alternates by wave and lane; Drone
  formations, Drone routes and camp members are mirror images; a route for a unit of team B is searched in the
  mirrored map and mirrored back. Measured over 240 bot matches per mode with the bots' personas swapped between
  the teams in half of them, wins were 117:123 (District), 117:123 (1v1) and 108:132 (2v2).

## 3. World model

- Units: metres and seconds at the edges, ticks inside. The plane is `x, y`; height is presentation only.
- An Operative is a circle of radius 0.5 m *(tunable)*, identical for every character.
- Entity kinds: operative, drone, structure, neutral, projectile, zone, summon, object (sensor, wall, portal,
  mine), pickup. Every entity has id, kind, team (A, B or neutral), position, radius and, where it applies,
  Integrity, stats, effects and an owner.
- **Maps** are data: walkable areas as capsules and discs, from which the core builds a navigation grid of 0.5 m
  cells at load; structures, camps, cover patches, spawns, lane waypoints for Drones. Temporary walls change the
  grid. Path finding is A* on the grid with string pulling. The two maps come from the layout scripts in
  `tools/design/` at 0.1 m per diagram pixel, which makes District 240 m by 150 m *(tunable)*.
  `tools/design/layout.py` is the one source of the coordinates; the drawing scripts and
  `tools/design/export_maps.py` (which writes `content/maps/*.json`) both read it.
- **Grid layers:** `open` (ground; walls block sight and movement), `free` (ground without a structure on it;
  bodies collide with the rest) and `nav` (free with one cell of clearance; routes run here). Structures stay in
  the grid as obstacles when destroyed. Units are separated from each other by a soft push.
- **Vision:** each team has a visibility state per entity, computed every tick from its vision sources (units,
  structures, Sensors) by radius and line of sight on the grid; cover hides what stands in it from outside. Stealth,
  reveal and detection are effects on top. A snapshot for a client contains its own Operative in full, its team's
  entities, and of everything else only what its team sees.
- **Handles:** a view never contains entity ids. Each team has its own handle (alias) per entity, handed out when
  the team first sees it, because ids count everything that was ever created, including what happened in the fog.
  Commands name targets by handle. Events are filtered at the moment they happen, per team.

## 4. Commands and windows

Commands: `move(point)`, `stop`, `attack(target, allowOwn)`, `attackMove(point, target?)`, `cast(program, target |
point | direction)`, `cancel`, `summonCommand(...)`, `quote(build)`, `commit(build, quoteId)`, `ping`, `say`.

Commands carry the id of the window they were issued in. The server buffers them and applies them at the next
window boundary, ordered by player seat and sequence number. One movement command and one action command per
player and window take effect; later ones in the same window replace earlier ones. Shop transactions are atomic
and re-validated on commit (v2, quotes).

M1 implements `move`, `stop`, `attack(target, allowOwn)` and `commit(build)`. M3 adds `cast(program, target?,
x?, y?)`, `cancel` (ends the own channel), `quote(build)` (answered by a private `quote` event) and an optional
`quote: { revision, cost }` on `commit`, which binds the purchase to an earlier quote. A build is the whole
purchase state (Augment levels and Program definitions); a commit costs `max(0, P(new) - P(old))` and is checked
and booked as a unit in `systems/transaction.ts`. Per player and window one movement command, one action (attack,
cast or cancel), one quote and one commit take effect, in that order.

A **mode** (`content/modes.json`) names its maps, the team size, the window length in ticks, the default bots and,
optionally, `balanceOverrides`: a patch on top of `content/balance.json` with the same shape. The short modes use
it to set their own pace (section 10).

## 5. Program runtime

- A Program definition is a JSON tree of blocks: activation, charges and recharge sources, costs, delivery, hit
  rules, effects, child effects, triggers, conditions, stacks. Block ids follow the survey
  (`act.*`, `del.*`, `hit.*`, `dmg.*`, `cc.*`, ...).
- `validate(definition)` rejects what cannot be executed: unknown blocks, missing parameters, cycles without a
  finite repetition allowance, numbers outside their domains.
- A cast captures the definition version and creates an execution context that carries the lineage for
  attribution: owner, Program, the chain of blocks that led here. Values are read when an effect resolves, not
  when it was cast (v1 section 53, v2 versioning).
- Effects within a tick run from an event queue in a fixed order. Triggers enqueue; nothing recurses on the stack.
- Each block is one self-contained `BlockSpec` (parameters with domains, a resolver, a price contribution, and
  dedicated resolver and price tests), organised into focused single-block or axis-family modules under
  `packages/sim/src/programs/blocks/`.

*Current state* (details in `docs/design/programs.md` and `docs/rules/buyable.md`): **129 blocks** are registered in
`BLOCKS` (`programs/registry.ts`); `test/registry.test.ts` refuses a registered block without a resolver test and a
price test. Core runtime responsibilities are decomposed into focused modules (`programs/{runtime,casting,triggers,exec,status,derive,statusHooks,projectiles,zones}.ts`, `pricing/{price,stats,pass,synergy}.ts`, `view/{view,entityView,types}.ts`). Charges replace cooldowns: every Program has up to N charges and one progress number that all its recharge sources feed. Hits trigger on-hit Daemons in proportion to a Program's proc coefficient, by counting, without chance. What a hit triggers resolves in the Program phase of the next tick.

## 6. Pricing

`P(E)` is computed in `sim` from data in `content/pricing.json` and is the same code the client uses for previews.

1. **Per Program:** value of the delivery times value of what it delivers, times uses per minute, minus discounts.
   - Delivery reliability for a travelling skillshot of speed `v`, half-width `w`, wind-up `c` against a target of
     radius `r` moving at reference speed `m` with reaction time `t` (one command window):
     the target needs `(w + r) / m` to leave the path and has `c + d / v - t` to do it at distance `d`, so
     `d_safe = v * ((w + r) / m + t - c)`, clamped to `[0, range]`. Inside `d_safe` the shot cannot be walked out
     of; the price weights the range inside `d_safe` like targeted delivery and the range beyond it by the
     pressure it creates. Targeted delivery has `d_safe = range`.
   - Uses per minute is the highest recharge rate the sources allow in play, each source discounted by its
     conditions and deniability.
2. **Across the build:** synergy terms. Crowd control multiplies the value of deliveries that depend on the
   target standing still. On-hit Daemons multiply with hit counts through the proc coefficient. Scaling terms use
   the purchased Base stats. Sustained effects reserve their value while they live (v2, reservations).
3. **Explain:** every quote returns a breakdown by Program and by term.

The league (section 8) exists to find the errors in these numbers.

*As built in M3* (`pricing/price.ts`, guide in `docs/design/programs.md`, section 5):

- The reaction time `t` is **two command windows**, not one: a cast applied at a window boundary is in the
  snapshot of the next boundary, and the answer to that snapshot is applied one boundary later. `content/pricing.json`
  carries this as `reactionWindows`; the price uses the window length of the mode (0.2 s scripted, 0.53 s human).
  The dodging bot confirms it: it is hit up to within 1.5 m of `d_safe` and gets away beyond it.
- Uses per minute enter through `g(U) = min(U, fightsPerMinute * charges) + fightShare * U`.
- Damage has a second, smaller weight for units that do not dodge (Drones, camps), without a reliability factor.
- Augments are part of the same function through product terms (Weapon Power x Fire Rate, Integrity x defences).
- A transaction keeps Programs inside E while their sustained effects live, binds to a quote on request, and
  carries charge state only under the same id and an unchanged charges block.

## 7. Networking and client

- WebSocket, JSON messages first, a compact binary encoding later behind the same types.
- Server to client per window: a snapshot delta and the events the team may perceive. Client to server: commands.
- The client renders 100 to 200 ms in the past and interpolates; it predicts only the own Operative's movement.
- *As built in M2:* the first view on a connection is a full snapshot, every later one a delta (changed fields,
  added and removed entities); District 4v4 averages 1.2 to 1.4 KB per window per client. Each command is
  acknowledged with the window it was stamped with, so the client knows the tick it takes effect. The client draws
  everything up to 1.5 windows in the past (less where every view comes in time) and plays events at their tick; the
  own Operative moves at the click on the route the server will plan and is reconciled against the server one lead
  earlier. The match seed is not sent (it would reveal bot personas).
- *M2 placeholder rendering:* flat-shaded shapes and a fog field computed by the client from its own units in the
  view; the toon shader and GLB models below come with M6 (an optional model switch exists, see the client README).
- *As built in the M2/M3 merge:* the client predicts the own basic attack as well as the own movement; casts are
  confirmed on screen in the frame of the release and take effect at the next window boundary; Program geometry is
  drawn as flat holograms from the view. With Program bots District averages about 1.8 KB per window per client
  (full snapshots about 29 KB, because every build travels in full); the fog is computed with the core's own vision
  rule from the vision radii the view carries.
- Rendering: three.js, toon shader with two shadow steps, inverted-hull outline, LED mask recoloured per team,
  ground rings, vector holograms for Program geometry. Characters and units are GLB files from `art/models/`.
- HUD and Program editor are HTML over the canvas.

## 8. Tests and league

- Unit tests per module with the Node test runner. Every block has tests for its resolver and its price term.
- Replay tests: recorded matches must reproduce their state hashes.
- Information tests: for a set of scripted situations, assert that a team's snapshots never contain an entity,
  event or number it should not have.
- The league runs bot matches in-process as fast as the machine allows, reports win rates per build and searches
  the build space for configurations whose win rate is out of line with their price.
- *As built in M3:* `league/src/compare.ts` plays every build of `botclient/src/builds.ts` against every other
  over seeds with swapped sides and prints win rates next to the builds' prices at fixed match times
  (`node packages/league/src/cli/compare.ts`). `league/src/recipes.ts` checks and prices the example Programs in
  `content/programs/examples`. Searching the build space automatically is not built yet.

## 9. Milestones

Each ends with something that can be played or watched.

| # | Result | Contents |
|---|---|---|
| M1 | A headless match that ends | `sim` with maps, movement, Drones, Nodes, Gate, Core, basic attacks, Credits, deny, death and respawn, vision, command windows; simple bots through the filtered view; replay; state hashes. *Built 2026-11-15, see `packages/sim/README.md`.* |
| M2 | Graybox in the browser | `protocol`, `server`, `client` with placeholder shapes, camera, input, HUD basics, fog; one human plus bots on Backstreet and District. *Built 2026-11-15, see `packages/server/README.md` and `packages/client/README.md`.* |
| M3 | Programs | Runtime, validation, charges and recharge, first blocks from every axis, pricing with quotes, shop in the base, Augments. *Built 2026-11-15 in the rules core, the bots and the league, see `docs/design/programs.md`; playable in the browser since the M2/M3 merge (action bar, quick cast, holograms, shop with catalogue and editor), see `packages/client/README.md`.* |
| M4 | Scripting | Lua host, public API, automation levels, ten bots with different builds, league |
| M5 | Breadth | The remaining blocks, jungle camps and buffs, Relay and Wrecker, Gate recharge |
| M6 | Looks and sound | Characters, units, structures, effects, icons, voices, sounds, music from `art/` |
| M7 | Public | Passkeys, rating, queue, hosting, replay viewer, spectator view |

## 10. Starting numbers *(all tunable, `content/balance.json`)*

Status after M1. Values that M1 changed against the first table are marked **changed**; values the first table
did not have are marked *added*. The reasons are in `packages/sim/README.md`.

| Thing | Value |
|---|---|
| Operative | Integrity 600, regeneration 2/s, move speed 5 m/s, basic attack 50 Kinetic, range 6 m, 1 attack/s, projectile 25 m/s, vision 14 m, Plating 20, Firewall 20, radius 0.5 m |
| Mitigation | damage taken = damage * 100 / (100 + defence) |
| Drones | a wave every 30 s per lane, the first after 10 s *(added)*: 3 melee (Integrity 300, 12 damage, range 1.5 m), 3 ranged (200, 20, range 6 m), a siege drone every third wave (700, 40, range 9 m, attacks structures first); move speed 3.5 m/s. *Added:* 1 attack/s, ranged and siege projectiles 20 m/s, acquisition range 8 m, vision 9 m, radius 0.4 m (siege 0.5 m), no growth over time (`growthPerMinute` 0) |
| Outer Node | Integrity 2500, 140 damage, 0.9 attacks/s, range 9 m, prefers Drones unless an enemy Operative damages an allied Operative in range. *Added:* projectile 30 m/s, vision 12 m, radius 1.5 m |
| Middle Node *(added, Backstreet)* | Integrity 3000, 170 damage, 0.9 attacks/s, range 9 m, pays like a Node |
| Gate | Integrity 3500, 200 damage, range 9.5 m, 0.9 attacks/s *(added)*; down for 240 s, then back at 50 % Integrity; while down the enemy's waves on that lane gain one siege drone |
| Core | Integrity 5000, 220 damage, range 10 m, 0.9 attacks/s *(added)*; attack rate halved while both Gates are down |
| Credits | start 500, passive 2/s, last hit 20 (melee), 16 (ranged), 45 (siege), deny pays the enemy 40 % (to the nearest enemy Operative within 14 m *(added)*), kill 300, assist 150 shared (within 10 s *(added)*), Node 150 to each team member, Gate 250 |
| Respawn | 8 s plus **3 s** per minute of match time, at most **60 s** (**changed** from 2 s and 40 s) |
| Base | regenerates 8 % of maximum Integrity and resources per second |
| Operative, resources *(added in M3)* | Compute 0, Bandwidth 300 (+3/s), Energy 100 (+10/s); all three pools regenerate 8 % per second in the base and are full after a respawn |
| Augments *(M3: no prices of their own; a build costs `P(E)`)* | weapon +15 damage, fire rate +0.1 attacks/s, integrity +150, plating +10, firewall +10, mobility +0.25 m/s, compute +20, bandwidth +100 and +1/s, energy +25 and +2.5/s. First levels on the regulation Operative: weapon 257, integrity 245, mobility 103, fire rate 86, plating 49, bandwidth 43, firewall 33, compute 16, energy 14 Credits; stats that multiply each other raise each other's price |
| Programs *(added in M3, `balance.programs`)* | Program damage on structures x 0.5; at most 24 Programs per build, 120 blocks per Program, 20000 effect resolutions per activation (server limits, not balance) |
| Camps *(added, simple form until M5)* | first spawn 30 s, respawn 90 s after the camp is cleared, leash 10 m. Strays: 2 x (350, 18 damage, 35 Credits). Discs: 3 x (220, 14, ranged 5 m, 25). Hounds: 2 x (450, 24, 40). Vendor: 1 x (900, 40, ranged 4 m, 90) |

**Mode overrides** (`content/modes.json`). District (4v4) runs on the table above. The Backstreet modes are short
formats and compress the pace; without this, equal bots needed 25 to 60 minutes there:

| Mode | Passive income | Respawn | Structure Integrity (outer / middle / Gate / Core) | Siege drones while a Gate is down |
|---|---|---|---|---|
| 4v4 District | 2/s | 8 s + 3 s per minute, at most 60 s | 2500 / - / 3500 / 5000 | 1 |
| 1v1 Backstreet | 10/s | 8 s + 5 s per minute, at most 90 s | 1000 / 1200 / 1400 / 2000 | 4 |
| 2v2 Backstreet | 8/s | 8 s + 5 s per minute, at most 90 s | 1000 / 1200 / 1400 / 2000 | 5 |

Measured with the default bots over 120 seeds per mode: District 15.8 to 37.1 minutes (median 24, 119 of 120
inside 15 to 35), 1v1 10.6 to 21.9 (median 14, 119 of 120 inside 8 to 20), 2v2 8.2 to 19.4 (median 12, all
inside 8 to 20). These numbers fit these bots. For human play they are only a starting point.
