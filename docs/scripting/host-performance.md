# Lua host performance

How the Lua host builds a script's view of the match, what that costs, and what was measured. The host uses a public Lua C API view reader, the generated JavaScript encoder, generational GC,
and early release of the host's previous view/index. The geometry library and accounting allocator are back
to their plain implementations. Nothing accesses Lua object layouts directly.

Matched alternating medians are 0.743225 → 0.850006 → 1.028890 game min/s on District and
4.825275 → 5.094970 → 5.783721 on Backstreet (baseline → pure → final). The public reader pays for itself: an
additional 21.0% / 13.5% over pure, with 259 lines of emitter source and no native geometry or allocator.

## Implementation

An earlier variant wrote Lua's objects directly (prepared field offsets, value tags, raw table and array readers,
layout probing with startup fallbacks) and had native geometry entry points and a native allocator. None of that
is in the host: the extension is limited to view construction, `geometry.lua` is plain Lua, and the JavaScript
allocator with its accounting, emergency-GC retry and terminal refusal is used.

The remaining native source emits only a schema decoder and its internal readers. It calls already exported
public C API functions for every Lua value/table operation. Its only linear-memory loads read the host-owned
packet bytes obtained through `lua_tolstring`; field names occupy a fixed host-owned buffer. There are no
Lua object offsets, tags or node shapes. The emitter adds standard WASM function/type/table/code entries and
resolves Lua functions by export name; the original interpreter instructions and data segments are preserved.
The generated binary and fingerprint are rebuilt from the installed wasmoon dependency without a compiler,
network access or new dependency. Build inputs, ABI assumptions, licence and porting limits are documented in
`packages/script-host/scripts/native-reader.md`. The old Lua builder remains in `schema.ts` as the oracle.

Retained pure improvements: the schema-generated straight-line encoder with the original validation and wire
format; generational collection `(240, 1000)`; releasing `H.view`/`H.index` immediately before constructing the
next snapshot; optional identity hashes in league records. Every decoded view record remains a fresh ordinary
table, with normal raw access, iteration and lengths.
Cached read-only builds retain their existing identity rules. Scripts may retain and mutate old snapshots.
The 64 MiB Lua cap, instruction limits (2,000,000/window, 20,000,000/start), count-hook grain and sandbox stay
unchanged. Native construction executes no Lua VM instructions, so it leaves more instruction headroom.

`CYBERLANE_LUA_VARIANT` is read per fresh Node runtime: `baseline`, `pure`, or `native` (default/final).
Baseline selects upstream wasmoon, the original encoder and the original prelude. Pure adds only the three
JavaScript/Lua improvements. Native adds only the public C API reader. The choice stays with the runtime;
browsers use the default. Library hashes distinguish the variants and include the native artifact fingerprint
only for native. This is a documented host debugging switch, with no script-visible operation.

## Alternating measurement

Node v22.23.4 with wasmoon 1.16.0 runs one process, four measured rounds, all ten example bots against
themselves, seed 1, on District 4v4
(eight Lua hosts) and Backstreet 1v1 (two). Each match runs for the first five game minutes, or its earlier
natural finish. For each bot/map the order is baseline, pure, native, repeated each round. Six one-minute
warmups (one per map/variant) precede the measured records and are excluded. No other benchmark, profiler,
test or build runs concurrently. These are matched five-minute workloads; their absolute rates
should not be substituted for the historical full-length league rates.

Each round's rate is total simulated game minutes divided by the sum of that cohort's match durations,
using the existing league timer. Runtime creation, script startup, output-file writes, final hash aggregation
and replay verification are outside that timer. This includes rules-core, filtering, encoding, Lua and normal
per-window replay-log work. No TypeScript-control correction, result reuse, journal resume or best-run
selection is used. The measurement uses the final artifact throughout. Generic arrays grow from empty tables like the oracle to preserve `#`/`rawlen` on nil holes.

| Map / Lua bots | Variant | Median game min/s (min–max) | Ratio to the baseline of the same run |
| --- | --- | ---: | ---: |
| District / 8 | Baseline | 0.743225 (0.739392–0.748804) | 1.000× |
| District / 8 | JavaScript/Lua only | 0.850006 (0.848491–0.852316) | 1.144× |
| District / 8 | Final: public C API reader | 1.028890 (1.009329–1.030943) | 1.384× |
| Backstreet / 2 | Baseline | 4.825275 (4.756577–4.838738) | 1.000× |
| Backstreet / 2 | JavaScript/Lua only | 5.094970 (4.946387–5.146123) | 1.056× |
| Backstreet / 2 | Final: public C API reader | 5.783721 (5.613539–5.876395) | 1.199× |

All four rounds, in execution order. Each cell is **game min/s / measured seconds**; each cohort contains ten
matches and exactly 50 simulated game minutes.

| Map | Variant | Round 1 | Round 2 | Round 3 | Round 4 |
| --- | --- | ---: | ---: | ---: | ---: |
| District | Baseline | 0.739392 / 67.623125 | 0.744189 / 67.187229 | 0.742261 / 67.361760 | 0.748804 / 66.773143 |
| District | JavaScript/Lua only | 0.850700 / 58.775114 | 0.849312 / 58.871187 | 0.852316 / 58.663716 | 0.848491 / 58.928174 |
| District | Final: public C API reader | 1.027852 / 48.645125 | 1.029927 / 48.547122 | 1.009329 / 49.537859 | 1.030943 / 48.499291 |
| Backstreet | Baseline | 4.820320 / 10.372755 | 4.830229 / 10.351476 | 4.756577 / 10.511760 | 4.838738 / 10.333272 |
| Backstreet | JavaScript/Lua only | 5.094015 / 9.815440 | 5.095926 / 9.811760 | 4.946387 / 10.108388 | 5.146123 / 9.716052 |
| Backstreet | Final: public C API reader | 5.763432 / 8.675386 | 5.804009 / 8.614735 | 5.613539 / 8.907037 | 5.876395 / 8.508619 |

| Map | Variant | Instructions/window | Peak instructions/window | Peak Lua heap: MiB (bytes) |
| --- | --- | ---: | ---: | ---: |
| District | Baseline | 13,684.375 | 538,000 | 1.649 (1,729,069) |
| District | JavaScript/Lua only | 13,687.279 | 538,000 | 4.162 (4,363,952) |
| District | Final: public C API reader | 9,062.612 | 535,000 | 4.047 (4,243,131) |
| Backstreet | Baseline | 9,220.867 | 237,000 | 1.190 (1,247,413) |
| Backstreet | JavaScript/Lua only | 9,223.300 | 237,000 | 2.737 (2,870,378) |
| Backstreet | Final: public C API reader | 6,885.617 | 235,000 | 2.728 (2,860,863) |

The reader is retained because it improves on pure JavaScript/Lua by 1.210× / 1.135× (District / Backstreet).
Its per-round ratios to pure are District: 1.208×, 1.213×, 1.184×, 1.215×; Backstreet: 1.131×, 1.139×, 1.135×, 1.142×.
For sensitivity to the aggregation choice, median paired round ratios against the baseline are District: pure 1.145×, final 1.380×; Backstreet: pure 1.056×, final 1.199×.
A 2× District target is not met. Pure Lua adds about three instructions/window for early
reference release; moving the reader removes about 4,625 / 2,338 VM instructions/window. GC tuning increases
transient heap; the 64 MiB cap remains unchanged.

The tables give median and min–max spread over the four round rates. Ratios use medians measured in the same run.
Lua heap means the peak accounted allocation of one Lua state (including startup); it excludes host packet
buffers and WASM code. Instructions/window are weighted by host-windows; match-mean values and peak window
counts are also included for comparison with the old CLI report.

## Identity and replays

**30 matches compared, zero differences.** All original winners, finished flags, durations, window counts,
final state hashes and command hashes agree, with zero script halts and 30/30 identical replay verifications.
The longer District verification matches reached 9.538 MiB (10,001,199 bytes) peak Lua heap and 10,518.693 weighted instructions/window in the final state.
The longer Backstreet verification matches reached 4.972 MiB (5,213,375 bytes) peak Lua heap and 6,644.621 weighted instructions/window in the final state.
These longer-match peaks are separate from the matched five-minute cohort above and remain below the 64 MiB cap.

The comparison reruns the stored pairings and seeds of thirty matches recorded with the baseline, verifies the
replays, and asserts winner, finished flag, duration, window count, final state hash and command hash against each
original record. The alternating measurement also requires every repeated bot/map match to have identical
state/command identities across all three variants and four rounds.

## Checks

With `CYBERLANE_LUA_VARIANT` unset, so that tests use the default reader:

```
npm run typecheck
node packages/script-host/scripts/embed-encoder.ts --check
node packages/script-host/scripts/embed-wasm.ts --check
node packages/script-host/scripts/embed-lua.ts --check
node packages/script-host/scripts/docs.ts --check
node --test --test-concurrency=2 packages/script-host/test/*.test.ts packages/league/test/*.test.ts
node packages/script-host/scripts/browser-check.ts
```

The tests in `packages/script-host/test/view.test.ts` assert:

- Appearing, changing and disappearing units decode exactly like the old Lua builder: recursive values,
  key sets, raw access, lengths, number bits and integer/float subtypes. This includes optional fields,
  generic/future events, arrays with leading/interior/trailing nil holes, long strings, NUL bytes, UTF-8,
  retained-reference independence and collection
  between snapshots. Generated encoder bytes and string headers match the original encoder.
- A recursive traversal of the next view cannot reach a departed entity or poisoned previous record.
- A caught allocation refusal still ends the call as a memory halt without crossing the cap, using the
  original allocator under the extended runtime.
- Regeneration reproduces the WASM/encoder and the artifact's fingerprint exactly.
- The baseline prelude removes only the two pure-Lua changes and keeps the original Lua decoder.

The host test in `information.test.ts`, “a departed unit and its nested tables are unreachable
from the next view”, first populates the API index, retains and mutates an enemy record, moves that enemy
into fog, recursively traverses the next view and checks `cl.unit`. Neither the unit, its added nested table
nor its marker can be reached; the script's deliberately retained old snapshot remains valid.

## API constraint and remaining opportunity

Two isolated plain-Node probes used the same 1,000 stored District views (windows 500–1499), generational GC
and five alternating repetitions. Round 0 is warmup and is excluded. The first measures the actual Needle host;
the second compares fresh C API construction with a deliberately stale cached snapshot, keeping packet transfer
and header/string-pool handling in both paths. The stale path exists in the probe only.

| Probe, milliseconds per 1,000 windows | Round 1 | Round 2 | Round 3 | Round 4 | Median (min–max) |
| --- | ---: | ---: | ---: | ---: | ---: |
| Final Needle host | 195.078443 | 191.521082 | 193.857055 | 183.903648 | 192.689068 (183.903648–195.078443) |
| Fresh C API view construction | 52.123890 | 57.886293 | 50.215118 | 52.416921 | 52.270406 (50.215118–57.886293) |
| Stale cached snapshot | 4.229975 | 3.037188 | 3.031187 | 2.731985 | 3.034188 (2.731985–4.229975) |

The median paired construction saving is 48.789 ms/1,000 windows. Against the 192.689 ms final Needle
probe, that is about 25.3% of elapsed time, or an illustrative 1.34× throughput ceiling (about 34% more)
if all that work disappeared while the rest stayed constant. This is an estimate from separate microprobes,
not a full-match speed claim. Making reused tables current still costs writes, additions/removals and
validation, so an actual gain would be smaller.

Updating visible entity tables in place would require a contract such as “this view and its nested records
are valid only for this callback; copy values needed later”. The current promise permits retained independent
snapshots, so in-place reuse would alter equality, history and mutations. Lazy proxies would also alter raw
access, lengths or iteration. Neither behavior is enabled in the final host. The reuse estimate above is an
upper bound from a deliberately stale-view microprobe, excluding the cost of making reused data current.
