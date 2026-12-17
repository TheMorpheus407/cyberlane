# The league and the built-in bots in C++: the design of `port-league`

The design of `native/league`, `native/bots`, their tests and `port/league/`. Which file is of which kind and how
it is checked is in `port/manifest.json` (the entries with `designed_by: port-league`).

The league tools (league, balance, hunt, the search, the meta fits) are how the game's numbers were tuned. They become
one command-line program, `cl-league <command>`, that gives the same answers as the TypeScript commands. The built-in
bots (`packages/botclient`, 17 files) use nothing outside the guide's rules and are translated by them.

## 1. How the tools run many matches

**Decision: threads of one process, one runner for every tool** (`native/league/runner.h`, written by hand).

In TypeScript there were three forms: worker threads (`search/pool.ts` with `search/worker.ts`), forked processes with
a message channel (`meta/luaPool.ts` with `meta/luaWorker.ts`), and commands that started themselves again as child
processes and read their output (`cli/scripts.ts`, `cli/feel.ts`). All three exist because JavaScript runs one thread
and a WebAssembly Lua instance wanted a process. Neither holds here.

- `native/base` keeps a match's objects on the thread that made them (reference counts are not atomic, module-level
  state is `thread_local`). So a job crosses to a thread **as text** (the JSON of the job) and its result comes back as
  text, exactly what a message to a worker was. The runner's work is a plain function (`std::string (*)(std::string)`):
  the type cannot hold an object of the calling thread, so the rule cannot be broken by accident.
- A runner starts its threads once; a thread keeps what it loaded (maps, script packages) from job to job, as a worker
  did. Jobs start in their order. `run` returns the results **in the order of the jobs**, whatever order they finish
  in, and calls `onDone(index, result)` on the calling thread as each one finishes (the journal is written there).
- The same seeds give the same matches with any number of threads, because a result depends on the job's text alone.
  Held by `native/tests/league/runner.test.cpp`: 200 jobs that finish in a scrambled order give the same list with
  0, 1, 3 and 8 threads, twice in a row; the test also runs clean under ThreadSanitizer. With real matches it is held
  by `search.test.ts` ("answers in job order, and resumes from its journal": two workers against none, reversed) and
  by the recorded runs of section 4, which are recorded with one worker count and played with another.
- A job that throws ends the run with its message after the running jobs are done; the finished ones are still
  reported (and so written to the journal), as the promises of the TypeScript pool did.
- The environment (`CYBERLANE_PRICING`, `CYBERLANE_BALANCE`: how a run patches the content without editing files) is
  per thread: `getEnv`/`setEnv`/`deleteEnv` of `native/league/host.h` keep the changes of a thread, the process
  environment itself is never written. A runner hands its threads the environment of the thread that made it, as a
  worker thread or a child process got the environment it was started in. `meta/fit.ts`, which sets the coefficients
  of a vector in the environment and opens a pool per vector, translates unchanged that way.

What differs from TypeScript on purpose: a crash inside the script host is no longer kept to one process (there is no
WebAssembly instance to lose; an error is thrown and reported like any other); a result with a NaN would cross as
`null` (it already did on the way through the journal); the journal's lines are identical, so either side reads the
other's journal of the search (the script league's journal carries a fingerprint of the code, which is the C++ code
here, so those do not mix).

## 2. What the files become

The manifest marks 51 files of the league `design` (38 sources, 13 tests). They are ordinary computation
wrapped in `async`. With the pools answering when the work is done and the script host synchronous
(`port/design/port-host.md`), the waiting is gone and **44 of them translate by rule**; 5 are written by hand
together with 3 that were already there, and 2 are dropped.

### The rule (in `port/guide.md` as section 4a)
An `async` function is the same function; `await x` is `x`; `Promise<T>` is `T`; `Promise.all` over a list is the list
in its order; a module-level promise that keeps a result is a module-level cell. What the league took from Node maps
to `native/league/host.h` and `native/base/host.h` (environment, append, mkdir, `node:path`, raw output, `Date`,
`hrtime`, `availableParallelism`). A command's `main` becomes `double <name>Main(argv)`, declared in a header written
by hand, and the file's last statement (start `main`, turn an error into exit code 1) is done once in
`native/league/cli/main.cpp`. Single files: `scriptLeague.ts` fingerprints the C++ sources, `content.ts` takes the
balance patch as JSON. The section holds the full table.

**Worked example, by hand:** `packages/league/src/rates.ts` → `native/league/rates.h`, `rates.cpp`. The one line the
rule touches: `const outcomes: MatchOutcome[] = await pool.run(jobs);` is
`const base::Array<base::Ref<MatchOutcome>> outcomes = pool->run(jobs);`, and
`export async function measureRates(pool: Pool, o: RatesOptions): Promise<RatesResult>` is
`base::Ref<RatesResult> measureRates(base::Ref<Pool> pool, base::Ref<RatesOptions> o);`. Everything else is the guide
as it stood (the object types written in place become `RateRowAll`, `RateRowWinners`, `MeasureRatesSeries`).

### Per file (the 51, then the others)
| file | becomes | why |
|---|---|---|
| `search/pool.ts` | written by hand | the pool on the runner; `Pool` is a class with `run`, `close` and the fields `stats`, `workers`; journal lines as TypeScript writes them; equal jobs of one call played once; with 0 workers the job is played on the object itself, as before |
| `search/worker.ts` | dropped | the entry of a worker thread; its three lines are `playJobText` in `pool.cpp` |
| `meta/luaPool.ts` | written by hand | the same for script matches; threads start with the first match (as the processes did), so they take the environment of that moment |
| `meta/luaWorker.ts` | dropped | the entry of a worker process; `playLuaJobText` in `luaPool.cpp` |
| `rates.ts` | written by hand | the worked example |
| `cli/scripts.ts` | written by hand | it spread its list over child processes of itself (`--only`, a mark on every output line); here the list runs on a runner. Its report is also returned (`runScripts(argv)` gives exit code and text), because `search` and `yardstick` started it as a process to read its output |
| `cli/feel.ts` | written by hand | started itself per share of the matches; a runner |
| `cli/search.ts`, `cli/yardstick.ts` | written by hand | `spawn` of `scripts.ts` becomes a call of `runScripts` |
| `hunt/cli.ts` | written by hand | asked git for the commit through a child process; `gitHeadShort()` reads `.git` |
| `compare-pool.ts`, `scriptLeague.ts`, `scripts.ts`, `search/evaluate.ts`, `search/search.ts`, `hunt/combatSearch.ts`, `hunt/calibrate.ts`, `meta/fit.ts`, `meta/loop.ts`, `meta/orders.ts`, `meta/playstyles.ts`, `meta/search.ts` | rule (4a) | computation around `await pool.run(...)` or the script host |
| the other 17 files of `cli/` | rule (4a), header by hand | a `main` and nothing else |
| the 13 test files | rule (4a) | `async` tests are plain tests (already in the guide); made-up pools become small classes; `balance-tools.test.ts` starts the command `scripts` as a process and calls `runScripts` here; `district-opening.test.ts` needs the server |
| the 28 files without the mark, and `packages/botclient` (17 sources, 4 tests) | rule | nothing special; `content.ts`, `match.ts`, `recipes.ts` use the host functions of 4a |

New files with no TypeScript original: `native/league/runner.{h,cpp}`, `host.{h,cpp}`, `cli/main.cpp` (the program:
the table of the 23 commands, the one `catch`), `native/third_party/fdlibm/fdlibm.h`, the tests `runner.test.cpp` and
`jsmath.test.cpp`.

Kept on purpose although they name the old command: the usage texts and comments (`node packages/league/src/cli/...`).
They are text of the reports and of tests; changing them is a decision for after parity.

## 3. Exactness

The rules core is exact and checked bit for bit by the oracle; a match of the league is such a match. What the league
adds is `Math.exp`, `log`, `log10`, `sin`, `cos`, `pow`, in eleven places. Measured on the build machine:
glibc 2.44 differs from Node in the last bit for 10 % of the arguments of `exp`, 8 % of `log`, 3 % of `sin` and `cos`.

**Decision: every use matches exactly**, because exact is cheaper to check than "statistically" and several uses
steer what is played next. The C++ side computes the five functions with fdlibm in the form V8 uses
(`native/third_party/fdlibm/fdlibm.h`, 370 lines, compiled without fused multiply-add like all of `native/`): it
agrees with a standard build of Node on 1.4 million arguments in the league's ranges without one difference.

One finding changes how the check is made: **a Node is not a fixed reference.** The Node packaged on the build
machine (built for processors with fused multiply-add) differs from a standard build in the last bit for 0.1 to 0.6 %
of the arguments, and Node 22 and 26 differ in `pow(10, -4)` and `pow(10, -5)`. So the recorder installs the same
algorithms, written in JavaScript (`port/league/jsmath.ts`), in place of `Math`'s before a command runs; JavaScript
arithmetic rounds every operation, so the recording is the same on every machine. `native/tests/league/jsmath.test.cpp`
holds the C++ functions to a table written from the JavaScript ones (1,596 arguments: specials, the eight seat angles,
samples of every range); `node port/league/vectors.ts --check` says whether a given Node agrees.

| use | what depends on it | how it is exact |
|---|---|---|
| `hunt/runtimeProbes.ts`: `cos`, `sin` of `seat / 8 * 2π` | positions in a world: a match | fdlibm; the eight angles are in the table |
| `search/genome.ts`: `exp(rng * log(hi / lo))`, `exp((rng - 0.5) * 1.0)` | the builds the search draws and mutates | fdlibm |
| `search/evaluate.ts`: `log` of price ratios; `search/stats.ts`: `sigmoid`; `search/report.ts`: `log(1.1)` | the price slope, the excess of every build, the parents of the next generation, the report | fdlibm |
| `meta/matrix.ts`: `sqrt(-2 log u) * cos(2π v)` | the draws of the bootstrap | fdlibm (`sqrt` is exact anyway) |
| `meta/nash.ts`: `exp`, `log` in the multiplicative weights | the mixture | fdlibm |
| `meta/fit.ts`: `log` of coefficient ratios; `tidy`: `log10`, `pow(10, digits)` | the vectors tried next | fdlibm; `pow(10, k)` for whole k is the correctly rounded decimal in the C library (tested for k = -12..12) and in the recorder |
| `Math.hypot` in two test files | assertions | `base::inexact::hypot`, V8's algorithm |

`native/base/inexact.h` forwards to fdlibm, so
the league's files, which follow the guide and call `base::inexact`, get V8's bits; `jsmath.test.cpp` holds that too.

What is not exact and cannot be: measured time (`wallSeconds`, `cpuSeconds`, the seconds a report prints, the hunt's
tick cost) and `memoryPeakBytes`. The hunt runs against a deadline on the wall clock; its recorded case limits the
generations instead. **Reports keep their formats** character for character; the comparison blanks only those values.

## 4. The check

`port/league/` (all files new):

| file | what |
|---|---|
| `cases.json` | 27 small runs on fixed seeds: every command except `yardstick` (it is `scripts table` twice) and `hunt-calibrate`, with matches on Backstreet and one on District, the search for two generations, script duels, a run under patched content |
| `run.py` | `record`: the TypeScript commands under `preload.ts`, into `tmp/league/recorded/<case>/` (standard output, exit code, every file the command wrote). `native`: the same cases with `cl-league`. `compare`: everything to the letter, except the measured values named in its head, which it blanks on both sides, and journals (their lines are in finishing order). It prints the first place that differs, both sides |
| `remote.sh` | copies the tree to the build machine and runs a step there: `record`, `build` (every body of the league's modules to one program, objects kept), `native`, `compare` |
| `jsmath.ts`, `preload.ts`, `vectors.ts` | section 3 |
| `threads.sh` | one comparison with real matches on 0, 1, 3 and 11 threads, the results compared |
| `clihead.py` | writes the command headers |

What a comparison proves per case: the exit code; the report as printed; the data files (`entries.json`, `top.json`,
`report.json`, records, summaries); and for `match` the whole command log with the state hash of every window, which
ties bots, match loop and log to the TypeScript game, beside the oracle's recordings of the core.

How each kind of file is checked (per file, for those written by hand, in `port/manifest.json`: `checked`):
translated files by their translated tests and by the cases that reach them; the bots by their four test files and
by every recorded match, which they play.

## 5. Results

1. `cl-league` is built from the tree (296 files) and **all 27 cases agree with the TypeScript recording**: the
   command logs of bot matches on Backstreet and District with the state hash of every window, a match with a script,
   the search over two generations, the hunt, compare, rates, calibrate, evaluate, the script league's duel and table
   (also under patched content), feel, fit, orders, meta. `port/league/threads.sh`: a comparison with real matches
   gives the same file on 0, 1, 3 and 11 threads.
2. Two differences from TypeScript that the comparison names instead of hiding: a JSON object written from a record
   has its keys in declared order (in `entries.json`, `top.json` and the command log of a script match TypeScript has
   them in the order they were set), and therefore `commandHash`, a hash over the log's text, differs for script
   matches while the commands and the final state hash are equal.
3. What the completeness check had to learn of guide 4a: a command's `<name>Main`, renamed imports, the host
   functions and `hrtime` (`port/complete.py`).
4. Tests: 13 of the 17 test files are translated (`native/tests/league`), beside `runner.test` and `jsmath.test`;
   several play real matches on the pool, four play scripts (balance-tools, meta, objectives, orders). Not translated:
   `generic`, `scripts`, `team-price`, and `district-opening.test`, which needs the server and its helper
   `district-room`. `yardstick` and `hunt-calibrate` have no recorded case (the first is `scripts table` twice, the
   second a fixed panel of an hour).
