// Plays many matches at once, on at most twelve worker threads, and remembers every result in a journal file.
//
// The journal is what makes long runs interruptible: a line per finished match, keyed by a fingerprint of the
// job and the content files. A run that is started again with the same journal answers every match it has
// already played from the file and continues where it stopped. Results come back in the order of the jobs,
// whatever order the workers finish in, so that everything built on top stays deterministic.
//
// Designed for the port (port/design/port-league.md, "search/pool.ts"): the worker threads are a Runner
// (league/runner.h), and `run` returns when every job is done, so that `await pool.run(jobs)` is `pool->run(jobs)`.
// A journal line is written as the TypeScript writes it, so that either side reads the other's journal.
#pragma once

#include <string>

#include "base/base.h"
#include "league/search/jobs.h"

namespace cl::league {

/** The machine is shared: never more than this many matches at once, whatever is asked for. */
inline constexpr double MAX_WORKERS = 12;
/** Without an explicit count a pool stays at eight; twelve are for the measuring machine. */
inline constexpr double DEFAULT_WORKERS = 8;

struct PoolOptions {
  /** Worker threads; 0 plays in this thread. Capped at MAX_WORKERS and at the processors available. */
  base::Opt<double> workers = base::none;
  /** Journal file (JSON lines). Without it nothing is remembered. */
  base::Opt<std::string> journal = base::none;
};
CL_FIELDS(PoolOptions, workers, journal);

struct PoolStats {
  double played;
  double fromJournal;
  /** Seconds of simulation summed over the workers, and game minutes played. */
  double cpuSeconds;
  double gameMinutes;
};
CL_FIELDS(PoolStats, played, fromJournal, cpuSeconds, gameMinutes);

/**
 * The interface of the TypeScript, methods and fields: `run` and `close` are what an implementation overrides,
 * `stats` and `workers` are fields it sets (a test's made-up pool sets `workers` in its constructor).
 */
class Pool {
 public:
  virtual ~Pool() = default;
  virtual base::Array<base::Ref<MatchOutcome>> run(base::Array<base::Ref<MatchJob>> jobs,
                                                   base::Opt<base::Fn<void(double, double)>> onProgress = base::none) = 0;
  virtual void close() = 0;
  base::Ref<PoolStats> stats = base::make<PoolStats>({.played = 0, .fromJournal = 0, .cpuSeconds = 0, .gameMinutes = 0});
  double workers = 0;
};

double workerCount(base::Opt<double> asked);
base::Ref<Pool> createPool(base::Ref<PoolOptions> options = base::make<PoolOptions>({}));

}  // namespace cl::league
