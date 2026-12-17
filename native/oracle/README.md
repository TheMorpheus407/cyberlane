# The oracle

The TypeScript game is the reference while the port runs. The oracle is how a C++ file is held against it by
machine: the game is recorded playing matches, the C++ core replays the recordings, and the first thing that
differs is named down to the field and the function that wrote it. The recorder and everything else that runs the
TypeScript game is in `port/oracle/` (see its README); this folder is the C++ side.

```
native/oracle/
  core.h          what the replayer asks of a core and of a player (JSON text across the line, no shared types)
  replay.cpp      the replayer: a recording or a stream in, "identical" or the first divergence out
  json.h/.cpp     the oracle's own JSON reader, value hash and first-difference (not native/base, on purpose)
  hash.h          the oracle's own word hasher
  toy_core.cpp    a toy core, the twin of the one in port/oracle/lib/core.ts; main() of the toy replayer
  json_test.cpp   test of the JSON reader; computes value hashes for the comparison with TypeScript
  check.sh        the self-test: everything above against planted faults and damaged recordings
```

## State of this folder

The replayer is finished and tested against the toy core: `native/oracle/check.sh` builds it, records a toy match
with the TypeScript side, and passes 20 cases (identical replay, five planted faults found at the right tick, view,
event list or answer with the field named, damaged recordings refused). The replayer for the rules core is one
file, written by hand:

**`native/oracle/sim_core.cpp`** puts the rules core behind `Core` and ends with
`int main(int argc, char** argv) { return replayMain(argc, argv, "sim", &makeSim); }`. What it calls:

| `Core` | rules core (same names as in `packages/sim/src/index.ts`) |
| --- | --- |
| the factory, from the header | `loadContent(map, mode)` with the header's `balancePatch` and `pricingPatch` laid over as `packages/league/src/content.ts` does, then `createContext(map, balance, mode, pricing)` and `createWorld(ctx, seed)` |
| `submit(seat, json)` | `submitCommand(ctx, world, seat, <the JSON as untrusted data>)`; the command is not checked before, the core's own `isWellFormed` is part of what is replayed |
| `step()` | `step(ctx, world)` |
| `hash()` | `hashWorld(world)` |
| `hashWords()` | the words `hashWorld` feeds, see below |
| `view(seat)` | `buildPlayerView(ctx, world, seat)` as JSON; a member that is `undefined` in TypeScript is left out |
| `events()` | `world.events` as a JSON array |
| `winner()` | `""` for `WINNER_NONE`, `"draw"` for `WINNER_DRAW`, else `teamName(world.winner)` |
| `player(seat, spec)` | the seat's player from its spec, as `port/oracle/lib/players.ts` makes it: `createBot(type, init)`, `createBuildBot(build)(init)`, or the script host started as `packages/league/src/scripts.ts` starts it (same params, same seed `(seed * 7919 + seat * 104729 + 17) \| 0`, pings and team messages carried to the other hosts of the team). An `assist:` seat is the bot `pilot` whose commands of the types in `hand` are sent and told to the host with `noteManual`, followed by the host's own. A `shopper` seat returns null: it is scripted input and exists only in TypeScript |

**The words of the state hash.** `hashWorld` makes its hasher itself, so nobody can hand it one that listens. The
sim replayer is therefore linked without `native/sim/math/hash.cpp` and with a `createHasher` of its own in
`sim_core.cpp`: the same arithmetic, and every word also appended to a list while `hashWords()` runs. No
declaration changes and no line of the translated core knows about it. (The TypeScript side does the same thing
through a module hook, `port/oracle/lib/hooks.mjs`, without changing `packages/`.)

## The recording

A text file of lines; `port/oracle/lib/recording.ts` writes and reads it, `replay.cpp` reads it. Hashes are 16 hex
digits.

```
cyberlane-recording 1
H <json>                 header: name, core ("sim" or "toy"), map, mode, seed, balancePatch, pricingPatch (JSON texts),
                         content (version of content/), seats, teamSize, tickRate, windowTicks, maxTicks, players
I <hash>                 state hash of the world as it was created
W <window> <tick>        a window boundary; what follows happens at it, in this order
E <count> <hash>         the authoritative events (world.events) of the window that just ended
V <seat> <hash>          the view of the seat, built now
S <seat> <json>          a command the seat's player answered with, submitted now, exactly as it was sent
T <hash>                 one tick was stepped; the state hash after it
X <tick> <hash> <winner> the end: final tick, final state hash, "A", "B", "draw", or "-" (stopped by the limit)
```

- The order is the order in which things were done to the game: for each seat its view, then its commands, then the
  next seat; then the window's ticks. A seat whose header entry has `late: n` sends its commands n ticks into the
  window: its `S` lines stand after the n-th `T` line.
- A boundary block (`W`, `E`, `V` for every seat) is written once more after the last tick, without commands: the
  events and views of the last window, with the winner in them.
- Commands are what the player sent, refused ones included (not a command at all, too many, unknown type): the
  core's handling of them is replayed like everything else. A command sent after the match ended is still there.
- Views, events and commands are compared by value hash: numbers by their bits (-0 as 0), strings as UTF-16 code
  units, object members in the order of their keys, a missing member different from a member that is null. The
  function is `valueHash` in `port/oracle/lib/hash.ts` and in `json.cpp`; `check.sh` compares the two over 236
  values.
- `content` is the SHA-256 over `sha256sum` lines of every file below `content/`:
  `find content -type f | LC_ALL=C sort | xargs sha256sum | sha256sum`. A recording is only valid for that content;
  `node port/oracle/record.ts --set first --check` says whether the committed index still is.

## Replaying

```
replay <recording | recording.xz | ->  [--players] [--until TICK] [--dump DIR] [--repo DIR] [--no-explain] [--quiet]
replay --stream <stream.jsonl | stream.jsonl.xz>
```

Exit code 0: identical. 3: diverged. 1: usage, or the recording is broken or of another core. 2: the core threw.

Without options the commands come from the recording and the core is checked: state hash after every tick, every
view, every window's events, the end. With `--players` the seats' players are made from the header too, each view is
handed to its player, and the player's answer must be the recorded commands; the recorded commands are what is
submitted either way, so a wrong bot is found without derailing the match.

At the first difference the replayer prints what differs and at which tick, writes what its core produced to the
dump folder, and runs `node port/oracle/explain.ts` on it, which plays the TypeScript game from the same recording
to the same point. After the replayer's own lines (`<match>: DIVERGED at tick 1500 (0:50.0, window 500): the state
after this tick`, the two hashes, the dump file) the explainer's part looks like this; the example is its output for
a field planted in the real game with `port/oracle/plant.ts`:

```
  first field that differs: e.x of entity 37 (drone ranged)
    expected 111.88838489389651, got 112.38838489389651   (field 2117 of 2584 in the order of systems/hashState.ts)
  written in this tick by (2 writes, in order of first write):
      packages/sim/src/systems/movement.ts:198 followPath  <-  moveUnits  <-  Module.step
        translated to native/sim/systems/movement.cpp
      packages/sim/src/systems/movement.ts:343 moveUnits  <-  Module.step
        translated to native/sim/systems/movement.cpp
```

How the field is found: the state hash is a sequence of words; the replayer dumps the words its core fed, the
explainer has the game feed its own with the expression each was read from (`e.x`, `p.credits`,
`world.relay.owner`), and the first word that differs names the field and, through the id fed before it, the
entity, status or player it belongs to. Then the explainer plays the game again up to the tick before, puts a trap
on that one property, steps, and reports who wrote it. Where a trap cannot be set (an element of a list, an entity
that did not exist before the tick, a count) it lists the places in the sources that write a property of that
name. For a view or an event list it gives the path of the first difference (`self.build.programs[2].id`) and the
files that build views or emit that event.

If the game itself does not reproduce the recorded hash at that point, the report says **THE RECORDING IS WRONG
HERE** instead of blaming the core: the file was damaged, or `content/` or `packages/` changed since it was
recorded.

## Streams

A stream is one seat of a recorded match with its views in full: `<match>.seat<n>.stream.jsonl`, one JSON object per
line. The first line is `{"stream":1,"recording","seat","header","start"}` (`start` for a script seat: package,
params, init, seed, limits as given to the script host, and the package's hash); every further line is one window:

```
{"w":12,"tick":36,"view":{...},"commands":[...]}                                   a bot
{"w":12,"tick":36,"view":{...},"delivered":[...],"manual":[...],"pings":[...],"messages":[...],"halted":null,"commands":[...]}   a script
```

`replay --stream` makes the seat's player, feeds it `delivered` and then `view`, and compares its answer with
`commands`. Nothing of the core's state is involved, so the bots and the script host can be checked while the rules
core is still wrong. The first set has a stream for every script package and for a laner, a denier, a jungler and
several builds (`port/oracle/sets/first.json`, `streams`); the quick set has two that are committed.

## Protocol

The files in `native/tests/protocol/fixtures/` pin the bytes of server messages, the verdict and encoding of each
client frame, and the frames and decoded hashes of 500 views of one seat. See the
[protocol fixtures](../tests/protocol/README.md) for the recorded match and how to check or renew all three files in C++.

## Running the self-test

```
native/oracle/check.sh [build dir]        # g++ with C++20, node, xz; about ten seconds
```

On the build machine, from a checkout that has its node_modules: `native/oracle/check.sh`.
`CMakeLists.txt` in this folder builds the same targets once `native/` has a build; `check.sh` does not need it.
