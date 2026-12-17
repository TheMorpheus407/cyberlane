# port/oracle: the TypeScript side of the oracle

Tools that run the TypeScript game and write down what it does, so that the C++ port can be held against it by
machine. Nothing here changes `packages/`; the C++ side and the formats are in `native/oracle/README.md`, the rule
for translated tests in `native/tests/README.md`. Everything runs with `node` as the game does (type stripping, no
build), from the repository root.

| File | What it does |
| --- | --- |
| `record.ts` | plays the matches of a set and writes their recordings, streams, the index and the raw coverage |
| `makeset.ts` | writes `sets/first.json` (deals the Programs of the catalogue to seats by price) |
| `coverage.ts` | writes `sets/<set>.coverage.md`: what the recordings reached and what they did not |
| `explain.ts` | names the first field that differs at a divergence and who wrote it (the replayer starts it) |
| `plant.ts` | plants one wrong field in the real game's state hash, to test the explainer without a second core |
| `protocol.ts` | writes `fixtures/protocol/`: bytes of every message kind, verdicts on client frames, a view stream |
| `testnames.ts` | writes `testnames/<module>/<file>.txt`: the tests Node runs from a test file, by name and in order (`port/check.sh` holds the translated program against it) |
| `hashcases.ts` | value hashes of awkward JSON values, compared with C++ by `native/oracle/check.sh` |
| `lib/` | the recorder's parts: the reference cores, the players, the shopper, the recording format, hashing |
| `check.sh` | the self-test of this side against the real game (9 cases, about a minute) |

Two self-tests cover the oracle; both run without the rules core in C++:
`port/oracle/check.sh` (fixtures current, committed recordings reproducible, recorder equal to the league's
runner, the explainer naming planted fields) and `native/oracle/check.sh` (the replayer against planted faults and
damaged recordings).
The tools are not covered by `npm run typecheck`: the repository has no type declarations for the Node modules
they use.

## The recordings

```
node port/oracle/record.ts --set first            # all twenty, each in its own process; about four minutes on 20 cores
node port/oracle/record.ts --set first --check    # records again and compares with sets/first.index.json
node port/oracle/coverage.ts --set first          # writes sets/first.coverage.md from what the recorder left
```

The first set is twenty matches on both maps and in all four modes; `sets/first.json` says who plays each and why
it is in the set, `sets/first.coverage.md` what they reached together. The recordings are 51 MB plain, 19 MB
compressed, and their streams another 14 MB compressed, so they are **not committed**: `port/oracle/out/` is
ignored, and the first command above restores them, bit for bit (the index holds the SHA-256 of every file and
`--check` compares). They depend on `content/` and on `packages/`; the index names the version of `content/` they
were recorded with, and a recording that no longer fits is recognised (`--check` here, "THE RECORDING IS WRONG
HERE" in the replayer).

Three short matches are committed, to have something to replay at once: `recordings/quick/` (set `quick`, written
with `node port/oracle/record.ts --set quick --out port/oracle/recordings/quick --bare`).

### Who plays

The built-in bots and the script packages are made exactly as the league makes them, so a default match here has
the final hash `npm run match` gives for the same seed. Beside them:

- **cat**: the TypeScript build bot with a build made from Programs of the catalogue, of the examples, or given in
  full. That is how every Program is bought and cast by somebody.
- **shopper**: a scripted player that stays in its base and walks through the shop's own catalogue of steps, taking
  the kind and direction it has taken least; sends its steps as plain commits, bound commits and quotes; sends what
  must be refused (stale quotes, unknown Augments, commands that are not commands, twenty at once); rests, casts
  and tries to sell what it just cast.
- **assist:**`<package>`: an assist script beside a bot that plays the hand's part.
- **late**: any seat can send its commands some ticks into the window, as a real client does.

`lib/players.ts` has the table; a recording's header carries every seat's resolved spec.

### Adding a match

Add it to `sets/first.json` (or to `makeset.ts`, if it should survive a regenerated set) with a `why`, record,
run `coverage.ts`, and commit the set, the index and the coverage report together.

## How the state hash is made to talk

`explain.ts` needs to know which field each word of the state hash came from. `lib/hooks.mjs` is a module hook that,
only inside these tools, loads `packages/sim/src/systems/hashState.ts` with every `h.int(e.hp)` rewritten to
`h.int(e.hp, "e.hp")` and the hasher wrapped; off (the default) the hash is computed exactly as without it, which
the recorder shows by reproducing the league's hashes. The hook stops with an error if `hashState.ts` changes
shape, rather than labelling wrongly.
