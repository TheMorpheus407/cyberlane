# @cyberlane/script-host

Lua 5.4 as WebAssembly for player scripts and bots. A script package is checked, hashed and locked; it runs in a
sandbox on exactly the view its player may see; its commands pass an automation level, the player's switches
and the hand's priority before anyone submits them to the rules core.

For script authors: `docs/scripting/tutorial.md` and the reference `docs/scripting/api.md`. This file is for
whoever embeds the host: the client, the league, a test.

## The Lua runtime

[wasmoon](https://github.com/ceifa/wasmoon) 1.16.0, MIT licence: the reference implementation of Lua 5.4,
compiled to WebAssembly with Emscripten. It is the only foreign code in the package. The host does not use
wasmoon's JavaScript bindings (they hand JavaScript objects into Lua); it calls the Lua C API of the WebAssembly
module directly (`src/vm.ts`) and installs its own allocator and count hook. A test asserts the version
(`LUA_VERSION_NUM` 504, integer division, `<close>`, integers and floats as separate subtypes).

One script is one WebAssembly instance with one Lua state. States are never shared and never reused.

## Embedding

In one thread (Node, tests, the league):

```ts
import { createScriptHost } from "@cyberlane/script-host";
import { loadScript } from "@cyberlane/script-host/node";

const host = await createScriptHost({
  package: loadScript("bot-needle"),          // or any { manifest, files }
  params: { lane: "mid", role: "lane" },      // fixed with the package, read by the script as init.params
  init: { seat, team, slot, teamSize, tickRate, windowTicks, map, balance, mode, pricing },
  seed: 7,                                    // of the script's math.random
  modeAutomation: mode.automation,            // the package is refused if it asks for more
  onLog: (line) => console.log(line),
});
// every command window:
const { commands, pings, messages, log } = host.onWindow(view);  // view = the player's PlayerView
for (const command of commands) submit(command);
```

`createRuntime()` and `startScriptHost(runtime, options)` split the one asynchronous step (compiling the
WebAssembly instance) from the start, for a match loop that creates its players synchronously.

In a browser the host belongs into a Web Worker, one per script:

```ts
import { ScriptWorker } from "@cyberlane/script-host";

const worker = new Worker(new URL("@cyberlane/script-host/worker", import.meta.url), { type: "module" });
const script = new ScriptWorker(worker, { timeoutMs: 2000, terminate: () => worker.terminate() });
const started = await script.start({ package, params, init, modeAutomation, wasmUri });
// every command window:
const answer = await script.window(view);      // commands, pings, messages, log, halt, control, stats
```

`wasmUri` is where the browser finds `wasmoon/dist/glue.wasm` (with Vite: `import wasmUri from
"wasmoon/dist/glue.wasm?url"`). The commands of a window arrive asynchronously; a script that is slow acts
later and blocks nothing. A worker that does not answer within `timeoutMs` is terminated and the script counts
as halted. `node packages/script-host/scripts/browser-check.ts` plays the same match in Node and in headless
Chromium with two workers and compares state hash, commands and instruction counts.

What the client's interface calls, on a `ScriptHost` or a `ScriptWorker` alike:

| Call | Effect |
|---|---|
| `setPaused(true)` | Master pause. The script is not run and sends nothing; events of the pause are not kept. |
| `setSwitch(domain, on)` | `movement`, `attack`, `programs`, `shop`: commands of a domain that is off are dropped. |
| `noteManual(command)` | The player's movement, attack or individual Program takes priority for a second. |
| `deliver(event)` | A team mate's ping or message; the script gets it as an event of its next window. |
| `controlState()` / `control` | Level, pause, switches, the hand's priority. The script reads the same through `cyberlane.control()`. |
| `haltReason` | `null`, or kind (`error`, `budget`, `memory`, `crash`, `host`), a sentence for the player, the Lua error with its stack trace, the tick. |
| `stats` | Windows, VM instructions (last, peak, total, at start), memory (now, peak), commands passed and held back. |

The host never throws out of `onWindow`. A script that fails is halted and stays halted; the match goes on and
the player's hands take over. What the script printed before it failed comes out with the halt.

## Packages

A package is a manifest and Lua files (`src/package.ts`):

```json
{ "name": "bot-needle", "version": "1.0.0", "description": "...", "api": 1,
  "automation": "full", "main": "main.lua", "modules": ["kit.lua", "common/pilot.lua"] }
```

`lock(package, params)` checks it (every problem is listed, not only the first), and hashes it: SHA-256 over
the canonical manifest, every file, the parameters, the API version and the helper library shipped with the
host. The hash is what a lobby would show and compare. Limits: 64 files, 256 KB per file, 1 MB together, text
only (a precompiled chunk is refused). After the start nothing can be added: there is no `load`, and `require`
knows the declared modules and the library, nothing else.

## The sandbox

A script gets a fresh global table built from a whitelist (`lua/host/prelude.lua`); the reference lists every
name. Tests in `test/sandbox.test.ts` and `test/information.test.ts`.

What it stops:

- **Reaching out.** No `io`, `os`, `debug`, `package`, `load`, `loadstring`, `dofile`, `loadfile`,
  `string.dump`; `collectgarbage` answers only `"count"`; no clock, no network, no storage. From inside the Lua
  state exactly one host function can be called, with a fixed set of requests (price, price explanation,
  Program validation), and it is not reachable from script code, only through `require("cyberlane")`. No
  JavaScript object is inside the Lua state.
- **Running forever.** A count hook charges every VM instruction against a budget: 2,000,000 per command window,
  20,000,000 for loading and `on_start`. The count is exact and the same on every machine, so a script behaves
  identically everywhere. A script that catches the budget error with `pcall` and carries on is halted all the
  same. Finalizers (`__gc`), which Lua would run outside the budget, are refused by `setmetatable`.
- **Eating memory.** The allocator refuses what goes beyond 64 MB; the script is halted with `memory`.
- **Pattern bombs.** `string.match`, `gmatch`, `gsub` and pattern `find` are missing: a single call can take
  exponential time inside one VM instruction, which the budget cannot see. `string.find` is plain.
  `string.rep` and `string.format` are bounded.
- **Tampering with what is shared.** The text metatable cannot be read or replaced. Builds from the view, which
  the host keeps between windows, are read-only.
- **Knowing more than the player.** The host is given the player's `PlayerView` and nothing else. It adds only
  what follows from views (status events are the difference of two views). The price preview computes from
  public content. There is no entropy except the seed the embedder gives.
- **Doing more than permitted.** Level, switches, pause and the hand are enforced in the host after the script
  has run, on the commands it queued; the script's own view of them (`cyberlane.control`) is information.
  At most sixteen commands a window, one ping and one team message a second.
- **Taking the host down.** Errors of any type, deep recursion, megabytes of output, malformed commands: the
  script is halted or the command dropped, with a reason.

What it does not stop:

- **Time inside one VM instruction.** The budget counts instructions, not seconds, and one instruction can
  sort a hundred thousand numbers (19 ms, measured), compare or copy a megabyte of text, or trigger a garbage
  collection. A script written for it stays inside 2,000,000 instructions and holds its host for the better
  part of a minute per window (measured: 100 sorts, 465,000 instructions, 1.9 s). The example bots need under
  a millisecond in an ordinary window. Two nets catch this, and neither is deterministic, so both are meant to
  sit far above honest use: in a browser the `ScriptWorker` timeout terminates the worker; in one thread the
  limit `millisecondsPerWindow` (off by default, 10 s in the league) ends the call at the next count of the
  hook. Between two counts a single slow instruction still runs to its end.
- **Its author's own client.** The script runs on the player's machine. A player can modify the client and
  skip the host altogether; the sandbox protects the player from a script they downloaded, and the match from
  a script that crashes. It is not what keeps a match fair. Fairness rests on the server giving every client
  only its view and checking every command, exactly as for a hand.
- **Inference.** A script may conclude whatever follows from what it sees: enemy cooldowns from the casts it
  watched, positions from last sightings. That is intended.
- **Team chat as a channel.** Scripts of one team can coordinate through pings and messages. Texts from other
  players are data; with no `load` there is nothing to feed them to.

## Determinism

The same package, parameters, seed and views give the same commands and the same instruction counts, on every
machine, in Node and in a browser. Without that a match of scripts could not be replayed from its command log
by anyone but the process that played it. Three inputs had to be pinned (`src/vm.ts`):

- Lua seeds its string hashing from the clock: pinned to zero for the one call that creates the state.
- It also seeds it from addresses, and tables keyed by tables or functions are ordered by address. Addresses
  follow what the runtime allocates before Lua starts, and that includes a process environment with two
  entries that vary: the language (of the browser or of Node) and the path of the running program. Both are
  set to fixed values. Before that, the same script walked its tables in another order in Chromium than in
  Node, and a match came out differently; `scripts/browser-check.ts` found it and now guards it, and a test
  changes the program path and compares table order and addresses.
- `math.random` is seeded by the host from the seed its embedder gives.

The order of `pairs` is still unspecified and changes with the script's source. The helper library and the
example scripts do not let a result depend on it.

## Rule decisions made here

These were open in the rules and are decided in the host. Each is one place to change.

| Question | Decision | Where |
|---|---|---|
| Hand against script | Manual movement, attack and individual Programs each get their own one-second priority. | `src/control.ts` |
| Pause | The script is not run at all; it wakes with the view of that moment and no memory of the events between. | `src/host.ts` |
| Level `noMovement` and attacks | An attack order makes an Operative walk. It is passed on only if the target is in attack range at that moment; otherwise it is held back with the reason `wouldMove`. | `src/control.ts` |
| Mode and level | `automation` of a mode: `human` permits no script, `base` and `noMovement` up to that level, anything else every level. | `src/control.ts` |
| Commands in `on_start` | Dropped: there is no view yet to check them against. | `src/host.ts` |
| Pings and team messages | The host rate-limits and hands them to the embedder; the rules core has no such commands. | `src/host.ts` |
| Dynamic code | None. No `load` in any form. | `lua/host/prelude.lua` |

## What the rules core lacks

The host works around these; each would be better in the core.

1. **`ping` and `say` commands.** Today the embedder relays them between hosts of one team (the league does);
   real players' clients cannot reach each other that way.
2. **Status events.** The host derives "applied" and "removed" from two views. An effect that comes and goes
   within one window is never seen; the source of an effect is unknown.
3. **An attack that does not walk** ("hold position"). The level `noMovement` needs it; the host approximates
   it with a range check one window before the order is applied, so a target that steps out in that window
   still pulls the Operative after it.
4. **Commands for summoned units.** Summons act on their own; a script cannot direct them.
5. **The server's command checks for levels.** Levels are enforced in the client. A mode that limits
   automation for fairness needs the server to know the level, and a rule that can be checked there.

## Files

| Path | What |
|---|---|
| `src/vm.ts` | The Lua state: C API calls, allocator with a limit, instruction budget, error handling |
| `src/host.ts` | `ScriptHost`: start, the window, events the host makes, the price preview, limits |
| `src/control.ts` | Levels, switches, pause, the hand's priority |
| `src/schema.ts` | The one description of views and events: binary encoder, generated Lua decoder, reference |
| `src/codec.ts` | The binary packet format and text interning |
| `src/package.ts`, `src/sha256.ts` | Manifest, checks, locking, hash |
| `src/worker.ts`, `src/worker-entry.ts` | The host behind a message port; the Web Worker's entry |
| `src/node.ts` | Reading packages from folders (Node only) |
| `lua/host/prelude.lua` | The sandbox, `require`, decoding packets, the callbacks |
| `lua/host/api.lua` | `require("cyberlane")` |
| `lua/lib/*.lua` | The helper library, `require("cyberlane.<name>")` |
| `src/stdlib.generated.ts` | The Lua sources as text, written by `scripts/embed-lua.ts`; a test fails if it is stale |
| `scripts/docs.ts` | Writes `docs/scripting/api.md` from schema and Lua comments; `--check` in a test |
| `scripts/browser-check.ts` | The host in headless Chromium against the host in Node |

## Performance

A checked JavaScript encoder generated from `src/schema.ts` packs each view into one binary packet.
A small schema reader inside WebAssembly builds fresh ordinary Lua tables using only the public Lua C API
already exported by wasmoon. It has no knowledge of Lua's internal object layouts. The original Lua builder
remains the regression oracle and diagnostic fallback. The accounting allocator and geometry helpers use
their original implementations.

Generational GC (240, 1000) collects transient snapshots. Before constructing a new snapshot, the host releases
its previous view and lookup index. A script's retained views, including nested tables, remain independent
and valid. The memory cap, emergency-collection retry and terminal refusal rules are unchanged.

Instruction limits continue to count executed Lua VM instructions with the original hook grain. Native
view construction executes no Lua VM instructions, so it leaves more budget headroom under the same limit.
No script-visible clock or new host operation is added.

Regenerate after schema or reader changes:

```
node packages/script-host/scripts/embed-encoder.ts
node packages/script-host/scripts/embed-wasm.ts
node packages/script-host/scripts/embed-lua.ts
```

All generators support `--check`. Node checks the WASM artifact against the installed runtime and schema;
workers transform the embedder's existing `wasmUri` in memory. The extension adds no dependency and retains
the upstream MIT licence. Full build inputs and the calling convention are documented in
[`scripts/native-reader.md`](scripts/native-reader.md).

For diagnosis, set `CYBERLANE_LUA_VARIANT=baseline`, `pure` or `native` (default) before creating a Node runtime.
`baseline` selects the original encoder, Lua decoder and main-branch GC/lifetime behavior; `pure` selects only
the generated encoder, generational GC and early host-reference release. Each existing runtime keeps its
selection. The switch is host-only. Historical measurements are in `docs/scripting/league.md`.
