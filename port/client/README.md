# port/client: the browser client made listable for the port

Tools of the client's port (`port/design/port-client.md`). Everything runs with `node` from the repository root (type
stripping, no build) and reads `packages/` without changing it. All of it is light: the sorting parses 780 files in
two seconds and compiles nothing.

| File | What it does |
| --- | --- |
| `decisions.tsv` | the decisions: one row per file or directory of `packages/client/src` and `test` (its header explains the columns) |
| `sort.ts` | checks every decision against what the file imports and uses, finds the Unreal design that names each replaced file, writes `sorting.json` and `sorting.md` |
| `sorting.json`, `sorting.md` | the result for the client of this tree; written, never edited |
| `headless/` | the client without a browser, in TypeScript: `connection.ts`, `session.ts`, `match.ts`, `frame.ts`, `client.ts` and the parts of the frame. The reference of the files of the same names in `native/client/session`, `match` and `frame`, and what the recorder plays |
| `record.ts` | plays the headless client against the real server on a clock it moves and writes a tape: per frame what went in (seconds, intents, socket events) and what came out (messages sent, one value hash per part of the seam's frame) |
| `native/tests/client/tapes/` | the committed tape `skirmish` (90 s of a quick match against bots, 5400 frames), where `record.ts` writes it. Its socket traffic alone is `skirmish.wire.jsonl` beside it |
| `lib/roots.mjs`, `register.mjs` | module hooks: `@cyberlane/*` and `@client/*` are this tree's packages (a worktree's `node_modules` links another checkout); `CL_TS_ROOT` points them at another tree's |
| `lift.ts` | writes `packages/client/lifted/`: the declarations lifted out of files that also draw, each as a source file of its own |
| `desk.check.ts` | checks `headless/desk.ts` and writes the steps `native/tests/client/desk.test.cpp` replays |
| `samples.py` | picks the full frames of a dumped tape that `native/tests/client` pins numbers of |
| `figures.py` | writes `content/figures.json` from the figures' runtime table |
| `live.sh` | the C++ client against the TypeScript match server over a socket, on the build machine |
| `raw.ts` | the reading half alone: `node port/client/raw.ts --why src/game/units.ts` says per declaration what it reaches |
| `lib/analyse.ts` | parses a file with the TypeScript parser and says for every top-level declaration what it reaches of three.js, the DOM, Web Audio, storage, sockets, timers, asynchronous code; closed over imports |
| `lib/designs.ts` | which client files each design under `docs/unreal/modules/` and each seam header names |

```
node port/client/sort.ts                       # the sorting (what is committed)
node port/client/sort.ts --check               # exit 1 when a decision no longer holds or a file has none
node port/client/sort.ts --ref <git ref> --out tmp/sort-ref    # the client as on another branch
node --import ./port/client/lib/register.mjs port/client/record.ts           # record the tape again (6 s)
node --import ./port/client/lib/register.mjs port/client/record.ts --check   # it must come out identical
node --import ./port/client/lib/register.mjs port/client/record.ts --dump 1 --out tmp/t.tape.jsonl   # every frame in full, for reading
```

What the check holds a decision to: a file marked `rule` reaches nothing of the browser, by itself or through what
it imports, and imports only client files that are translated too (or the names lifted out of them); a lifted
declaration is clean and takes what it uses of its own file along; a replaced file names a module; a dropped file
has a reason. A test without a row follows its subject. Names that two translated files export collide in the one
namespace `cl::client` and are listed with the name they are written as (the manifest's rule).
